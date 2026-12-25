/**
 * Note ownership, playback snapshots and lazy sample loading.
 * No DOM access, so that the race conditions can be tested directly.
 */
export class S760SampleLoader {
  constructor({ cache, decode }) {
    this.cache = cache;
    this.decode = decode;
    this.sources = new Map();
    this.generations = new Map();
    this.pending = new Map();
    this.bankEpoch = 0;
  }
  /** Call once before an import replaces any source. Pending results of the old bank become stale. */
  beginBank() {
    this.bankEpoch++;
    // A bank is a complete namespace: no source or decoded entry from the prior
    // bank may remain addressable by the same numeric sample index.
    this.sources.clear();
    this.cache.clear();
    this.pending.clear();
  }
  slotGeneration(index) { return this.generations.get(index) || 0; }
  replaceSource(index, source) {
    this.generations.set(index, this.slotGeneration(index) + 1);
    this.sources.set(index, source);
    this.cache.delete(index); // removes the cache reference only; playing voices keep their buffer
  }
  load(index) {
    const source = this.sources.get(index);
    if (!source) return Promise.resolve(null);
    const cached = this.cache.get(index);
    if (cached) return Promise.resolve(cached);
    const bankEpoch = this.bankEpoch, generation = this.slotGeneration(index);
    const pending = this.pending.get(index);
    if (pending?.bankEpoch === bankEpoch && pending.generation === generation) return pending.promise;
    const promise = Promise.resolve()
      .then(() => source.arrayBuffer())
      .then(bytes => this.decode(bytes))
      .then(buffer => {
        if (this.bankEpoch === bankEpoch && this.slotGeneration(index) === generation) this.cache.set(index, buffer);
        return buffer;
      })
      .finally(() => { if (this.pending.get(index)?.promise === promise) this.pending.delete(index); });
    this.pending.set(index, { bankEpoch, generation, promise });
    return promise;
  }
}

/**
 * Every accepted Note On is one request with its own noteGeneration and, once
 * started, its own voice handle. Requests with the same owner are released FIFO.
 */
export class S760NoteOwnership {
  constructor({ engine, loader }) {
    this.engine = engine;
    this.loader = loader;
    this.requests = [];
    this.playbackEpoch = 0;
    this.midiSessionEpoch = 0;
    this.noteGeneration = 0;
  }
  static keyboardOwner(pointerId, note) { return `key|${pointerId}|${note}`; }
  static midiOwner({ midiSessionEpoch, portId, channel, note }) {
    return `midi|${midiSessionEpoch}|${portId}|${channel}|${note}`;
  }

  isCurrent(request) {
    return this.requests.includes(request) // noteGeneration still owned
      && request.playbackEpoch === this.playbackEpoch
      && (request.midiSessionEpoch === null || request.midiSessionEpoch === this.midiSessionEpoch)
      && request.bankEpoch === this.loader.bankEpoch
      && (request.slot === null || request.slotGeneration === this.loader.slotGeneration(request.slot));
  }

  /**
   * slot: sample index to load lazily, or null to use `buffer`.
   * Returns { status: 'started' | 'stale' | 'missing', voice? }.
   */
  async noteOn({ owner, note, velocity, slot = null, buffer = null, midiSessionEpoch = null, portId = null, channel = null }) {
    const request = {
      owner, midiSessionEpoch, portId, channel, slot, handle: null,
      playbackEpoch: this.playbackEpoch,
      bankEpoch: this.loader.bankEpoch,
      slotGeneration: slot === null ? null : this.loader.slotGeneration(slot),
      noteGeneration: ++this.noteGeneration,
    };
    // Drop requests whose voice already ended, so the list cannot grow.
    this.requests = this.requests.filter(item => item.handle === null || (this.engine.isActive ? this.engine.isActive(item.handle) : this.engine.isHeld(item.handle)));
    this.requests.push(request);
    const stale = () => { this.discard(request); return { status: 'stale' }; };
    try {
      if (!this.isCurrent(request)) return stale();
      await this.engine.ensureAudio();
      if (!this.isCurrent(request)) return stale();
      const sample = slot === null ? buffer : await this.loader.load(slot);
      if (!this.isCurrent(request)) return stale();
      if (!sample) { this.discard(request); return { status: 'missing' }; }
      const voice = this.engine.noteOn(note, velocity, sample, this.engine.rootKey);
      if (!voice) return stale();
      request.handle = voice.handle;
      return { status: 'started', voice };
    } catch (error) {
      this.discard(request);
      throw error;
    }
  }

  discard(request) {
    const index = this.requests.indexOf(request);
    if (index >= 0) this.requests.splice(index, 1);
  }

  /** One Note Off: ends the oldest request of this owner that is pending or still held. */
  noteOff(owner) {
    const request = this.requests.find(item =>
      item.owner === owner && !item.released && (item.handle === null || this.engine.isHeld(item.handle)));
    if (!request) return false;
    request.released = true;
    if (request.handle !== null) this.engine.noteOffByHandle(request.handle);
    else this.discard(request);
    return true;
  }

  /** Apply MIDI channel-mode messages to one input session/channel, including pending decodes. */
  allNotesOffMidi({ midiSessionEpoch, portId, channel, immediate = false }) {
    let released = 0;
    for (const request of [...this.requests]) {
      if (request.midiSessionEpoch === null || request.midiSessionEpoch !== midiSessionEpoch) continue;
      if (request.portId !== portId || request.channel !== channel) continue;
      if (request.handle !== null && immediate) {
        this.engine.stopByHandle(request.handle);
        this.discard(request);
      } else if (request.handle !== null) {
        if (!request.released) this.engine.noteOffByHandle(request.handle);
        request.released = true;
      } else {
        this.discard(request);
      }
      released++;
    }
    return released;
  }

  /** A new MIDI session (connect, disconnect, port or channel change) releases all MIDI notes. */
  startMidiSession(epoch) {
    this.midiSessionEpoch = epoch;
    for (const request of this.requests.filter(item => item.midiSessionEpoch !== null)) {
      this.discard(request);
      if (request.handle !== null && !request.released) this.engine.noteOffByHandle(request.handle);
    }
  }

  stopAll() {
    this.playbackEpoch++;
    this.requests = [];
    this.engine.stopAll();
  }
}

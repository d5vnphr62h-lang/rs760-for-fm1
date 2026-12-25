/**
 * Acceptance tests G01–G18. Real engine, loader, ownership and MidiAutoLearner with a
 * fake AudioContext and MIDI access. `wire` mirrors the two event handlers in web/app.js;
 * the handlers themselves are not loaded here.
 */
import test from 'node:test';
import assert from 'node:assert/strict';
import { BrowserSampleEngine } from '../web/s760-web-engine.js';
import { S760DecodedSampleCache } from '../web/s760-decoded-cache.js';
import { S760NoteOwnership, S760SampleLoader } from '../web/s760-playback.js';
import { MidiAutoLearner } from '../web/s760-midi.js';

const param = () => ({ value: 1, setValueAtTime() {}, cancelScheduledValues() {}, exponentialRampToValueAtTime() {}, linearRampToValueAtTime() {}, setTargetAtTime() {} });
const deferred = () => { let resolve; const promise = new Promise(r => { resolve = r; }); return { promise, resolve }; };
const tick = () => new Promise(r => setImmediate(r));
const sample = name => ({ name, duration: 1 });
const ready = name => ({ arrayBuffer: async () => sample(name) });
const slow = name => { const gate = deferred(); return { source: { arrayBuffer: () => gate.promise }, arrive: () => gate.resolve(sample(name)) }; };
const port = id => ({ id, name: `FM-1 ${id}`, state: 'connected', addEventListener(_, h) { this.h = h; }, removeEventListener() { this.h = null; }, open() {} });

async function setup({ cacheSize = 8, source = ready('a') } = {}) {
  const engine = new BrowserSampleEngine();
  engine.context = {
    state: 'running', currentTime: 0, destination: {},
    createBufferSource: () => ({ playbackRate: param(), connect() {}, start() { engine.context.currentTime++; }, stop() {} }),
    createGain: () => ({ gain: param(), connect() {} }),
  };
  const cache = new S760DecodedSampleCache(cacheSize);
  const loader = new S760SampleLoader({ cache, decode: async bytes => bytes });
  const ownership = new S760NoteOwnership({ engine, loader });
  loader.replaceSource(0, source);

  const inputs = new Map([['p', port('p')]]);
  const results = [];
  const learner = new MidiAutoLearner({
    navigatorRef: { requestMIDIAccess: async () => ({ inputs, outputs: new Map(), addEventListener() {}, removeEventListener() {} }) },
    onSession: e => ownership.startMidiSession(e.midiSessionEpoch),
    onMessage: m => {
      const owner = S760NoteOwnership.midiOwner(m);
      if (m.type === 'noteoff') ownership.noteOff(owner);
      else results.push(ownership.noteOn({ owner, note: m.note, velocity: m.velocity, slot: 0, midiSessionEpoch: m.midiSessionEpoch }));
    },
  });
  await learner.connect();
  const send = (status, note = 60, id = 'p') => inputs.get(id)?.h?.({ data: [status, note, status >= 0x90 ? 100 : 0] });
  const on = (channel = 1, id) => { send(0x90 + channel - 1, 60, id); return results.at(-1); };
  const off = (channel = 1, id) => send(0x80 + channel - 1, 60, id);
  const held = () => engine.voices.filter(v => v.active && !v.releasing);
  const handles = () => held().map(v => v.handle);
  const key = S760NoteOwnership.keyboardOwner(1, 60);
  const keyOn = () => ownership.noteOn({ owner: key, note: 60, velocity: 100, slot: 0 });
  const keyOff = () => ownership.noteOff(key);
  const holdAudio = () => { const gate = deferred(); engine.ensureAudio = () => gate.promise; return gate.resolve; };
  return { engine, cache, loader, ownership, learner, inputs, results, on, off, held, handles, keyOn, keyOff, holdAudio };
}

/** Starts a Note On that is still pending (in ensureAudio or in decode), interrupts it, then lets it finish. */
async function interrupted(stage, interrupt) {
  const s = slow('old');
  const t = await setup(stage === 'decode' ? { source: s.source } : {});
  const finishAudio = stage === 'audio' ? t.holdAudio() : null;
  const pending = t.on();
  await tick();
  await interrupt(t);
  if (finishAudio) finishAudio(); else s.arrive();
  assert.equal((await pending).status, 'stale');
  assert.deepEqual(t.handles(), []);
  return t;
}

test('G01 a normal MIDI Note On starts exactly one voice', async () => {
  const t = await setup();
  assert.equal((await t.on()).status, 'started');
  assert.equal(t.held().length, 1);
});
test('G02 Note Off during ensureAudio()', async () => { await interrupted('audio', t => t.off()); });
test('G03 Note Off during sample decode', async () => { await interrupted('decode', t => t.off()); });
test('G04 STOP during ensureAudio()', async () => { await interrupted('audio', t => t.ownership.stopAll()); });
test('G05 STOP during sample decode', async () => { await interrupted('decode', t => t.ownership.stopAll()); });
test('G06 MIDI disconnect during decode', async () => {
  await interrupted('decode', t => { t.inputs.clear(); t.learner.refreshPorts(); });
});
test('G07 MIDI input switch during a pending Note On', async () => {
  const t = await interrupted('decode', t => {
    t.inputs.set('q', port('q')); t.learner.refreshPorts();
    t.learner.selectInput('q');
  });
  assert.equal(t.inputs.get('p').h, null, 'the old input is detached');
});
test('G08 reconnect with the same port id is a new session', async () => {
  let before, gone;
  const t = await interrupted('decode', t => {
    before = t.ownership.midiSessionEpoch; gone = t.inputs.get('p');
    t.inputs.clear(); t.learner.refreshPorts();
    t.inputs.set('p', gone); t.learner.refreshPorts();
  });
  assert.ok(t.ownership.midiSessionEpoch > before);
  const late = await t.ownership.noteOn({ owner: 'late', note: 60, velocity: 100, slot: 0, midiSessionEpoch: before });
  assert.equal(late.status, 'stale', 'a late message of the old session');
  assert.deepEqual(t.handles(), []);
  assert.equal((await t.on()).status, 'started');
});
test('G09 sample bank replaced during decode', async () => {
  const t = await interrupted('decode', t => t.loader.beginBank());
  assert.equal(t.cache.get(0), undefined);
});
test('G10 single sample slot replaced during decode', async () => {
  const t = await interrupted('decode', t => t.loader.replaceSource(0, ready('new')));
  assert.equal((await t.on()).voice.source.buffer.name, 'new');
});
test('G11 the same note on channels 1 and 2 gives two independent voices', async () => {
  const t = await setup();
  const a = (await t.on(1)).voice, b = (await t.on(2)).voice;
  assert.deepEqual(t.handles(), [a.handle, b.handle]);
});
test('G12 Note Off on channel 1 leaves channel 2 playing', async () => {
  const t = await setup();
  await t.on(1); const b = (await t.on(2)).voice;
  t.off(1); t.off(1);
  assert.deepEqual(t.handles(), [b.handle]);
});
test('G13 repeated Note Ons get own voices and are released FIFO', async () => {
  const t = await setup();
  const voices = [(await t.on()).voice, (await t.on()).voice, (await t.on()).voice];
  assert.equal(new Set(voices.map(v => v.handle)).size, 3);
  for (let released = 1; released <= 3; released++) {
    t.off();
    assert.deepEqual(t.handles(), voices.slice(released).map(v => v.handle));
  }
});
test('G14 keyboard and MIDI on the same pitch own their voices independently in both start and release orders', async () => {
  for (const startOrder of ['key-first', 'midi-first']) {
    for (const releaseOrder of ['key-first', 'midi-first']) {
      const t = await setup();
      let key, midi;
      if (startOrder === 'key-first') {
        key = (await t.keyOn()).voice;
        midi = (await t.on()).voice;
      } else {
        midi = (await t.on()).voice;
        key = (await t.keyOn()).voice;
      }
      assert.deepEqual([...t.handles()].sort((a, b) => a - b), [key.handle, midi.handle].sort((a, b) => a - b));
      if (releaseOrder === 'key-first') {
        t.keyOff(); t.keyOff();
        assert.deepEqual(t.handles(), [midi.handle]);
        t.off(); t.off();
      } else {
        t.off(); t.off();
        assert.deepEqual(t.handles(), [key.handle]);
        t.keyOff(); t.keyOff();
      }
      assert.deepEqual(t.handles(), []);
    }
  }
});

test('G09b a new bank removes cached and source entries absent from the replacement bank', async () => {
  const t = await setup({ source: ready('unused-default') });
  t.loader.replaceSource(1, ready('old-bank-slot-1'));
  assert.equal((await t.loader.load(1)).name, 'old-bank-slot-1');
  t.loader.beginBank();
  t.loader.replaceSource(0, ready('new-bank-slot-0'));
  assert.equal(t.cache.get(1), undefined, 'old bank cache entry is gone');
  assert.equal(await t.loader.load(1), null, 'old bank source is no longer addressable');
  assert.equal((await t.loader.load(0)).name, 'new-bank-slot-0');
});
test('G15 LRU eviction of a sounding sample leaves its voice intact', async () => {
  const t = await setup({ cacheSize: 1 });
  const voice = (await t.on()).voice;
  t.loader.replaceSource(1, ready('b'));
  await t.loader.load(1);
  assert.equal(t.cache.get(0), undefined);
  assert.equal(voice.source.buffer.name, 'a');
  assert.deepEqual(t.handles(), [voice.handle]);
});
test('G16 an old decode that ends after a newer one does not overwrite the cache', async () => {
  const old = slow('old'), fresh = slow('new');
  const t = await setup({ source: old.source });
  const first = t.loader.load(0);
  await tick();
  t.loader.replaceSource(0, fresh.source);
  const second = t.loader.load(0);
  await tick();
  fresh.arrive(); await second;
  old.arrive(); await first;
  assert.equal(t.cache.get(0).name, 'new');
});
test('G17 a new Note On after STOP works', async () => {
  const t = await setup();
  await t.on(); t.ownership.stopAll();
  assert.equal((await t.on()).status, 'started');
  assert.equal(t.held().length, 1);
});
test('G18 disconnect releases all looping MIDI voices and no keyboard voice', async () => {
  const t = await setup();
  t.engine.loopEnabled = true;
  await t.on(1); await t.on(1); await t.on(2);
  const key = (await t.keyOn()).voice;
  t.inputs.clear(); t.learner.refreshPorts();
  assert.deepEqual(t.handles(), [key.handle]);
});

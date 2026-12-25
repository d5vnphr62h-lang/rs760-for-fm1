import test from 'node:test';
import assert from 'node:assert/strict';
import { BrowserSampleEngine } from '../web/s760-web-engine.js';
import { S760DecodedSampleCache } from '../web/s760-decoded-cache.js';
import { S760NoteOwnership, S760SampleLoader } from '../web/s760-playback.js';
import { MidiAutoLearner } from '../web/s760-midi.js';

const param = () => ({ value: 1, setValueAtTime() {}, cancelScheduledValues() {}, exponentialRampToValueAtTime() {}, linearRampToValueAtTime() {}, setTargetAtTime() {} });
const deferred = () => { let resolve; const promise = new Promise(r => { resolve = r; }); return { promise, resolve }; };
const tick = () => new Promise(r => setImmediate(r));

function setup({ maxVoices = 4, cacheSize = 8 } = {}) {
  const engine = new BrowserSampleEngine({ maxVoices });
  engine.context = {
    state: 'running', currentTime: 0, destination: {},
    createBufferSource: () => ({ playbackRate: param(), connect() {}, start() { engine.context.currentTime++; }, stop() {} }),
    createGain: () => ({ gain: param(), connect() {} }),
  };
  const cache = new S760DecodedSampleCache(cacheSize);
  const loader = new S760SampleLoader({ cache, decode: async bytes => bytes });
  const ownership = new S760NoteOwnership({ engine, loader });
  const held = () => engine.voices.filter(v => v.active && !v.releasing).map(v => v.handle);
  return { engine, cache, loader, ownership, held };
}
/** A source whose payload arrives only when the test says so. */
function slow(name) {
  const gate = deferred();
  return { source: { arrayBuffer: () => gate.promise }, arrive: () => gate.resolve({ name, duration: 1 }) };
}
const ready = name => ({ arrayBuffer: async () => ({ name, duration: 1 }) });
const midi = (extra = {}) => ({ midiSessionEpoch: 0, portId: 'p', channel: 1, note: 60, ...extra });
const on = (o, identity = midi(), extra = {}) => o.noteOn({
  owner: S760NoteOwnership.midiOwner(identity), note: identity.note, velocity: 100, slot: 0,
  midiSessionEpoch: identity.midiSessionEpoch, ...extra,
});
const off = (o, identity = midi()) => o.noteOff(S760NoteOwnership.midiOwner(identity));

test('handles are unique and release exactly one voice', async () => {
  const { loader, ownership, engine, held } = setup();
  loader.replaceSource(0, ready('a'));
  const a = (await on(ownership)).voice, b = (await on(ownership)).voice;
  assert.notEqual(a.handle, b.handle);
  engine.noteOffByHandle(b.handle);
  engine.noteOffByHandle(b.handle);
  assert.deepEqual(held(), [a.handle]);
});

test('repeated Note Ons are released FIFO', async () => {
  const { loader, ownership, held } = setup();
  loader.replaceSource(0, ready('a'));
  const a = (await on(ownership)).voice, b = (await on(ownership)).voice;
  off(ownership);
  assert.deepEqual(held(), [b.handle]);
  off(ownership);
  assert.deepEqual(held(), []);
  assert.equal(a.releasing, true);
});

test('channels and the keyboard own their notes independently', async () => {
  const { loader, ownership, held } = setup();
  loader.replaceSource(0, ready('a'));
  const one = (await on(ownership)).voice;
  const two = (await on(ownership, midi({ channel: 2 }))).voice;
  const key = S760NoteOwnership.keyboardOwner(7, 60);
  await ownership.noteOn({ owner: key, note: 60, velocity: 100, slot: 0 });
  assert.equal(ownership.noteOff(key), true);
  assert.equal(ownership.noteOff(key), false, 'lostpointercapture after pointerup');
  assert.deepEqual(held(), [one.handle, two.handle]);
  off(ownership, midi({ channel: 2 }));
  assert.deepEqual(held(), [one.handle]);
});

test('Note Off while decoding cancels the oldest pending Note On only', async () => {
  const { loader, ownership, held } = setup();
  const s = slow('a'); loader.replaceSource(0, s.source);
  const first = on(ownership), second = on(ownership);
  await tick();
  off(ownership);
  s.arrive();
  assert.equal((await first).status, 'stale');
  assert.equal((await second).status, 'started');
  assert.equal(held().length, 1);
});

test('STOP invalidates pending and active notes; a late Note Off is harmless', async () => {
  const { loader, ownership, held } = setup();
  loader.replaceSource(0, ready('a'));
  await on(ownership);
  const s = slow('b'); loader.replaceSource(1, s.source);
  const pending = on(ownership, midi(), { slot: 1 });
  await tick();
  ownership.stopAll();
  s.arrive();
  assert.equal((await pending).status, 'stale');
  assert.deepEqual(held(), []);
  const next = (await on(ownership)).voice;
  off(ownership, midi({ note: 61 }));
  assert.deepEqual(held(), [next.handle]);
});

test('a request is checked again after ensureAudio', async () => {
  const { loader, ownership, engine, held } = setup();
  loader.replaceSource(0, ready('a'));
  const gate = deferred();
  engine.ensureAudio = () => gate.promise;
  const pending = on(ownership);
  ownership.stopAll();
  gate.resolve();
  assert.equal((await pending).status, 'stale');
  assert.deepEqual(held(), []);
});

test('a new MIDI session releases notes and blocks requests of the old one, same port id', async () => {
  const { loader, ownership, held } = setup();
  loader.replaceSource(0, ready('a'));
  await on(ownership);
  const s = slow('b'); loader.replaceSource(1, s.source);
  const pending = on(ownership, midi(), { slot: 1 });
  await tick();
  ownership.startMidiSession(1);
  s.arrive();
  assert.equal((await pending).status, 'stale');
  assert.deepEqual(held(), []);
  assert.equal((await on(ownership)).status, 'stale', 'late message of the old session');
  assert.equal((await on(ownership, midi({ midiSessionEpoch: 1 }))).status, 'started');
});

test('slot or bank replacement stops stale starts and stale cache entries', async () => {
  for (const replace of [l => l.replaceSource(0, ready('new')), l => l.beginBank()]) {
    const { loader, ownership, cache, held } = setup();
    const s = slow('old'); loader.replaceSource(0, s.source);
    const pending = on(ownership);
    await tick();
    replace(loader);
    s.arrive();
    assert.equal((await pending).status, 'stale');
    assert.deepEqual(held(), []);
    assert.equal(cache.get(0), undefined);
  }
});

test('eviction and bank replacement leave a playing voice its buffer', async () => {
  const { loader, ownership, cache, held } = setup({ cacheSize: 1 });
  loader.replaceSource(0, ready('a')); loader.replaceSource(1, ready('b'));
  const voice = (await on(ownership)).voice;
  await loader.load(1);
  loader.beginBank(); loader.replaceSource(0, ready('c'));
  assert.equal(cache.get(0), undefined);
  assert.equal(voice.source.buffer.name, 'a');
  assert.deepEqual(held(), [voice.handle]);
});

test('a stolen voice does not consume a later Note Off', async () => {
  const { loader, ownership, held } = setup({ maxVoices: 2 });
  loader.replaceSource(0, ready('a'));
  await on(ownership);
  const b = (await on(ownership)).voice;
  await on(ownership, midi({ note: 62 })); // steals the first voice
  off(ownership);
  assert.equal(held().includes(b.handle), false);
  assert.equal(held().length, 1);
});

test('the learner opens a new session on unplug, reconnect and channel change', async () => {
  const port = { id: 'p', name: 'FM-1', addEventListener(_, h) { this.h = h; }, removeEventListener() {}, open() {} };
  const inputs = new Map([['p', port]]);
  const sessions = [], notes = [];
  const learner = new MidiAutoLearner({
    navigatorRef: { requestMIDIAccess: async () => ({ inputs, outputs: new Map(), addEventListener() {}, removeEventListener() {} }) },
    onSession: e => sessions.push(e.midiSessionEpoch), onMessage: m => notes.push(m),
  });
  await learner.connect();
  port.h({ data: [0x90, 60, 100] });
  for (const change of [() => { inputs.clear(); learner.refreshPorts(); }, () => { inputs.set('p', port); learner.refreshPorts(); }, () => learner.setChannelFilter(2), () => learner.disconnect()]) {
    const before = sessions.length;
    change();
    assert.ok(sessions.length > before);
  }
  assert.equal(notes[0].portId, 'p');
  assert.ok(notes[0].midiSessionEpoch < sessions.at(-1));
});

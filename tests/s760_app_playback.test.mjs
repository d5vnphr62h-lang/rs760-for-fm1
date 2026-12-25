import test from 'node:test';
import assert from 'node:assert/strict';
import { BrowserSampleEngine } from '../web/s760-web-engine.js';
import { S760DecodedSampleCache } from '../web/s760-decoded-cache.js';
import { S760NoteOwnership, S760SampleLoader } from '../web/s760-playback.js';
import { bindS760KeyboardReleaseEvents, bindS760MidiPlaybackEvents } from '../web/s760-app-playback.js';

const param = () => ({ value: 1, setValueAtTime() {}, cancelScheduledValues() {}, exponentialRampToValueAtTime() {}, linearRampToValueAtTime() {}, setTargetAtTime() {} });
const sample = { name: 'integration-sample', duration: 1 };
const event = (type, detail) => { const e = new Event(type); Object.defineProperty(e, 'detail', { value: detail }); return e; };
const tick = () => new Promise(resolve => setImmediate(resolve));

function setup() {
  const windowRef = new EventTarget();
  windowRef.setTimeout = callback => { callback(); return 1; };
  const engine = new BrowserSampleEngine();
  engine.context = {
    state: 'running', currentTime: 0, destination: {},
    createBufferSource: () => ({ playbackRate: param(), connect() {}, start() { engine.context.currentTime++; }, stop() {} }),
    createGain: () => ({ gain: param(), connect() {} }),
  };
  engine.buffer = sample;
  const cache = new S760DecodedSampleCache(8);
  const loader = new S760SampleLoader({ cache, decode: async bytes => bytes });
  const ownership = new S760NoteOwnership({ engine, loader });
  const counts = [];
  const adapter = bindS760MidiPlaybackEvents({
    windowRef, ownership, engine, getObjectGraph: () => null,
    resolveKeyboardSample: () => null,
    setAudioState: value => counts.push(['audio', value]),
    updateVoiceCount: () => counts.push(['voices', engine.voices.filter(v => v.active && !v.releasing).length]),
    setMessage: message => counts.push(['message', message]),
  });
  const dispatch = (type, detail) => windowRef.dispatchEvent(event(type, detail));
  const midi = (type, extra = {}) => ({ type, midiSessionEpoch: 0, portId: 'p', channel: 1, note: 60, velocity: 100, ...extra });
  return { windowRef, engine, ownership, counts, adapter, dispatch, midi };
}

test('app MIDI event adapter starts and releases the exact MIDI-owned voice', async () => {
  const t = setup();
  t.dispatch('s760-midi-note', t.midi('noteon'));
  await tick();
  const voice = t.engine.voices.find(v => v.active && !v.releasing);
  assert.ok(voice);
  t.dispatch('s760-midi-note', t.midi('noteoff'));
  assert.equal(t.engine.isHeld(voice.handle), false);
  assert.equal(t.engine.voices.filter(v => v.active && !v.releasing).length, 0);
});

test('app MIDI session event releases MIDI voices but preserves a same-pitch keyboard voice', async () => {
  const t = setup();
  const keyOwner = S760NoteOwnership.keyboardOwner(7, 60);
  const key = (await t.ownership.noteOn({ owner: keyOwner, note: 60, velocity: 100, buffer: sample })).voice;
  t.dispatch('s760-midi-note', t.midi('noteon'));
  await tick();
  const midiVoice = t.engine.voices.find(v => v.handle !== key.handle && v.active && !v.releasing);
  assert.ok(midiVoice);
  t.dispatch('s760-midi-session', { midiSessionEpoch: 1 });
  assert.equal(t.engine.isHeld(midiVoice.handle), false);
  assert.equal(t.engine.isHeld(key.handle), true);
});

test('app keyboard pointerup plus lostpointercapture releases only its keyboard owner once', async () => {
  const t = setup();
  const keyOwner = S760NoteOwnership.keyboardOwner(9, 60);
  const keyVoice = (await t.ownership.noteOn({ owner: keyOwner, note: 60, velocity: 100, buffer: sample })).voice;
  const midiVoice = (await t.ownership.noteOn({
    owner: S760NoteOwnership.midiOwner({ midiSessionEpoch: 0, portId: 'p', channel: 1, note: 60 }),
    note: 60, velocity: 100, buffer: sample, midiSessionEpoch: 0,
  })).voice;
  const listeners = new Map();
  const classes = new Set(['active']);
  const key = {
    addEventListener(type, fn) { listeners.set(type, fn); },
    removeEventListener(type) { listeners.delete(type); },
    hasPointerCapture: () => false,
    classList: { remove: value => classes.delete(value) },
  };
  bindS760KeyboardReleaseEvents({ key, note: 60, ownership: t.ownership, updateVoiceCount() {}, windowRef: t.windowRef });
  listeners.get('pointerup')({ pointerId: 9 });
  listeners.get('lostpointercapture')({ pointerId: 9 });
  assert.equal(t.engine.isHeld(keyVoice.handle), false);
  assert.equal(t.engine.isHeld(midiVoice.handle), true);
  assert.equal(classes.has('active'), false);
});

test('app MIDI event adapter ignores unrelated message types and can be detached', async () => {
  const t = setup();
  t.dispatch('s760-midi-note', t.midi('controlchange'));
  await tick();
  assert.equal(t.engine.voices.length, 0);
  t.adapter();
  t.dispatch('s760-midi-note', t.midi('noteon'));
  await tick();
  assert.equal(t.engine.voices.length, 0);
});

import test from 'node:test';
import assert from 'node:assert/strict';
import { S760NoteOwnership } from '../web/s760-playback.js';

function setup() {
  let next = 0;
  const held = new Set(), active = new Set(), stopped = [], released = [];
  const engine = {
    async ensureAudio() {},
    noteOn() { const voice = { handle: ++next }; held.add(voice.handle); active.add(voice.handle); return voice; },
    isHeld(handle) { return held.has(handle); },
    isActive(handle) { return active.has(handle); },
    noteOffByHandle(handle) { released.push(handle); held.delete(handle); },
    stopByHandle(handle) { stopped.push(handle); held.delete(handle); active.delete(handle); },
    stopAll() { held.clear(); active.clear(); },
  };
  const loader = { bankEpoch: 0, slotGeneration: () => 0, load: async () => ({}) };
  const ownership = new S760NoteOwnership({ engine, loader });
  ownership.startMidiSession(1);
  return { ownership, held, active, stopped, released };
}
const event = (channel, note) => ({
  owner: S760NoteOwnership.midiOwner({ midiSessionEpoch: 1, portId: 'fm1', channel, note }),
  note, velocity: 100, buffer: {}, midiSessionEpoch: 1, portId: 'fm1', channel,
});

test('CC120 cuts a voice that has already received Note Off and is in release', async () => {
  const x = setup();
  const note = event(4, 67);
  const started = await x.ownership.noteOn(note);
  assert.equal(x.ownership.noteOff(note.owner), true);
  assert.equal(x.held.has(started.voice.handle), false);
  assert.equal(x.active.has(started.voice.handle), true);
  assert.equal(x.ownership.allNotesOffMidi({ midiSessionEpoch: 1, portId: 'fm1', channel: 4, immediate: true }), 1);
  assert.deepEqual(x.stopped, [started.voice.handle]);
  assert.equal(x.active.has(started.voice.handle), false);
});

test('CC120 does not cut another MIDI channel or a keyboard release tail', async () => {
  const x = setup();
  const a = event(4, 67), b = event(5, 67);
  const voiceA = await x.ownership.noteOn(a);
  const voiceB = await x.ownership.noteOn(b);
  const key = await x.ownership.noteOn({ owner: 'key|7|67', note: 67, velocity: 100, buffer: {} });
  x.ownership.noteOff(a.owner);
  x.ownership.noteOff(b.owner);
  x.ownership.noteOff('key|7|67');
  x.ownership.allNotesOffMidi({ midiSessionEpoch: 1, portId: 'fm1', channel: 4, immediate: true });
  assert.deepEqual(x.stopped, [voiceA.voice.handle]);
  assert.equal(x.active.has(voiceB.voice.handle), true);
  assert.equal(x.active.has(key.voice.handle), true);
});

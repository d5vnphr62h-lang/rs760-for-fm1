import test from 'node:test';
import assert from 'node:assert/strict';
import { S760NoteOwnership } from '../web/s760-playback.js';

function setup() {
  let next = 0;
  const held = new Set(), active = new Set(), released = [], stopped = [];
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
  return { ownership, held, active, released, stopped };
}
const midi = (channel, note, epoch = 1, portId = 'fm1') => ({
  owner: S760NoteOwnership.midiOwner({ midiSessionEpoch: epoch, portId, channel, note }),
  note, velocity: 100, buffer: {}, midiSessionEpoch: epoch, portId, channel,
});

test('CC123 releases only held MIDI voices on matching port, session and channel', async () => {
  const x = setup();
  const a = await x.ownership.noteOn(midi(1,60));
  const b = await x.ownership.noteOn(midi(2,60));
  const key = await x.ownership.noteOn({ owner:'key|1|60', note:60, velocity:100, buffer:{} });
  assert.equal(x.ownership.allNotesOffMidi({midiSessionEpoch:1,portId:'fm1',channel:1}),1);
  assert.deepEqual(x.released,[a.voice.handle]);
  assert.ok(x.held.has(b.voice.handle));
  assert.ok(x.held.has(key.voice.handle));
});
test('CC120 immediately stops only the matching MIDI channel', async () => {
  const x = setup();
  const a = await x.ownership.noteOn(midi(1,60));
  const b = await x.ownership.noteOn(midi(1,61,1,'other'));
  const c = await x.ownership.noteOn(midi(2,62));
  assert.equal(x.ownership.allNotesOffMidi({midiSessionEpoch:1,portId:'fm1',channel:1,immediate:true}),1);
  assert.deepEqual(x.stopped,[a.voice.handle]);
  assert.ok(x.held.has(b.voice.handle));
  assert.ok(x.held.has(c.voice.handle));
});
test('channel-mode message cancels matching pending decode request', async () => {
  const x = setup();
  let resolve;
  const engine = x.ownership.engine;
  engine.ensureAudio = () => new Promise(r => { resolve = r; });
  const pending = x.ownership.noteOn(midi(3,64));
  await Promise.resolve();
  assert.equal(x.ownership.allNotesOffMidi({midiSessionEpoch:1,portId:'fm1',channel:3}),1);
  resolve();
  assert.equal((await pending).status,'stale');
  assert.equal(x.held.size,0);
});


test('CC120 immediately stops a MIDI voice already in its release tail', async () => {
  const x = setup();
  const a = await x.ownership.noteOn(midi(4,67));
  assert.equal(x.ownership.noteOff(a.voice && S760NoteOwnership.midiOwner({midiSessionEpoch:1,portId:'fm1',channel:4,note:67})), true);
  assert.equal(x.held.has(a.voice.handle), false);
  assert.equal(x.ownership.allNotesOffMidi({midiSessionEpoch:1,portId:'fm1',channel:4,immediate:true}), 1);
  assert.deepEqual(x.stopped, [a.voice.handle]);
  assert.equal(x.active.has(a.voice.handle), false);
});

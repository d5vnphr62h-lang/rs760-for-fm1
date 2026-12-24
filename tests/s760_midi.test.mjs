import test from 'node:test';
import assert from 'node:assert/strict';
import { MidiAutoLearner, isLikelyFm1Port, parseMidiMessage } from '../web/s760-midi.js';

class FakePort {
  constructor(id, name, manufacturer = 'M-VAVE') {
    this.id = id; this.name = name; this.manufacturer = manufacturer;
    this.listeners = new Map(); this.sent = []; this.state = 'connected';
  }
  addEventListener(type, fn) { this.listeners.set(type, fn); }
  removeEventListener(type) { this.listeners.delete(type); }
  open() { this.opened = true; return Promise.resolve(this); }
  send(data) { this.sent.push(data); }
  emit(type, event) { this.listeners.get(type)?.(event); }
}

class FakeAccess {
  constructor(inputs = [], outputs = []) {
    this.inputs = new Map(inputs.map(port => [port.id, port]));
    this.outputs = new Map(outputs.map(port => [port.id, port]));
    this.listeners = new Map();
  }
  addEventListener(type, fn) { this.listeners.set(type, fn); }
  removeEventListener(type) { this.listeners.delete(type); }
}

test('FM-1 port identification uses USB MIDI identity strings, not CC guesses', () => {
  assert.equal(isLikelyFm1Port(new FakePort('1', 'FM-1 MIDI')), true);
  assert.equal(isLikelyFm1Port(new FakePort('2', 'Generic MIDI', 'Other Vendor')), false);
});

test('MIDI parser decodes channel, CC, Note On and Note Off correctly', () => {
  assert.deepEqual(parseMidiMessage([0xB2, 74, 99]), { type: 'cc', channel: 3, controller: 74, value: 99 });
  assert.deepEqual(parseMidiMessage([0x93, 64, 110]), { type: 'noteon', channel: 4, note: 64, velocity: 110 });
  assert.deepEqual(parseMidiMessage([0x83, 64, 12]), { type: 'noteoff', channel: 4, note: 64, velocity: 12 });
  assert.deepEqual(parseMidiMessage([0x93, 64, 0]), { type: 'noteoff', channel: 4, note: 64, velocity: 0 });
  assert.deepEqual(parseMidiMessage([0xF8]), { type: 'realtime', status: 0xF8 });
});

test('one identifiable FM-1 input and output are automatically selected', async () => {
  const input = new FakePort('in-1', 'FM-1 MIDI IN');
  const output = new FakePort('out-1', 'FM-1 MIDI OUT');
  const access = new FakeAccess([input], [output]);
  const learner = new MidiAutoLearner({ navigatorRef: { requestMIDIAccess: async () => access } });
  const result = await learner.connect();
  assert.equal(result.status, 'connected');
  assert.equal(learner.input, input);
  assert.equal(learner.output, output);
  assert.equal(input.opened, true);
});

test('CC learning records channel and controller inventory without inventing semantic names', async () => {
  const input = new FakePort('in-1', 'FM-1 MIDI IN');
  const access = new FakeAccess([input], []);
  const messages = [];
  const learner = new MidiAutoLearner({
    navigatorRef: { requestMIDIAccess: async () => access },
    onMessage: message => messages.push(message)
  });
  await learner.connect();
  input.emit('midimessage', { data: [0xB0, 21, 12], timeStamp: 10 });
  input.emit('midimessage', { data: [0xB0, 21, 88], timeStamp: 11 });
  assert.deepEqual(learner.getLearnedControls(), [{
    channel: 1, controller: 21, label: 'CC 21', lastValue: 88,
    minValue: 12, maxValue: 88, count: 2
  }]);
  assert.equal(messages.length, 2);
});

test('channel filter accepts Omni or one channel and filters all other channels', async () => {
  const input = new FakePort('in-1', 'FM-1 MIDI IN');
  const learner = new MidiAutoLearner({ navigatorRef: { requestMIDIAccess: async () => new FakeAccess([input], []) } });
  await learner.connect();
  learner.setChannelFilter(2);
  input.emit('midimessage', { data: [0xB0, 7, 80] });
  input.emit('midimessage', { data: [0xB1, 7, 81] });
  assert.equal(learner.getLearnedControls().length, 1);
  assert.equal(learner.getLearnedControls()[0].channel, 2);
  learner.setChannelFilter(0);
  assert.throws(() => learner.setChannelFilter(17), RangeError);
});

test('MIDI output sends only explicitly requested CC values', async () => {
  const output = new FakePort('out-1', 'FM-1 MIDI OUT');
  const learner = new MidiAutoLearner({ navigatorRef: { requestMIDIAccess: async () => new FakeAccess([], [output]) } });
  await learner.connect();
  assert.equal(learner.sendCC(74, 100, 3), true);
  assert.deepEqual(output.sent, [[0xB2, 74, 100]]);
  assert.throws(() => learner.sendCC(128, 1, 1), RangeError);
});

test('unsupported browser reports unsupported without throwing', async () => {
  const learner = new MidiAutoLearner({ navigatorRef: {} });
  const result = await learner.connect();
  assert.equal(result.status, 'unsupported');
});

test('shared FM1 MIDI v1 fixture vectors normalize consistently', async () => {
  const { readFile } = await import('node:fs/promises');
  const fixture = JSON.parse(await readFile(new URL('./fixtures/midi-contract-v1.json', import.meta.url), 'utf8'));
  assert.equal(fixture.schema, 'fm1.midi.contract.v1');
  for (const item of fixture.cases) {
    assert.deepEqual(parseMidiMessage(item.wire), item.expect, item.id);
  }
});

test('parser rejects malformed and incomplete MIDI messages instead of masking data bytes', () => {
  assert.equal(parseMidiMessage([]), null);
  assert.equal(parseMidiMessage([0x40, 60, 100]), null);
  assert.equal(parseMidiMessage([0x90, 60]), null);
  assert.equal(parseMidiMessage([0x90, 60, 0x80]), null);
  assert.equal(parseMidiMessage([0xc0, 3, 4]), null);
  assert.equal(parseMidiMessage([0xf0, 0x7d, 1]), null);
  assert.equal(parseMidiMessage([0xf0, 0x7d, 0x80, 0xf7]), null);
  assert.equal(parseMidiMessage([0xf7]), null);
  assert.equal(parseMidiMessage([0xf4]), null);
});

test('multiple matching FM-1 ports are not silently auto-selected', async () => {
  const inputA = new FakePort('in-a', 'FM-1 MIDI IN A');
  const inputB = new FakePort('in-b', 'FM-1 MIDI IN B');
  const outputA = new FakePort('out-a', 'FM-1 MIDI OUT A');
  const outputB = new FakePort('out-b', 'FM-1 MIDI OUT B');
  const learner = new MidiAutoLearner({
    navigatorRef: { requestMIDIAccess: async () => new FakeAccess([inputA, inputB], [outputA, outputB]) }
  });
  const result = await learner.connect();
  assert.equal(result.status, 'available');
  assert.equal(learner.input, null);
  assert.equal(learner.output, null);
});

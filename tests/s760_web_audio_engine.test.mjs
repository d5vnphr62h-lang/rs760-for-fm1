import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { BrowserSampleEngine } from '../web/s760-web-engine.js';

class FakeParam {
  constructor(value = 1) { this.value = value; this.calls = []; }
  setValueAtTime(value, time) { this.value = value; this.calls.push(['set', value, time]); }
  setTargetAtTime(value, time, constant) { this.value = value; this.calls.push(['target', value, time, constant]); }
  cancelScheduledValues(time) { this.calls.push(['cancel', time]); }
  exponentialRampToValueAtTime(value, time) { this.value = value; this.calls.push(['exp', value, time]); }
  linearRampToValueAtTime(value, time) { this.value = value; this.calls.push(['linear', value, time]); }
}

class FakeGain {
  constructor() { this.gain = new FakeParam(1); this.connected = false; }
  connect() { this.connected = true; }
  disconnect() { this.connected = false; }
}

class FakeSource {
  constructor() { this.playbackRate = new FakeParam(1); this.loop = false; this.started = false; this.stops = []; this.connected = false; }
  connect() { this.connected = true; }
  disconnect() { this.connected = false; }
  start() { this.started = true; }
  stop(time) { this.stops.push(time); }
}

class FakeAudioContext {
  constructor() {
    this.state = 'suspended';
    this.sampleRate = 48000;
    this.currentTime = 2;
    this.destination = {};
    this.sources = [];
    this.gains = [];
  }
  async resume() { this.state = 'running'; }
  async decodeAudioData() {
    return { duration: 1.5, sampleRate: 32000, length: 48000, numberOfChannels: 2 };
  }
  createBufferSource() { const source = new FakeSource(); this.sources.push(source); return source; }
  createGain() { const gain = new FakeGain(); this.gains.push(gain); return gain; }
}

function installAudioContext() {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = FakeAudioContext;
  return () => { if (previous === undefined) delete globalThis.AudioContext; else globalThis.AudioContext = previous; };
}

test('loads a decoded stereo WAV and reports its resident PCM dimensions', async () => {
  const restore = installAudioContext();
  try {
    const engine = new BrowserSampleEngine();
    const info = await engine.loadArrayBuffer(new ArrayBuffer(16));
    assert.deepEqual(info, { duration: 1.5, sampleRate: 32000, frames: 48000, channels: 2 });
    assert.equal(engine.context.state, 'running');
    assert.equal(engine.buffer.length, 48000);
  } finally { restore(); }
});

test('sample voice uses root-key transposition, loop state, gain and a bounded release', async () => {
  const restore = installAudioContext();
  try {
    const engine = new BrowserSampleEngine({ releaseSeconds: 0.1 });
    await engine.loadArrayBuffer(new ArrayBuffer(16));
    engine.loopEnabled = true;
    const voice = engine.noteOn(72, 127);
    assert.equal(voice.source.started, true);
    assert.equal(voice.source.loop, true);
    assert.equal(voice.source.playbackRate.value, 2);
    assert.equal(voice.output.gain.value, 0.8);
    engine.noteOff(72);
    assert.equal(voice.releasing, true);
    assert.equal(voice.source.stops[0], 2.11);
  } finally { restore(); }
});

test('voice allocator steals a releasing voice before an active voice', async () => {
  const restore = installAudioContext();
  try {
    const engine = new BrowserSampleEngine({ maxVoices: 2 });
    await engine.loadArrayBuffer(new ArrayBuffer(16));
    const first = engine.noteOn(60);
    const second = engine.noteOn(64);
    engine.noteOff(60);
    const third = engine.noteOn(67);
    assert.equal(first.active, false);
    assert.equal(first.releasing, true);
    assert.equal(second.active, true);
    assert.equal(third.active, true);
    assert.equal(engine.voiceSteals, 1);
    assert.equal(engine.voices.filter(voice => voice.active).length, 2);
  } finally { restore(); }
});

test('all-notes-off retires every voice and master gain rejects non-finite input', async () => {
  const restore = installAudioContext();
  try {
    const engine = new BrowserSampleEngine();
    await engine.loadArrayBuffer(new ArrayBuffer(16));
    engine.noteOn(60);
    engine.noteOn(64);
    engine.stopAll();
    assert.equal(engine.voices.length, 0);
    assert.throws(() => engine.setMasterGain(Number.NaN), RangeError);
    engine.setMasterGain(2);
    assert.equal(engine.masterGain, 1);
  } finally { restore(); }
});

test('constructor and decoded sample contracts reject invalid limits and non-stereo formats', async () => {
  assert.throws(() => new BrowserSampleEngine({ maxVoices: 0 }), RangeError);
  assert.throws(() => new BrowserSampleEngine({ maxVoices: 1.5 }), RangeError);
  assert.throws(() => new BrowserSampleEngine({ releaseSeconds: -0.1 }), RangeError);
  const restore = installAudioContext();
  try {
    class MultiChannelContext extends FakeAudioContext {
      async decodeAudioData() { return { duration: 1, sampleRate: 48000, length: 48000, numberOfChannels: 6 }; }
    }
    globalThis.AudioContext = MultiChannelContext;
    const engine = new BrowserSampleEngine();
    await assert.rejects(engine.loadArrayBuffer(new ArrayBuffer(16)), /mono or stereo/);
  } finally { restore(); }
});

test('graph playback can select an independent sample buffer and root key per note', async () => {
  const restore = installAudioContext();
  try {
    const engine = new BrowserSampleEngine();
    await engine.loadArrayBuffer(new ArrayBuffer(16));
    const graphSample = { duration: 2, sampleRate: 44100, length: 88200, numberOfChannels: 1 };
    const voice = engine.noteOn(60, 100, graphSample, 72);
    assert.equal(voice.source.buffer, graphSample);
    assert.equal(voice.source.playbackRate.value, 0.5);
  } finally { restore(); }
});

test('standalone audition WAV takes precedence over a loaded S-760 object graph', async () => {
  const app = await readFile(new URL('../web/app.js', import.meta.url), 'utf8');
  const keyboardHandler = app.slice(app.indexOf("key.addEventListener('pointerdown'"), app.indexOf("const release = event", app.indexOf("key.addEventListener('pointerdown'")));
  assert.match(keyboardHandler, /if \(sampleInfo && engine\.buffer\)\s*\{[\s\S]*?startedVoice = engine\.noteOn\(item\.note, 100\);[\s\S]*?\} else if \(objectGraph\)/);
  const importHandler = app.slice(app.indexOf('async function importWavFiles'), app.indexOf('fitStage();'));
  assert.match(importHandler, /sampleInfo = null;\s*engine\.buffer = null;/);
});


test('ensureAudio rejects when the browser refuses to resume its audio context', async () => {
  const restore = installAudioContext();
  try {
    class StuckSuspendedContext extends FakeAudioContext {
      async resume() { /* Simulate an iOS/browser resume refusal. */ }
    }
    globalThis.AudioContext = StuckSuspendedContext;
    const engine = new BrowserSampleEngine();
    await assert.rejects(engine.ensureAudio(), /did not enter the running state/);
    assert.equal(engine.context.state, 'suspended');
  } finally { restore(); }
});

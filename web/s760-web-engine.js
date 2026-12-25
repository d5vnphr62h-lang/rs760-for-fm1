export const KEYBOARD_FIRST_NOTE = 60;
export const KEYBOARD_NOTE_COUNT = 27;
export const MAX_BROWSER_VOICES = 4;

export function midiToFrequency(note) {
  if (!Number.isInteger(note) || note < 0 || note > 127) throw new RangeError('MIDI note must be an integer from 0 to 127');
  return 440 * (2 ** ((note - 69) / 12));
}
export function playbackRateForNote(note, rootKey, fineTuneCents = 0) {
  if (!Number.isInteger(note) || note < 0 || note > 127) throw new RangeError('MIDI note must be an integer from 0 to 127');
  if (!Number.isInteger(rootKey) || rootKey < 0 || rootKey > 127) throw new RangeError('Root key must be an integer from 0 to 127');
  if (!Number.isFinite(fineTuneCents) || fineTuneCents < -100 || fineTuneCents > 100) throw new RangeError('Fine tune must be between -100 and +100 cents');
  return 2 ** ((note - rootKey + fineTuneCents / 100) / 12);
}
export function keyboardNotes(first = KEYBOARD_FIRST_NOTE, count = KEYBOARD_NOTE_COUNT) {
  if (!Number.isInteger(first) || !Number.isInteger(count) || count < 1 || first < 0 || first + count - 1 > 127) throw new RangeError('Invalid keyboard MIDI range');
  const blackClasses = new Set([1, 3, 6, 8, 10]);
  let whiteIndex = 0;
  return Array.from({ length: count }, (_, index) => {
    const note = first + index, black = blackClasses.has(note % 12);
    const position = black ? whiteIndex : whiteIndex++;
    return { note, black, whiteIndex: position, label: noteName(note) };
  });
}
export function noteName(note) {
  const names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  return `${names[note % 12]}${Math.floor(note / 12) - 1}`;
}
export function chooseVoiceToSteal(voices) {
  if (!Array.isArray(voices) || voices.length === 0) return -1;
  const releasing = voices.filter(voice => voice && voice.active && voice.releasing);
  const pool = releasing.length ? releasing : voices.filter(voice => voice && voice.active);
  if (!pool.length) return -1;
  return voices.indexOf(pool.reduce((a, b) => a.startedAt <= b.startedAt ? a : b));
}
export class BrowserSampleEngine {
  constructor({ maxVoices = MAX_BROWSER_VOICES, releaseSeconds = 0.09 } = {}) {
    if (!Number.isInteger(maxVoices) || maxVoices < 1 || maxVoices > 32) throw new RangeError('maxVoices must be an integer from 1 to 32');
    if (!Number.isFinite(releaseSeconds) || releaseSeconds < 0 || releaseSeconds > 5) throw new RangeError('releaseSeconds must be finite and between 0 and 5');
    this.maxVoices = maxVoices; this.releaseSeconds = releaseSeconds;
    this.context = null; this.buffer = null; this.voices = [];
    this.rootKey = 60; this.fineTuneCents = 0; this.loopEnabled = false;
    this.masterGain = 0.8; this.voiceSteals = 0; this.lastHandle = 0;
  }
  async ensureAudio() {
    if (!this.context) {
      const AudioContextClass = globalThis.AudioContext || globalThis.webkitAudioContext;
      if (!AudioContextClass) throw new Error('Web Audio API is not available in this browser.');
      this.context = new AudioContextClass();
    }
    if (this.context.state !== 'running') await this.context.resume();
    return this.context;
  }
  async decodeSample(arrayBuffer) {
    const context = await this.ensureAudio();
    if (!(arrayBuffer instanceof ArrayBuffer) || arrayBuffer.byteLength < 12) throw new TypeError('Expected a non-empty WAV ArrayBuffer.');
    const decoded = await context.decodeAudioData(arrayBuffer.slice(0));
    if (!decoded || !Number.isInteger(decoded.length) || decoded.length < 1 ||
        !Number.isInteger(decoded.numberOfChannels) || decoded.numberOfChannels < 1 || decoded.numberOfChannels > 2 ||
        !Number.isFinite(decoded.sampleRate) || decoded.sampleRate <= 0 ||
        !Number.isFinite(decoded.duration) || decoded.duration <= 0) {
      throw new Error('The selected file did not decode to a valid mono or stereo audio buffer.');
    }
    return decoded;
  }
  async loadArrayBuffer(arrayBuffer) {
    const decoded = await this.decodeSample(arrayBuffer);
    this.stopAll(); this.buffer = decoded;
    return { duration: decoded.duration, sampleRate: decoded.sampleRate, frames: decoded.length, channels: decoded.numberOfChannels };
  }
  setMasterGain(value) {
    const numeric = Number(value);
    if (!Number.isFinite(numeric)) throw new RangeError('Master gain must be finite.');
    this.masterGain = Math.max(0, Math.min(1, numeric));
    for (const voice of this.voices) if (voice.active) {
      voice.output.gain.setTargetAtTime(this.masterGain * voice.velocity, this.context.currentTime, 0.008);
    }
  }
  noteOn(note, velocity = 100, sampleBuffer = this.buffer, rootKey = this.rootKey) {
    if (!sampleBuffer) throw new Error('Load a WAV sample before playing.');
    if (!Number.isInteger(note) || note < 0 || note > 127) throw new RangeError('Invalid MIDI note.');
    if (!Number.isFinite(velocity) || velocity <= 0 || velocity > 127) return null;
    if (!Number.isInteger(rootKey) || rootKey < 0 || rootKey > 127) throw new RangeError('Invalid sample root key.');
    const context = this.context;
    if (!context || context.state !== 'running') throw new Error('Enable browser audio before starting a sample voice.');
    const active = this.voices.filter(voice => voice.active);
    if (active.length >= this.maxVoices) {
      const index = chooseVoiceToSteal(this.voices);
      if (index >= 0) { this.#retire(this.voices[index], 0.005); this.voiceSteals += 1; }
    }
    const source = context.createBufferSource(), output = context.createGain();
    const normalizedVelocity = velocity / 127;
    source.buffer = sampleBuffer;
    source.playbackRate.setValueAtTime(playbackRateForNote(note, rootKey, this.fineTuneCents), context.currentTime);
    source.loop = this.loopEnabled;
    if (source.loop) { source.loopStart = 0; source.loopEnd = sampleBuffer.duration; }
    output.gain.setValueAtTime(this.masterGain * normalizedVelocity, context.currentTime);
    source.connect(output); output.connect(context.destination);
    // handle is unique for the lifetime of this engine; use it with noteOffByHandle().
    const voice = { handle: ++this.lastHandle, note, velocity: normalizedVelocity, source, output, startedAt: context.currentTime, active: true, releasing: false };
    source.onended = () => {
      voice.active = false;
      try { source.disconnect(); output.disconnect(); } catch { /* already disconnected */ }
      this.voices = this.voices.filter(item => item !== voice);
    };
    this.voices.push(voice); source.start();
    return voice;
  }
  isHeld(handle) {
    return this.voices.some(item => item.handle === handle && item.active && !item.releasing);
  }
  /** True while the voice is sounding, including its release tail. */
  isActive(handle) {
    return this.voices.some(item => item.handle === handle && item.active);
  }
  /** Primary release API: releases exactly one voice. Unknown or finished handles are ignored. */
  noteOffByHandle(handle) {
    const voice = this.voices.find(item => item.handle === handle);
    if (voice) this.#release(voice);
  }
  /** Immediately retires one exact voice handle (MIDI CC 120 All Sound Off). */
  stopByHandle(handle) {
    const voice = this.voices.find(item => item.handle === handle && item.active);
    if (!voice) return false;
    this.#retire(voice, 0);
    return true;
  }
  /**
   * Legacy pitch-only release (oldest held voice with this note). It ignores ownership,
   * so it must not be used for keyboard or MIDI routing; the app no longer calls it.
   */
  noteOff(note) {
    const voice = this.voices.filter(item => item.active && item.note === note && !item.releasing)
      .sort((a, b) => a.startedAt - b.startedAt)[0];
    if (voice) this.#release(voice);
  }
  stopAll() { for (const voice of [...this.voices]) this.#retire(voice, 0.015); this.voices = []; }
  #release(voice) {
    if (!voice.active || voice.releasing) return;
    voice.releasing = true;
    const now = this.context.currentTime;
    voice.output.gain.cancelScheduledValues(now);
    voice.output.gain.setValueAtTime(Math.max(0.0001, voice.output.gain.value), now);
    voice.output.gain.exponentialRampToValueAtTime(0.0001, now + this.releaseSeconds);
    voice.source.stop(now + this.releaseSeconds + 0.01);
  }
  #retire(voice, seconds) {
    if (!voice?.active) return;
    voice.releasing = true; voice.active = false;
    const now = this.context.currentTime;
    voice.output.gain.cancelScheduledValues(now);
    voice.output.gain.setValueAtTime(Math.max(0.0001, voice.output.gain.value), now);
    voice.output.gain.linearRampToValueAtTime(0, now + seconds);
    try { voice.source.stop(now + seconds + 0.005); } catch { /* already stopped */ }
  }
}

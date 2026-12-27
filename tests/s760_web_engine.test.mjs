import test from 'node:test';
import assert from 'node:assert/strict';
import { KEYBOARD_FIRST_NOTE, KEYBOARD_NOTE_COUNT, keyboardNotes, midiToFrequency, playbackRateForNote, chooseVoiceToSteal } from '../web/s760-web-engine.js';

test('virtual keyboard is exactly 27 musical notes from MIDI 60 through 86', () => {
  const notes = keyboardNotes();
  assert.equal(notes.length, KEYBOARD_NOTE_COUNT);
  assert.equal(notes[0].note, KEYBOARD_FIRST_NOTE);
  assert.equal(notes.at(-1).note, 86);
  assert.equal(notes.filter(key => key.black).length, 11);
  assert.equal(notes.filter(key => !key.black).length, 16);
});

test('root-key playback rate is unity and octave transposition is exact', () => {
  assert.equal(playbackRateForNote(60, 60), 1);
  assert.equal(playbackRateForNote(72, 60), 2);
  assert.equal(playbackRateForNote(48, 60), 0.5);
  assert.equal(playbackRateForNote(60, 60, 100), 2 ** (1 / 12));
});

test('MIDI frequency uses A4 = 440 Hz', () => {
  assert.equal(midiToFrequency(69), 440);
  assert.ok(Math.abs(midiToFrequency(81) - 880) < 1e-9);
});

test('invalid note and root-key inputs are rejected', () => {
  assert.throws(() => midiToFrequency(128), RangeError);
  assert.throws(() => playbackRateForNote(128, 60), RangeError);
  assert.throws(() => playbackRateForNote(60, 128), RangeError);
  assert.throws(() => playbackRateForNote(60, 60, 101), RangeError);
  assert.throws(() => keyboardNotes(120, 27), RangeError);
});

test('voice allocator steals oldest releasing voice before active voice', () => {
  const voices = [
    { active: true, releasing: false, startedAt: 1 },
    { active: true, releasing: true, startedAt: 3 },
    { active: true, releasing: true, startedAt: 2 },
  ];
  assert.equal(chooseVoiceToSteal(voices), 2);
  assert.equal(chooseVoiceToSteal([{ active: true, releasing: false, startedAt: 8 }, { active: true, releasing: false, startedAt: 4 }]), 1);
  assert.equal(chooseVoiceToSteal([]), -1);
});

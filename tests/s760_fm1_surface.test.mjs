import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { keyboardNotes } from '../web/s760-web-engine.js';

const html = await readFile(fileURLToPath(new URL('../web/index.html', import.meta.url)), 'utf8');
const css = await readFile(fileURLToPath(new URL('../web/styles.css', import.meta.url)), 'utf8');

test('FM-1 surface uses the fixed 1200x675 chassis and central 240px display', () => {
  assert.match(html, /id="stage"/);
  assert.match(html, /class="fm1-chassis"/);
  assert.match(html, /class="screen-well"/);
  assert.match(html, /class="screen-frame"/);
  assert.match(css, /#stage\{width:1200px;height:675px/);
  assert.match(css, /\.screen-frame\{width:256px;height:256px/);
});

test('the chassis uses the proven FM1UNE rotate-and-scale viewport transform', async () => {
  const app = await readFile(fileURLToPath(new URL('../web/app.js', import.meta.url)), 'utf8');
  assert.match(app, /const portrait = height > width/);
  assert.match(app, /const availableWidth = portrait \? height : width/);
  assert.match(app, /const availableHeight = portrait \? width : height/);
  assert.match(app, /rotate\(90deg\)/);
  assert.match(app, /const viewport = \$\('viewport'\)/);
  assert.match(app, /visual\?\.width/);
  assert.match(app, /viewport\.dataset\.orientation/);
  assert.match(css, /#viewport\{position:fixed;inset:0/);
  assert.match(css, /#stage\{position:relative;left:auto;top:auto;width:1200px;height:675px;margin:0/);
  assert.match(html, /id="viewport"/);
  assert.doesNotMatch(html, /id="rotate-banner"/);
});

test('all six S-760 pages remain reachable inside the display', () => {
  for (const page of ['performance', 'patch', 'partial', 'sample', 'disk', 'system']) {
    assert.match(html, new RegExp('data-page="' + page + '"'));
    assert.match(html, new RegExp('data-mode="' + page + '"'));
  }
});

test('the 27 FM-1 keys remain musical input only on MIDI notes 60 through 86', () => {
  const notes = keyboardNotes();
  assert.equal(notes.length, 27);
  assert.equal(notes[0].note, 60);
  assert.equal(notes.at(-1).note, 86);
  assert.equal(notes.filter(note => !note.black).length, 16);
  assert.equal(notes.filter(note => note.black).length, 11);
  assert.match(html, /id="keyboard"/);
});

test('the interface uses the Roland charcoal and neutral key palette, not the FM Tune accent palette', () => {
  assert.match(css, /--case:#292c30/);
  assert.match(css, /\.white-key\{/);
  assert.match(css, /\.black-key\{/);
  assert.doesNotMatch(css, /#a66b80|#c6a0ad|#89d8c1/);
});

test('all app-required controls and status nodes exist in the FM-1 display', () => {
  const required = ['audioDot','audioState','modeLabel','dirtyState','performanceName','partDisplay','patchName','voiceCount',
    'mainMessage','patchPageName','patchMessage','partialMessage','sampleName','sampleRate','sampleFrames',
    'sampleDuration','sampleChannels','samplePageMessage','sampleStatus','graphStatus','graphCounts','volumeSelect',
    'performanceSelect','partSelect','importBankButton','systemMessage','rootValue','rootKey','tuneValue','fineTune',
    'masterValue','master','loopToggle','audioButton','stopButton','loadButton','wavFile','wavBank','footerStatus','keyboard'];
  for (const id of required) assert.match(html, new RegExp('id="' + id + '"'), 'missing #' + id);
});

test('physical FM-1 encoders and function keys are actual interactive controls', () => {
  for (const encoder of ['master','select','presets','algorithm','root','tune','velocity','loop']) {
    assert.match(html, new RegExp('data-encoder="' + encoder + '"'));
  }
  assert.equal((html.match(/data-function="/g) || []).length, 12);
  assert.match(html, /id="octaveDown"/);
  assert.match(html, /id="octaveUp"/);
  assert.doesNotMatch(html, /<div class="knob-cap"/);
  assert.doesNotMatch(html, /<span>F(?:1[0-2]|[1-9])<\/span>/);
});

test('portrait uses the same FM-1 chassis rotated to landscape orientation', async () => {
  const app = await readFile(fileURLToPath(new URL('../web/app.js', import.meta.url)), 'utf8');
  assert.match(app, /const portrait = height > width/);
  assert.match(app, /rotate\(90deg\)/);
  assert.doesNotMatch(html, /ROTATE TO LANDSCAPE|id="rotate-banner"/);
  assert.doesNotMatch(css, /#viewport\.portrait-mode/);
});


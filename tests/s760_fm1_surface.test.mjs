import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { keyboardNotes } from '../web/s760-web-engine.js';
import { computeStageFit, PANEL_W, PANEL_H } from '../web/s760-stage-fit.js';
import { ENCODER_ACTIONS } from '../web/s760-knobs.js';

const read = name => readFile(fileURLToPath(new URL('../web/' + name, import.meta.url)), 'utf8');
const html = await read('index.html');
const css = await read('styles.css');

test('FM-1 panel is a single 880x420 chassis with the display in the bezel', () => {
  assert.equal(PANEL_W, 880);
  assert.equal(PANEL_H, 420);
  assert.match(html, /id="stage"/);
  assert.match(html, /class="fm1-chassis"/);
  assert.match(html, /class="screen-frame"/);
  assert.match(css, /#stage\{[^}]*width:880px;[^}]*height:420px/);
  assert.match(css, /transform-origin:0 0/);
  assert.doesNotMatch(css, /#stage\{[^}]*1200px/);
});

test('landscape fit: chassis fully visible and centred for real phone/desktop viewports', () => {
  for (const [w, h] of [[844, 390], [667, 375], [932, 430], [1280, 800], [1920, 1080]]) {
    const fit = computeStageFit(w, h);
    assert.equal(fit.portrait, false);
    const drawnW = PANEL_W * fit.scale, drawnH = PANEL_H * fit.scale;
    assert.ok(drawnW <= w + 1e-6 && drawnH <= h + 1e-6, `${w}x${h} overflows`);
    assert.ok(fit.left >= -1e-6 && fit.top >= -1e-6, `${w}x${h} cropped left/top`);
    assert.ok(Math.abs(fit.left - (w - drawnW) / 2) < 1e-6);
    assert.ok(Math.abs(fit.top - (h - drawnH) / 2) < 1e-6);
  }
});

test('portrait fit: panel is rotated 90deg and fully inside the viewport', () => {
  for (const [w, h] of [[390, 844], [360, 740], [768, 1024]]) {
    const fit = computeStageFit(w, h);
    assert.equal(fit.portrait, true);
    assert.match(fit.transform, /rotate\(90deg\)/);
    const drawnW = PANEL_H * fit.scale, drawnH = PANEL_W * fit.scale;
    assert.ok(drawnW <= w + 1e-6 && drawnH <= h + 1e-6, `${w}x${h} overflows`);
    assert.ok(fit.left >= -1e-6 && fit.top >= -1e-6);
    assert.ok(Math.abs(fit.left - (w - drawnW) / 2) < 1e-6);
    assert.ok(Math.abs(fit.top - (h - drawnH) / 2) < 1e-6);
  }
});

test('visual viewport offsets are included without changing local centring', () => {
  const fit = computeStageFit(600, 300, 17, 29);
  assert.equal(fit.left, 0);
  assert.ok(Math.abs(fit.top - 6.818181818181813) < 1e-9);
  assert.ok(fit.transform.startsWith('translate(17px, 35.'));
  assert.ok(fit.transform.includes('px) scale('));
  const portrait = computeStageFit(390, 844, 11, 23);
  assert.equal(portrait.originX, 11);
  assert.equal(portrait.originY, 23);
  assert.match(portrait.transform, /^translate\(/);
  assert.match(portrait.transform, /rotate\(90deg\)/);
});

test('mobile fit uses visual viewport dimensions, offsets, and scroll/resize events', async () => {
  const app = await read('app.js');
  assert.match(app, /visible\?\.width/);
  assert.match(app, /visible\?\.height/);
  assert.match(app, /visible\?\.offsetLeft/);
  assert.match(app, /visible\?\.offsetTop/);
  assert.match(app, /visualViewport\?\.addEventListener\('resize'/);
  assert.match(app, /visualViewport\?\.addEventListener\('scroll'/);
  assert.match(app, /screen\?\.orientation\?\.addEventListener/);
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

test('palette stays Roland charcoal, not the FM Tune accent palette', () => {
  assert.match(css, /--case:#292c30/);
  assert.match(css, /--key-white:#f0f0ed/);
  assert.match(css, /--key-black:#101215/);
  assert.doesNotMatch(css, /#a66b80|#c6a0ad|#89d8c1/);
});

test('all app-required controls and status nodes exist', () => {
  const required = ['audioDot','audioState','modeLabel','dirtyState','performanceName','partDisplay','patchName','voiceCount',
    'mainMessage','patchPageName','patchMessage','partialMessage','sampleName','sampleRate','sampleFrames',
    'sampleDuration','sampleChannels','samplePageMessage','sampleStatus','graphStatus','graphCounts','volumeSelect',
    'performanceSelect','partSelect','importBankButton','systemMessage','rootValue','rootKey','tuneValue','fineTune',
    'masterValue','master','loopToggle','audioButton','stopButton','loadButton','wavFile','wavBank','footerStatus','keyboard',
    'octDown','octUp'];
  for (const id of required) assert.match(html, new RegExp('id="' + id + '"'), 'missing #' + id);
});

test('every encoder in the markup has an action (knobs are not decoration)', () => {
  const used = [...html.matchAll(/data-enc="(\w+)"/g)].map(m => m[1]);
  assert.ok(used.length >= 8, 'expected 8 encoders, found ' + used.length);
  for (const name of used) assert.equal(typeof ENCODER_ACTIONS[name], 'function', 'no action for ' + name);
});

function fakeInput({ min, max, step = 1, value }) {
  const events = [];
  return { min: String(min), max: String(max), step: String(step), value: String(value), events,
    dispatchEvent(e) { events.push(e.type); return true; } };
}
function fakeSelect(n, idx) {
  const events = [];
  return { options: { length: n }, selectedIndex: idx, events, dispatchEvent(e) { events.push(e.type); return true; } };
}

test('encoder actions change the real controls and clamp at the ends', () => {
  const master = fakeInput({ min: 0, max: 100, value: 50 });
  const root = fakeInput({ min: 0, max: 127, value: 60 });
  const perf = fakeSelect(3, 0);
  const lookup = { master, rootKey: root, performanceSelect: perf };
  const $ = id => lookup[id];
  assert.equal(ENCODER_ACTIONS.master(1, $), true);
  assert.equal(master.value, '52');
  assert.deepEqual(master.events, ['input']);
  assert.equal(ENCODER_ACTIONS.root(-1, $), true);
  assert.equal(root.value, '59');
  assert.equal(ENCODER_ACTIONS.select(1, $), true);
  assert.equal(perf.selectedIndex, 1);
  assert.deepEqual(perf.events, ['change']);
  perf.selectedIndex = 0;
  assert.equal(ENCODER_ACTIONS.select(-1, $), false);
  master.value = '100';
  assert.equal(ENCODER_ACTIONS.master(1, $), false);
});

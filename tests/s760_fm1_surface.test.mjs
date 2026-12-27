import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { keyboardNotes } from '../web/s760-web-engine.js';
import { computeStageFit, PANEL_W, PANEL_H } from '../web/s760-stage-fit.js';
import { ENCODER_ACTIONS } from '../web/s760-knobs.js';
import { FM1_CONTROL_REGISTRY } from '../web/fm1-control-registry.js';

const read = name => readFile(fileURLToPath(new URL('../web/' + name, import.meta.url)), 'utf8');
const html = await read('index.html');
const css = await read('styles.css');

test('FM-1 panel is a single 1080x660 chassis with the display in the bezel', () => {
  assert.equal(PANEL_W, 1080);
  assert.equal(PANEL_H, 660);
  assert.match(html, /id="viewport"/);
  assert.match(html, /id="safe"/);
  assert.match(html, /id="stage"/);
  assert.match(html, /class="fm1-chassis"/);
  assert.match(html, /class="screen-frame"/);
  assert.match(css, /#stage\{[^}]*width:1080px;[^}]*height:660px/);
  assert.doesNotMatch(css, /#stage\{[^}]*1200px/);
});

test('physical FM-1 control geometry is represented by the markup and grid', () => {
  assert.match(html, /id="encMaster"[^>]*left:58px;top:58px/);
  assert.match(html, /id="encSelect"[^>]*left:170px;top:58px/);
  assert.match(html, /id="encBank"[^>]*left:58px;top:190px/);
  assert.match(html, /id="encPart"[^>]*left:170px;top:190px/);
  assert.match(html, /data-enc="root"[^>]*left:590px;top:58px/);
  assert.match(html, /data-enc="tune"[^>]*left:700px;top:58px/);
  assert.match(html, /data-enc="loop"[^>]*left:810px;top:58px/);
  assert.match(html, /data-enc="page"[^>]*left:920px;top:58px/);
  assert.match(css, /grid-template-columns:repeat\(6,1fr\);grid-template-rows:repeat\(2,1fr\)/);
  assert.match(css, /\.keyboard\{left:34px;top:430px;width:1010px;height:196px;/);
});

test('twelve physical function keys are present in two rows of six', () => {
  for (const label of ['FX','SEL','ENV','LFO','EDIT','GLO','HOME','SAVE','ARP','SEQ','PLAY/STOP','REC']) {
    assert.match(html, new RegExp('>' + label.replace('/', '\\/') + '<'));
  }
  const nav = html.match(/<nav class="btn-grid"[\s\S]*?<\/nav>/)?.[0] || '';
  assert.equal((nav.match(/<button\b/g) || []).length, 12);
});

test('position comes from CSS centring, never from viewport offsets', async () => {
  const app = await read('app.js');
  // stage is centred by CSS on the safe-area box
  assert.match(css, /#stage\{[^}]*left:50%;[^}]*top:50%/);
  assert.match(css, /#stage\{[^}]*transform:translate\(-50%,-50%\)/);
  assert.match(css, /#viewport\{[^}]*position:fixed/);
  assert.match(css, /100dvh/);
  assert.match(css, /text-size-adjust:100%/);
  // JS measures its own container and observes it; it does not read visualViewport
  assert.ok(app.includes("$('safe')"));
  assert.ok(app.includes('getBoundingClientRect'));
  assert.ok(app.includes('new ResizeObserver'));
  assert.doesNotMatch(app, /visualViewport/);
  assert.doesNotMatch(app, /offsetLeft|offsetTop/);
});

test('fit returns scale + centred transform; chassis fits every landscape viewport', () => {
  for (const [w, h] of [[844, 390], [667, 375], [932, 430], [915, 412], [1280, 800], [1920, 1080]]) {
    const fit = computeStageFit(w, h);
    assert.equal(fit.portrait, false);
    assert.ok(PANEL_W * fit.scale <= w + 1e-6 && PANEL_H * fit.scale <= h + 1e-6, `${w}x${h} overflows`);
    // one dimension is exactly filled, so the panel is as large as it can be
    assert.ok(Math.abs(PANEL_W * fit.scale - w) < 1e-6 || Math.abs(PANEL_H * fit.scale - h) < 1e-6);
    assert.equal(fit.transform, `translate(-50%, -50%) scale(${fit.scale})`);
  }
});

test('portrait fit rotates the panel and fits the tall viewport', () => {
  for (const [w, h] of [[390, 844], [360, 740], [412, 915], [768, 1024]]) {
    const fit = computeStageFit(w, h);
    assert.equal(fit.portrait, true);
    assert.ok(PANEL_H * fit.scale <= w + 1e-6 && PANEL_W * fit.scale <= h + 1e-6, `${w}x${h} overflows`);
    assert.match(fit.transform, /^translate\(-50%, -50%\) rotate\(90deg\) scale\(/);
  }
});

test('degenerate sizes never produce NaN or zero scale', () => {
  for (const [w, h] of [[0, 0], [NaN, 300], [-5, 200], [1, 1]]) {
    const fit = computeStageFit(w, h);
    assert.ok(Number.isFinite(fit.scale) && fit.scale >= 0.1);
  }
});

test('all six S-760 pages remain reachable through the page encoder', async () => {
  const knobs = await read('s760-knobs.js');
  for (const page of ['performance', 'patch', 'partial', 'sample', 'disk', 'system']) {
    assert.match(html, new RegExp('data-page="' + page + '"'));
    assert.match(knobs, new RegExp("'" + page + "'"));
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
  const required = ['fxButton','envButton','lfoButton','audioDot','audioState','modeLabel','dirtyState','performanceName','partDisplay','patchName','voiceCount',
    'mainMessage','patchPageName','patchMessage','partialMessage','sampleName','sampleRate','sampleFrames',
    'sampleDuration','sampleChannels','samplePageMessage','sampleStatus','graphStatus','graphCounts','volumeSelect',
    'performanceSelect','partSelect','importBankButton','systemMessage','rootValue','rootKey','tuneValue','fineTune',
    'masterValue','master','loopToggle','audioButton','homeButton','saveButton','arpButton','seqButton','recButton','wavFile','wavBank','footerStatus','keyboard',
    'octDown','octUp'];
  for (const id of required) assert.match(html, new RegExp('id="' + id + '"'), 'missing #' + id);
});

test('FM-1 registry covers every physical encoder, function key, octave key and musical key', () => {
  const registry = FM1_CONTROL_REGISTRY;
  assert.equal(registry.encoders.length, 8);
  assert.equal(registry.functionKeys.length, 12);
  assert.equal(registry.octaveButtons.length, 2);
  assert.equal(registry.musicalKeyboard.noteCount, 27);
  for (const control of [...registry.encoders, ...registry.functionKeys, ...registry.octaveButtons]) {
    assert.ok(control.id && control.action && control.status, 'incomplete registry entry');
    if (registry.encoders.includes(control)) assert.match(html, new RegExp('data-enc="' + control.id + '"'), 'missing encoder ' + control.id);
    else assert.match(html, new RegExp('id="' + control.id + '"'), 'missing physical control ' + control.id);
  }
  assert.equal(registry.protocol.exactButtonNotes, null);
  assert.equal(registry.protocol.exactEncoderCCAssignments, null);
  assert.equal(registry.protocol.mappingStatus, 'SOURCE_VERIFICATION_REQUIRED');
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

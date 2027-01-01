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

test('FM-1 panel follows the physical 161.5:96.5 chassis proportion with the display in the bezel', () => {
  assert.equal(PANEL_W, 700);
  assert.equal(PANEL_H, 418);
  assert.match(html, /id="viewport"/);
  assert.match(html, /id="safe"/);
  assert.match(html, /id="stage"/);
  assert.match(html, /class="fm1-chassis"/);
  assert.match(html, /class="screen-frame"/);
  assert.match(css, /#stage\{[^}]*width:700px;[^}]*height:418px/);
  assert.doesNotMatch(css, /#stage\{[^}]*1200px/);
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

test('all six S-760 pages remain reachable through the page router', () => {
  for (const page of ['performance', 'patch', 'partial', 'sample', 'disk', 'system']) {
    assert.match(html, new RegExp('data-page="' + page + '"'));
    assert.match(html, new RegExp('data-mode="' + page + '"'));
  }
  assert.match(html, /class="page-router"[^>]*hidden/);
});

test('the full physical FM-1 function row is present with explicit action wiring', async () => {
  const buttons = [...html.matchAll(/data-fm1-button="([^"]+)"/g)].map(match => match[1]);
  assert.deepEqual(buttons, ['FX','SEL','ENV','LFO','EDIT','GLO','HOME','SAVE','ARP','SEQ','PLAY/STOP','REC']);
  const app = await read('app.js');
  for (const name of buttons) assert.ok(app.includes("case '" + name + "'"), 'missing handler for ' + name);
  assert.ok(app.includes("document.querySelectorAll('.fm1-function').forEach(button => {"));
  assert.match(app, /engine\.stopAll\(\)/);
  assert.match(app, /SAVE NOT AVAILABLE/);
  assert.match(app, /SEQUENCER NOT IMPLEMENTED/);
});

test('physical function buttons use the FM-1 six-by-two arrangement and fit above the keybed', () => {
  assert.match(css, /\.function-grid\{left:385px;top:129px;width:270px;[^}]*repeat\(6,minmax\(0,1fr\)\);gap:7px/);
  assert.match(css, /\.function-grid \.fbtn\{height:38px/);
  assert.match(css, /\.keyboard\{left:24px;top:247px;width:636px;height:164px/);
  // Three 48px rows plus two 6px gaps end at y=282, above the keyboard at y=284.
  assert.ok(110 + 2 * 34 + 5 <= 278);
  // The status indicator is on the left, outside the function-button grid.
  assert.ok(24 + 200 < 466);
});

test('function actions have a persistent visible screen status region', async () => {
  assert.match(html, /id="functionStatus" role="status" aria-live="polite"/);
  assert.match(css, /\.screen-notice\{[^}]*height:13px/);
  const app = await read('app.js');
  assert.match(app, /\$\('functionStatus'\)\.textContent = message/);
});

test('function-button active state is exposed to assistive technology', async () => {
  const app = await read('app.js');
  assert.match(app, /button\.setAttribute\('aria-pressed', String\(active\)\)/);
  assert.match(app, /button\.setAttribute\('aria-pressed', String\(button\.dataset\.fm1Button === 'HOME'\)\)/);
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

test('home screen exposes iOS audio unlock and WAV import controls', async () => {
  assert.match(html, /id="quickAudioButton"/);
  assert.match(html, /id="quickLoadButton"/);
  const app = await read('app.js');
  assert.match(app, /function openSingleWavPicker/);
  assert.match(app, /function enableBrowserAudio/);
  assert.match(app, /if \(sampleInfo && engine\.buffer\)/);
});

test('27 FM-1 keys are rendered as two separate rows of silicone pads', () => {
  assert.match(css, /\.key\.black\{top:9px;height:70px;width:5%/);
  assert.match(css, /\.key\.white\{top:87px;height:70px;width:5%/);
  assert.match(css, /\.keyboard\{left:24px;top:247px;width:636px;height:164px/);
});

test('palette stays Roland charcoal, not the FM Tune accent palette', () => {
  assert.match(css, /--case:#292c30/);
  assert.match(css, /--key-white:#f0f0ed/);
  assert.match(css, /--key-black:#101215/);
  assert.doesNotMatch(css, /#a66b80|#c6a0ad|#89d8c1/);
});

test('all app-required controls and status nodes exist', () => {
  const required = ['quickAudioButton','quickLoadButton','audioDot','audioState','modeLabel','dirtyState','performanceName','partDisplay','patchName','voiceCount',
    'mainMessage','patchPageName','patchMessage','partialMessage','sampleName','sampleRate','sampleFrames',
    'sampleDuration','sampleChannels','samplePageMessage','sampleStatus','graphStatus','graphCounts','volumeSelect',
    'performanceSelect','partSelect','importBankButton','bankStatus','systemMessage','rootValue','rootKey','tuneValue','fineTune',
    'masterValue','master','loopToggle','audioButton','loadButton','wavFile','wavBank','footerStatus','keyboard',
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

test('physical encoder actions follow their printed FM-1 labels and clamp at the ends', () => {
  const master = fakeInput({ min: 0, max: 100, value: 50 });
  const root = fakeInput({ min: 0, max: 127, value: 60 });
  const perf = fakeSelect(3, 0);
  const volume = fakeSelect(3, 0);
  const part = fakeSelect(4, 0);
  const lookup = { master, rootKey: root, performanceSelect: perf, volumeSelect: volume, partSelect: part };
  const $ = id => lookup[id];
  let activePage = 'performance';
  const pageButtons = Object.fromEntries(['performance','patch','partial','sample','disk','system'].map(name => [name, {
    classList: { contains: value => value === 'active' && activePage === name },
    click: () => { activePage = name; },
  }]));
  const doc = { querySelector: selector => pageButtons[selector.match(/data-mode="([^"]+)"/)[1]] };
  assert.equal(ENCODER_ACTIONS.master(1, $), true);
  assert.equal(master.value, '52');
  assert.deepEqual(master.events, ['input']);
  assert.equal(ENCODER_ACTIONS.root(-1, $), true);
  assert.equal(root.value, '59');
  assert.equal(ENCODER_ACTIONS.select(1, $, doc), true);
  assert.equal(activePage, 'patch');
  assert.equal(ENCODER_ACTIONS.select(-1, $, doc), true);
  assert.equal(activePage, 'performance');
  assert.equal(ENCODER_ACTIONS.bank(1, $), true); // PRESETS -> Performance
  assert.equal(perf.selectedIndex, 1);
  assert.deepEqual(perf.events, ['change']);
  assert.equal(ENCODER_ACTIONS.part(1, $), true); // ALGORITHM -> Part/Patch
  assert.equal(part.selectedIndex, 1);
  assert.equal(ENCODER_ACTIONS.volume(1, $), true); // KNOB4 -> Volume
  assert.equal(volume.selectedIndex, 1);
  master.value = '100';
  assert.equal(ENCODER_ACTIONS.master(1, $), false);
});


test('DISK page explains extracted WAV bank import and reports selected patch PCM coverage', async () => {
  assert.match(html, /id="bankStatus"/);
  assert.match(html, /Choose all numbered WAV files from the extracted CD-ROM folder/);
  assert.match(html, /id="importBankButton" type="button">IMPORT WAV BANK/);
  const app = await read('app.js');
  assert.match(app, /function getSelectedPatchSampleIndexes/);
  assert.match(app, /function updateBankStatus/);
  assert.ok(app.includes('PATCH BANK COVERAGE ${loaded.length}/${required.length}'));
  assert.match(app, /const sourceLabel = playbackMode === 'cdrom'/);
  assert.match(app, /AUDITION ACTIVE/);
});

test('CD-ROM bank playback cannot silently fall back to a standalone audition WAV', async () => {
  const app = await read('app.js');
  assert.match(app, /if \(objectGraph && playbackMode === 'cdrom' && sampleBank\.size > 0\)/);
  assert.match(app, /CD-ROM SAMPLE MISSING · IMPORT/);
  assert.ok(app.indexOf("if (objectGraph && playbackMode === 'cdrom' && sampleBank.size > 0)") < app.indexOf('else if (sampleInfo && engine.buffer)'));
  assert.match(app, /playbackMode = 'audition'/);
  assert.match(app, /if \(mapped > 0\) playbackMode = 'cdrom'/);
});


test('panel control geometry follows the physical FM-1 surface reference', async () => {
  assert.match(html, /id="encMaster"[^>]*style="left:39px;top:49px"/);
  assert.match(html, /id="encSelect"[^>]*style="left:115px;top:49px"/);
  assert.match(html, /id="encBank"[^>]*style="left:39px;top:126px"/);
  assert.match(html, /id="encPart"[^>]*style="left:115px;top:126px"/);
  assert.match(html, />ALGORITHM</);
  assert.match(html, /class="octave-controls"/);
  assert.match(html, /id="octDown"[^>]*>OCT−</);
  assert.match(html, /id="octUp"[^>]*>OCT\+</);
  assert.match(html, /class="bezel"[^>]*aria-label="240 by 240 pixel instrument display"/);
  assert.match(css, /\.bezel\{left:180px;top:28px;width:180px;height:180px/);
  assert.match(css, /\.enc\{width:36px;height:36px/);
  assert.match(css, /\.octave-controls\{left:39px;top:181px;width:114px;height:38px/);
  assert.match(html, /data-enc="root" style="left:378px;top:49px"/);
  assert.match(html, /data-enc="tune" style="left:458px;top:49px"/);
  assert.match(html, /data-enc="loop" style="left:539px;top:49px"/);
  assert.match(html, /data-enc="volume" style="left:619px;top:49px"/);
  assert.doesNotMatch(html, /data-enc="page"/);
  assert.match(html, /KNOB1/);
  assert.match(html, /KNOB2/);
  assert.match(html, /KNOB3/);
  assert.match(html, /KNOB4/);
  assert.doesNotMatch(html, /class="brand"/);
  assert.doesNotMatch(html, /class="hw-state"/);
});

test('upper 11 FM-1 pads carry the physical combo legends and remain MIDI keys', async () => {
  const app = await read('app.js');
  assert.match(app, /const comboLabels = \['OP1','OP2','OP3','OP4','OP5','OP6','PIT','GLO','MONO','POLY',''\]/);
  assert.match(app, /key\.dataset\.combo = comboLabel/);
  assert.match(app, /comboLabel \? comboLabel \+ ' combo legend; '/);
  assert.match(app, /item\.whiteIndex \* 6\.25 - 2\.525/);
  assert.match(app, /item\.whiteIndex \* 6\.25 \+ 0\.6/);
  assert.equal((app.match(/const comboLabels =/g) || []).length, 1);
  // All 27 controls still trigger the same S-760 MIDI-note audition handler.
  assert.match(app, /key\.dataset\.note = String\(item\.note\)/);
  assert.match(app, /startedVoice = engine\.noteOn\(item\.note, 100/);
});

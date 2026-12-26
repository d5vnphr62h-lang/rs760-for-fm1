import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { keyboardNotes } from '../web/s760-web-engine.js';
import { computeStageFit } from '../web/s760-stage-fit.js';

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

test('the chassis uses visual viewport measurements and a single stage-fit transform', async () => {
  const app = await readFile(fileURLToPath(new URL('../web/app.js', import.meta.url)), 'utf8');
  assert.match(html, /name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover"/);
  assert.doesNotMatch(html, /maximum-scale=1/);
  assert.ok(app.includes('window.visualViewport'));
  assert.ok(app.includes('computeStageFit'));
  assert.ok(app.includes('stage.style.transform = `translate3d('));
  assert.doesNotMatch(app, /viewport\\.style\\.(left|top|width|height)/);
  assert.ok(app.includes("visualViewport?.addEventListener('resize'"));
  assert.ok(app.includes("visualViewport?.addEventListener('scroll'"));
});

test('stage fit contains the full chassis in a landscape mobile viewport', () => {
  const fit = computeStageFit({ layoutWidth: 844, layoutHeight: 390, visibleWidth: 844, visibleHeight: 350, offsetTop: 40 });
  assert.equal(fit.scale, 350 / 675);
  assert.equal(fit.renderedHeight, 350);
  assert.equal(fit.renderedWidth, 1200 * 350 / 675);
  assert.equal(fit.translateX, 0);
  assert.equal(fit.translateY, 20);
});

test('stage fit centres against the visible viewport when browser chrome changes its offset', () => {
  const fit = computeStageFit({ layoutWidth: 844, layoutHeight: 390, visibleWidth: 844, visibleHeight: 300, offsetTop: 55 });
  assert.equal(fit.translateX, 0);
  assert.equal(fit.translateY, 10);
});

test('stage fit accounts for asymmetric safe-area padding', () => {
  const fit = computeStageFit({
    layoutWidth: 900, layoutHeight: 420, visibleWidth: 900, visibleHeight: 420,
    paddingLeft: 44, paddingRight: 0, paddingTop: 0, paddingBottom: 0,
  });
  assert.equal(fit.translateX, -22);
  assert.equal(fit.renderedWidth, 1200 * Math.min(856 / 1200, 420 / 675));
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
  assert.match(css, /--key-white:#f0f0ed/);
  assert.match(css, /--key-black:#101215/);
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

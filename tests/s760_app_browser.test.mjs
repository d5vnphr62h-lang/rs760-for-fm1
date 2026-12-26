import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import http from 'node:http';
import fs from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { chromium } from 'playwright';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../web');
let server, browser, baseUrl;

before(async () => {
  server = http.createServer(async (req, res) => {
    try {
      const pathname = decodeURIComponent(new URL(req.url, 'http://localhost').pathname);
      const target = path.resolve(root, '.' + pathname);
      if (!target.startsWith(root + path.sep) && target !== root) {
        res.writeHead(403).end(); return;
      }
      const bytes = await fs.readFile(target);
      const type = target.endsWith('.html') ? 'text/html'
        : target.endsWith('.js') ? 'text/javascript'
        : target.endsWith('.css') ? 'text/css'
        : target.endsWith('.json') ? 'application/json' : 'application/octet-stream';
      res.writeHead(200, { 'content-type': type, 'cache-control': 'no-store' }).end(bytes);
    } catch {
      res.writeHead(404).end('not found');
    }
  });
  await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
  baseUrl = `http://127.0.0.1:${server.address().port}/index.html`;
  browser = await chromium.launch({ headless: true });
});

after(async () => {
  await browser?.close();
  await new Promise(resolve => server?.close(resolve));
});

async function openApp() {
  const page = await browser.newPage();
  await page.addInitScript(() => {
    const makeParam = () => ({
      value: 1, setValueAtTime(v) { this.value = v; },
      cancelScheduledValues() {}, exponentialRampToValueAtTime(v) { this.value = v; },
      linearRampToValueAtTime(v) { this.value = v; }, setTargetAtTime(v) { this.value = v; },
    });
    class FakeAudioContext {
      constructor() { this.state = 'running'; this.currentTime = 0; this.sampleRate = 48000; this.destination = {}; }
      async resume() { this.state = 'running'; }
      async decodeAudioData() { return { duration: 1, sampleRate: 48000, length: 48000, numberOfChannels: 1 }; }
      createGain() { return { gain: makeParam(), connect() {}, disconnect() {} }; }
      createBufferSource() {
        const source = {
          playbackRate: makeParam(), buffer: null, loop: false, onended: null,
          connect() {}, disconnect() {}, start() {},
          stop(delay = 0) {
            if (source.ended) return;
            source.ended = true;
            setTimeout(() => source.onended?.(), Math.max(0, Number(delay) * 1000));
          },
        };
        return source;
      }
      close() { this.state = 'closed'; }
    }
    Object.defineProperty(window, 'AudioContext', { configurable: true, value: FakeAudioContext });

    class FakePort {
      constructor(id, name, manufacturer = 'M-VAVE') { this.id = id; this.name = name; this.manufacturer = manufacturer; this.state = 'connected'; this.listeners = new Map(); }
      addEventListener(type, fn) { const list = this.listeners.get(type) || new Set(); list.add(fn); this.listeners.set(type, list); }
      removeEventListener(type, fn) { this.listeners.get(type)?.delete(fn); }
      open() { return Promise.resolve(this); }
      emit(data) { for (const fn of this.listeners.get('midimessage') || []) fn({ data: Uint8Array.from(data), timeStamp: performance.now() }); }
    }
    const p = new FakePort('fm1-a', 'FM-1 Input');
    const q = new FakePort('fm1-b', 'Backup MIDI Input', 'Generic');
    const inputs = new Map([[p.id, p], [q.id, q]]);
    const outputs = new Map();
    const accessListeners = new Set();
    const access = {
      inputs, outputs,
      addEventListener(type, fn) { if (type === 'statechange') accessListeners.add(fn); },
      removeEventListener(type, fn) { if (type === 'statechange') accessListeners.delete(fn); },
    };
    Object.defineProperty(navigator, 'requestMIDIAccess', { configurable: true, value: async () => access });
    window.__midiTest = {
      p, q, inputs,
      emit(port, bytes) { (port === 'q' ? q : p).emit(bytes); },
      disconnect(port = 'p') {
        const item = port === 'q' ? q : p;
        item.state = 'disconnected'; inputs.delete(item.id);
        for (const fn of accessListeners) fn({ port: item });
      },
      reconnect(port = 'p') {
        const item = port === 'q' ? q : p;
        item.state = 'connected'; inputs.set(item.id, item);
        for (const fn of accessListeners) fn({ port: item });
      },
    };
  });
  // Keep the application in its supported single-WAV audition path. This still
  // loads the real app.js and its real MIDI UI/ownership event handlers.
  await page.route('**/s760-cdrom-graph.json.gz.b64', route => route.fulfill({ status: 404, body: 'fixture: graph intentionally unavailable' }));
  await page.goto(baseUrl);
  await page.locator('#wavFile').setInputFiles({
    name: 'browser-integration-fixture.wav',
    mimeType: 'audio/wav',
    buffer: Buffer.from('RIFF----WAVEfmt '),
  });
  await page.waitForFunction(() => document.querySelector('#sampleStatus')?.textContent === 'AUDITION WAV READY');
  await page.locator('[data-mode="system"]').click();
  await page.locator('#midiConnect').click();
  await page.waitForFunction(() => document.querySelector('#midiStatus')?.dataset.state === 'connected');
  return page;
}

async function mouseDownKey(page, key) {
  await key.scrollIntoViewIfNeeded();
  const box = await key.boundingBox();
  await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
  await page.mouse.down();
}
async function mouseUpKey(page) { await page.mouse.up(); }

const count = page => page.locator('#voiceCount').textContent();
const waitCount = (page, expected) => page.waitForFunction(
  value => document.querySelector('#voiceCount')?.textContent.trim() === value, expected,
);
const emit = (page, bytes, port = 'p') => page.evaluate(({ bytes, port }) => window.__midiTest.emit(port, bytes), { bytes, port });
const noteOn = (channel = 1, note = 60) => [0x90 | (channel - 1), note, 100];
const noteOff = (channel = 1, note = 60) => [0x80 | (channel - 1), note, 0];

test('B01 real app keyboard pointer press/release starts and releases one voice', async () => {
  const page = await openApp();
  try {
    assert.equal(await page.locator('#keyboard .key').count(), 27);
    const key = page.locator('#keyboard [data-note="60"]');
    await mouseDownKey(page, key);
    await waitCount(page, '01 / 04');
    await mouseUpKey(page);
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});

test('B02 real MIDI UI connects and routes Note On/Off through app.js', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn());
    await waitCount(page, '01 / 04');
    await emit(page, noteOff());
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});

test('B03 keyboard release leaves a same-pitch MIDI voice playing', async () => {
  const page = await openApp();
  try {
    const key = page.locator('#keyboard [data-note="60"]');
    await mouseDownKey(page, key);
    await waitCount(page, '01 / 04');
    await emit(page, noteOn());
    await waitCount(page, '02 / 04');
    await mouseUpKey(page);
    await page.waitForTimeout(140);
    await waitCount(page, '01 / 04');
  } finally { await page.close(); }
});

test('B04 MIDI Note Off leaves a same-pitch keyboard voice playing', async () => {
  const page = await openApp();
  try {
    const key = page.locator('#keyboard [data-note="60"]');
    await mouseDownKey(page, key);
    await waitCount(page, '01 / 04');
    await emit(page, noteOn());
    await waitCount(page, '02 / 04');
    await emit(page, noteOff());
    await page.waitForTimeout(140);
    await waitCount(page, '01 / 04');
  } finally { await page.close(); }
});

test('B05 STOP clears voices and a fresh keyboard note starts normally', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn());
    await waitCount(page, '01 / 04');
    await page.locator('#stopButton').click();
    await waitCount(page, '00 / 04');
    await mouseDownKey(page, page.locator('#keyboard [data-note="60"]'));
    await waitCount(page, '01 / 04');
  } finally { await page.close(); }
});

test('B06 MIDI disconnect releases MIDI voices but preserves a keyboard voice', async () => {
  const page = await openApp();
  try {
    const key = page.locator('#keyboard [data-note="60"]');
    await mouseDownKey(page, key);
    await waitCount(page, '01 / 04');
    await emit(page, noteOn());
    await waitCount(page, '02 / 04');
    await page.evaluate(() => window.__midiTest.disconnect('p'));
    await page.waitForTimeout(140);
    await waitCount(page, '01 / 04');
    await mouseUpKey(page);
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});

test('B07 channel filter change invalidates old MIDI session and accepts the new channel', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn(1));
    await waitCount(page, '01 / 04');
    await page.locator('#midiChannel').selectOption('2');
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
    await emit(page, noteOn(1));
    await waitCount(page, '00 / 04');
    await emit(page, noteOn(2));
    await waitCount(page, '01 / 04');
  } finally { await page.close(); }
});

test('B08 switching MIDI input detaches the old port and routes the selected port', async () => {
  const page = await openApp();
  try {
    await page.locator('#midiInput').selectOption('fm1-b');
    await emit(page, noteOn(), 'p');
    await waitCount(page, '00 / 04');
    await emit(page, noteOn(), 'q');
    await waitCount(page, '01 / 04');
  } finally { await page.close(); }
});


test('B09 repeated same-owner Note On events release FIFO, one at a time', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn());
    await waitCount(page, '01 / 04');
    await emit(page, noteOn());
    await waitCount(page, '02 / 04');
    await emit(page, noteOff());
    await page.waitForTimeout(140);
    await waitCount(page, '01 / 04');
    await emit(page, noteOff());
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});

test('B10 same-pitch notes on separate MIDI channels have independent ownership', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn(1));
    await waitCount(page, '01 / 04');
    await emit(page, noteOn(2));
    await waitCount(page, '02 / 04');
    await emit(page, noteOff(1));
    await page.waitForTimeout(140);
    await waitCount(page, '01 / 04');
    await emit(page, noteOff(2));
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});

test('B11 MIDI CC120 silences only its channel immediately', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn(1));
    await waitCount(page, '01 / 04');
    await emit(page, noteOn(2));
    await waitCount(page, '02 / 04');
    await emit(page, [0xb0, 120, 0]);
    await waitCount(page, '01 / 04');
    await emit(page, noteOff(2));
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});

test('B12 MIDI CC123 releases only its channel and preserves other channels', async () => {
  const page = await openApp();
  try {
    await emit(page, noteOn(1));
    await waitCount(page, '01 / 04');
    await emit(page, noteOn(2));
    await waitCount(page, '02 / 04');
    await emit(page, [0xb0, 123, 0]);
    await page.waitForTimeout(140);
    await waitCount(page, '01 / 04');
    await emit(page, noteOff(2));
    await page.waitForTimeout(140);
    await waitCount(page, '00 / 04');
  } finally { await page.close(); }
});


test('B14 same WAV file can be selected again after the input is reset', async () => {
  const page = await openApp();
  try {
    const input = page.locator('#wavFile');
    assert.equal(await input.inputValue(), '', 'change handler must clear the file input after capturing FileList');
    await page.evaluate(() => { document.querySelector('#sampleStatus').textContent = 'RESELECT TEST PENDING'; });
    await input.setInputFiles({
      name: 'browser-integration-fixture.wav',
      mimeType: 'audio/wav',
      buffer: Buffer.from('RIFF----WAVEfmt '),
    });
    await page.waitForFunction(() => document.querySelector('#sampleStatus')?.textContent === 'AUDITION WAV READY');
    assert.equal(await input.inputValue(), '');
  } finally { await page.close(); }
});

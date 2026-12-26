import test from 'node:test';
import assert from 'node:assert/strict';
import { gunzipSync, gzipSync } from 'node:zlib';
import { importWavFiles, isSupportedWavFile, takeSelectedFiles } from '../web/s760-wav-import.js';
import { loadS760ObjectGraph } from '../web/s760-object-graph.js';

const graph = {
  schema_version: 1,
  counts: { volumes: 1, performances: 1, patches: 1, partials: 1, samples: 1 },
  volumes: [{ name: 'Test Volume', performances: [0] }],
  performances: [{ name: 'Test Performance', parts: [[1, 0]] }],
  patches: [{ name: 'Test Patch', key_zones: [[60, 72, 0]] }],
  partials: [{ name: 'Test Partial', sample_slots: [0, null, null, null] }],
  samples: [{ name: 'Test Sample' }],
};

function makeFile(name, bytes = new Uint8Array(16), type = 'audio/wav') {
  return {
    name, type, size: bytes.byteLength,
    async arrayBuffer() { return bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength); },
  };
}
function makeDeps(decode = async () => ({ duration: 1.25, sampleRate: 44100, length: 55125, numberOfChannels: 1 })) {
  const events = [];
  const sampleBank = new Map();
  const decodedSampleBank = new Map();
  const engine = {
    buffer: null,
    audioReadyCalls: 0,
    async ensureAudio() { this.audioReadyCalls++; },
    async decodeSample(bytes) { return decode(bytes); },
  };
  return { engine, sampleBank, decodedSampleBank, events, deps: {
    engine, sampleBank, decodedSampleBank, onState(state) { events.push(state); },
  } };
}

test('recognizes WAV by extension or supported MIME type and rejects unrelated files', () => {
  assert.equal(isSupportedWavFile({ name: 'VOICE.WAV', type: '' }), true);
  assert.equal(isSupportedWavFile({ name: 'voice', type: 'audio/x-wav' }), true);
  assert.equal(isSupportedWavFile({ name: 'notes.txt', type: 'text/plain' }), false);
});

test('captures selected files and resets input so the same file can be selected again', () => {
  const file = makeFile('voice.wav');
  const input = {
    files: [file],
    _value: 'C:\\fakepath\\voice.wav',
    get value() { return this._value; },
    set value(next) { this._value = next; if (next === '') this.files = []; },
  };
  assert.deepEqual(takeSelectedFiles(input), [file]);
  assert.equal(input.value, '');
  assert.deepEqual(takeSelectedFiles(input), []);
});

test('single WAV selection always enters direct audition mode, including a CD-ROM filename match', async () => {
  const f = makeDeps();
  const file = makeFile('001_Test_Sample.wav');
  const result = await importWavFiles([file], { ...f.deps, objectGraph: graph });
  assert.equal(result.status, 'audition-ready');
  assert.equal(f.engine.buffer, result.buffer);
  assert.equal(f.engine.audioReadyCalls, 1);
  assert.equal(result.info.frames, 55125);
  assert.equal(f.sampleBank.get(0), file, 'filename match remains available for later bank/graph use');
  assert.deepEqual(f.events.map(x => x.status), ['reading', 'decoding', 'audition-ready']);
});


test('a stale single-WAV decode cannot overwrite a newer import', async () => {
  let current = true;
  let finishDecode;
  let markDecodeStarted;
  const decodeStarted = new Promise(resolve => { markDecodeStarted = resolve; });
  const f = makeDeps(() => {
    markDecodeStarted();
    return new Promise(resolve => { finishDecode = resolve; });
  });
  const oldImport = importWavFiles([makeFile('older.wav')], {
    ...f.deps,
    isCurrent: () => current,
  });
  await decodeStarted;

  const newerBuffer = { duration: 2, sampleRate: 48000, length: 96000, numberOfChannels: 1 };
  f.engine.buffer = newerBuffer;
  current = false;
  finishDecode({ duration: 1, sampleRate: 44100, length: 44100, numberOfChannels: 1 });

  const result = await oldImport;
  assert.equal(result.status, 'stale');
  assert.equal(f.engine.buffer, newerBuffer);
  assert.deepEqual(f.events.map(x => x.status), ['reading', 'decoding']);
});

test('decode failure is returned and surfaced as an explicit error state', async () => {
  const f = makeDeps(async () => { throw new Error('unsupported WAV encoding'); });
  const result = await importWavFiles([makeFile('bad.wav')], f.deps);
  assert.equal(result.status, 'error');
  assert.match(result.message, /unsupported WAV encoding/);
  assert.equal(f.events.at(-1).status, 'error');
});

test('file read failure is surfaced rather than silently ignored', async () => {
  const f = makeDeps();
  const file = { name: 'unreadable.wav', type: 'audio/wav', async arrayBuffer() { throw new Error('read denied'); } };
  const result = await importWavFiles([file], f.deps);
  assert.equal(result.status, 'error');
  assert.match(result.message, /read denied/);
});

test('bank WAV filenames map to graph sample slots and invalidate decoded cache', async () => {
  const f = makeDeps();
  f.decodedSampleBank.set(0, { stale: true });
  const file = makeFile('001_Test_Sample.wav');
  const result = await importWavFiles([file], { ...f.deps, objectGraph: graph });
  assert.equal(result.status, 'bank-ready');
  assert.equal(f.sampleBank.get(0), file);
  assert.equal(f.decodedSampleBank.has(0), false);
  assert.equal(result.mappedTotal, 1);
});

test('multiple unmatched WAV files do not silently claim a loaded bank', async () => {
  const f = makeDeps();
  const result = await importWavFiles([makeFile('one.wav'), makeFile('two.wav')], { ...f.deps, objectGraph: graph });
  assert.equal(result.status, 'error');
  assert.match(result.message, /NO WAV FILENAMES MATCH/);
});

test('bank selection while graph is pending returns a retryable loading error', async () => {
  const f = makeDeps();
  const result = await importWavFiles([makeFile('001_Test_Sample.wav'), makeFile('002_Other.wav')], f.deps);
  assert.equal(result.status, 'error');
  assert.match(result.message, /INDEX IS STILL LOADING/);
});

test('unsupported selection returns an explicit error state', async () => {
  const f = makeDeps();
  const result = await importWavFiles([makeFile('notes.txt', new Uint8Array(3), 'text/plain')], f.deps);
  assert.equal(result.status, 'error');
  assert.match(result.message, /NO SUPPORTED WAV/);
});

test('CD-ROM graph loader completes and validates a gzip/base64 graph', async () => {
  const previous = globalThis.fetch;
  const encoded = gzipSync(Buffer.from(JSON.stringify(graph))).toString('base64');
  globalThis.fetch = async () => new Response(encoded, { status: 200 });
  try {
    const loaded = await loadS760ObjectGraph('https://example.test/graph', { timeoutMs: 1000 });
    assert.equal(loaded.counts.samples, 1);
  } finally { globalThis.fetch = previous; }
});

test('CD-ROM graph loader reports HTTP failures clearly', async () => {
  const previous = globalThis.fetch;
  globalThis.fetch = async () => new Response('missing', { status: 404 });
  try {
    await assert.rejects(loadS760ObjectGraph('https://example.test/missing', { timeoutMs: 1000 }), /HTTP 404/);
  } finally { globalThis.fetch = previous; }
});

test('CD-ROM graph loader times out instead of remaining indefinitely in loading state', async () => {
  const previous = globalThis.fetch;
  globalThis.fetch = (_url, { signal }) => new Promise((resolve, reject) => {
    signal.addEventListener('abort', () => {
      const error = new Error('aborted');
      error.name = 'AbortError';
      reject(error);
    }, { once: true });
  });
  try {
    await assert.rejects(loadS760ObjectGraph('https://example.test/hang', { timeoutMs: 10 }), /timed out after 10 ms/);
  } finally { globalThis.fetch = previous; }
});

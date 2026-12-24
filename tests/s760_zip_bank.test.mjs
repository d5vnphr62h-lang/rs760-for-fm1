import test from 'node:test';
import assert from 'node:assert/strict';
import { openS760SampleZip } from '../web/s760-zip-bank.js';
import { S760DecodedSampleCache } from '../web/s760-decoded-cache.js';
import { deflateRawSync, gunzipSync } from 'node:zlib';
import { sampleWavFilename } from '../web/s760-object-graph.js';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';

function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) {
      crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function makeStoredZip(entries) {
  const enc = new TextEncoder();
  const localParts = [];
  const centralParts = [];
  let localOffset = 0;

  for (const item of entries) {
    const filename = enc.encode(item.name);
    const data = item.payload instanceof Uint8Array ? item.payload : new Uint8Array(item.payload);
    const method = item.method ?? 0;
    const compressed = method === 8 ? new Uint8Array(deflateRawSync(data)) : data;
    const declaredSize = item.declaredSize ?? data.length;
    const crc = (crc32(data) + (item.corruptCrc ? 1 : 0)) >>> 0;
    const local = new Uint8Array(30 + filename.length + compressed.length);
    const lv = new DataView(local.buffer);
    lv.setUint32(0, 0x04034b50, true);
    lv.setUint16(4, 20, true);
    lv.setUint16(8, method, true);
    lv.setUint32(14, crc, true);
    lv.setUint32(18, compressed.length, true);
    lv.setUint32(22, declaredSize, true);
    lv.setUint16(26, filename.length, true);
    local.set(filename, 30);
    local.set(compressed, 30 + filename.length);
    localParts.push(local);

    const central = new Uint8Array(46 + filename.length);
    const cv = new DataView(central.buffer);
    cv.setUint32(0, 0x02014b50, true);
    cv.setUint16(4, 20, true);
    cv.setUint16(6, 20, true);
    cv.setUint16(10, method, true);
    cv.setUint32(16, crc, true);
    cv.setUint32(20, compressed.length, true);
    cv.setUint32(24, declaredSize, true);
    cv.setUint16(28, filename.length, true);
    cv.setUint32(42, localOffset, true);
    central.set(filename, 46);
    centralParts.push(central);
    localOffset += local.length;
  }

  const centralSize = centralParts.reduce((sum, part) => sum + part.length, 0);
  const end = new Uint8Array(22);
  const ev = new DataView(end.buffer);
  ev.setUint32(0, 0x06054b50, true);
  ev.setUint16(8, entries.length, true);
  ev.setUint16(10, entries.length, true);
  ev.setUint32(12, centralSize, true);
  ev.setUint32(16, localOffset, true);
  return new Blob([...localParts, ...centralParts, end], { type: 'application/zip' });
}


test('indexes and resolves all 562 canonical CD-ROM sample filenames without reading their payloads', async () => {
  const encodedGraph = (await readFile(
    fileURLToPath(new URL('../web/data/s760-cdrom-graph.json.gz.b64', import.meta.url)),
    'utf8',
  )).trim();
  const graph = JSON.parse(gunzipSync(Buffer.from(encodedGraph, 'base64')).toString('utf8'));
  assert.equal(graph.samples.length, 562);

  const names = graph.samples.map((sample, index) => sampleWavFilename(sample, index));
  assert.equal(new Set(names.map(name => name.toLowerCase())).size, 562, 'all generated WAV names are unique');

  // One-byte marker payloads exercise the complete production filename map.
  // They deliberately do not pretend to be the original PCM/WAV contents.
  const entries = names.map((name, index) => ({
    name,
    payload: new Uint8Array([index & 0xff]),
  }));
  const archive = await openS760SampleZip(makeStoredZip(entries));
  assert.equal(archive.wavCount, 562);
  assert.equal(archive.mappedNameCount, 562);

  for (const name of names) {
    const entry = archive.getFile(name);
    assert.ok(entry, `missing canonical CD-ROM sample entry: ${name}`);
    assert.equal(entry.size, 1);
  }
  for (const index of [0, 280, 561]) {
    const bytes = new Uint8Array(await archive.getFile(names[index]).arrayBuffer());
    assert.deepEqual(bytes, new Uint8Array([index & 0xff]));
  }
});

test('indexes WAV names without reading or expanding their payloads', async () => {
  const payload = new Uint8Array([82, 73, 70, 70, 4, 0, 0, 0, 87, 65, 86, 69]);
  class CountingBlob extends Blob {
    constructor(parts, options) {
      super(parts, options);
      this.sliceCalls = [];
    }
    slice(start, end, type) {
      this.sliceCalls.push([start, end]);
      return super.slice(start, end, type);
    }
  }
  const source = new CountingBlob([makeStoredZip([
    { name: 'samples/001_Test.wav', payload },
    { name: 'docs/readme.txt', payload: new Uint8Array([1, 2, 3]) },
  ])]);
  const archive = await openS760SampleZip(source);
  assert.equal(source.sliceCalls.length, 2, 'indexing reads only EOCD and central directory');
  const entry = archive.getFile('001_Test.wav');
  assert.equal(archive.wavCount, 1);
  assert.equal(entry.name, '001_Test.wav');
  assert.equal(entry.size, payload.length);
  assert.equal(typeof entry.arrayBuffer, 'function');
  assert.equal(source.sliceCalls.length, 2, 'looking up an entry does not read its payload');
  assert.deepEqual(new Uint8Array(await entry.arrayBuffer()), payload);
  assert.equal(source.sliceCalls.length, 5, 'one entry read fetches its local header, name and payload');
});

test('rejects a corrupt WAV CRC only when that entry is read', async () => {
  const archive = await openS760SampleZip(makeStoredZip([
    { name: '001_Test.wav', payload: new Uint8Array([1, 2, 3, 4]), corruptCrc: true },
  ]));
  assert.equal(archive.getFile('001_Test.wav').name, '001_Test.wav');
  await assert.rejects(
    () => archive.getFile('001_Test.wav').arrayBuffer(),
    /CRC.*SIZE VALIDATION FAILED/,
  );
});

test('rejects archives with no WAV entries', async () => {
  await assert.rejects(
    () => openS760SampleZip(makeStoredZip([
      { name: 'readme.txt', payload: new Uint8Array([1]) },
    ])),
    /NO WAV SAMPLES/,
  );
});

test('rejects duplicate WAV basenames to avoid ambiguous sample mapping', async () => {
  await assert.rejects(
    () => openS760SampleZip(makeStoredZip([
      { name: 'bank-a/001_Test.wav', payload: new Uint8Array([1]) },
      { name: 'bank-b/001_Test.wav', payload: new Uint8Array([2]) },
    ])),
    /DUPLICATE WAV BASENAME/,
  );
});

test('returns null for a filename absent from the archive index', async () => {
  const archive = await openS760SampleZip(makeStoredZip([
    { name: '001_Test.wav', payload: new Uint8Array([1]) },
  ]));
  assert.equal(archive.getFile('999_Missing.wav'), null);
});

test('decoded sample cache enforces eight entries and refreshes least-recently-used order', () => {
  const cache = new S760DecodedSampleCache(8);
  for (let index = 0; index < 8; index++) cache.set(index, { index });
  assert.equal(cache.size, 8);
  assert.equal(cache.get(0).index, 0); // 0 becomes most recently used.
  cache.set(8, { index: 8 });
  assert.equal(cache.size, 8);
  assert.equal(cache.get(1), undefined); // 1 was least recently used.
  assert.equal(cache.get(0).index, 0);
  assert.equal(cache.get(8).index, 8);
});

test('decoded sample cache rejects invalid capacity and empty values', () => {
  assert.throws(() => new S760DecodedSampleCache(0), RangeError);
  assert.throws(() => new S760DecodedSampleCache(1.5), RangeError);
  const cache = new S760DecodedSampleCache(2);
  assert.throws(() => cache.set('empty', null), TypeError);
});

test('DEFLATE-compressed WAV payload is expanded only on demand and validated', async () => {
  const payload = new Uint8Array(8192);
  for (let index = 0; index < payload.length; index++) {
    payload[index] = (index * 17 + Math.floor(index / 31)) & 0xff;
  }
  const archive = await openS760SampleZip(makeStoredZip([
    { name: 'samples/deflated.wav', payload, method: 8 },
  ]));
  const entry = archive.getFile('deflated.wav');
  assert.equal(entry.size, payload.length);
  assert.deepEqual(new Uint8Array(await entry.arrayBuffer()), payload);
});

test('rejects unsupported compression methods during indexing', async () => {
  await assert.rejects(
    () => openS760SampleZip(makeStoredZip([
      { name: 'unsupported.wav', payload: new Uint8Array([1, 2]), method: 99 },
    ])),
    /UNSUPPORTED ZIP COMPRESSION METHOD 99/,
  );
});

test('DEFLATE output cannot exceed the declared uncompressed entry size', async () => {
  const payload = new Uint8Array(4096).fill(0x41);
  const archive = await openS760SampleZip(makeStoredZip([
    { name: 'oversized.wav', payload, method: 8, declaredSize: 64 },
  ]));
  await assert.rejects(
    () => archive.getFile('oversized.wav').arrayBuffer(),
    /DEFLATE OUTPUT EXCEEDS THE DECLARED SAMPLE SIZE/,
  );
});

test('DEFLATE output shorter than the declared size is rejected', async () => {
  const payload = new Uint8Array([1, 2, 3, 4]);
  const archive = await openS760SampleZip(makeStoredZip([
    { name: 'short.wav', payload, method: 8, declaredSize: 8 },
  ]));
  await assert.rejects(
    () => archive.getFile('short.wav').arrayBuffer(),
    /DEFLATE OUTPUT IS SHORTER/,
  );
});

test('application uses the current cache API and invalidates stale in-flight sample decodes', async () => {
  const app = await readFile(fileURLToPath(new URL('../web/app.js', import.meta.url)), 'utf8');
  assert.match(app, /decodedSampleBank\.get\(sampleIndex\)/);
  assert.doesNotMatch(app, /getDecodedSample\(/);
  assert.match(app, /sampleSourceGenerations/);
  assert.match(app, /sampleBank\.get\(sampleIndex\) === source/);
  assert.match(app, /replaceSampleSource\(index, entry\)/);
});

test('application cancels delayed keyboard and MIDI Note On after Note Off', async () => {
  const app = await readFile(fileURLToPath(new URL('../web/app.js', import.meta.url)), 'utf8');
  assert.match(app, /generation !== pressGeneration/);
  assert.match(app, /midiNoteGenerations\.set\(message\.note/);
  assert.match(app, /midiNoteGenerations\.get\(message\.note\) !== generation/);
});

test('rejects local and central general-purpose flag mismatches on first payload read', async () => {
  const blob = makeStoredZip([
    { name: '001_Test.wav', payload: new Uint8Array([1, 2, 3]) },
  ]);
  const bytes = new Uint8Array(await blob.arrayBuffer());
  // Local header flags are at byte 6; central-directory flags remain zero.
  new DataView(bytes.buffer).setUint16(6, 0x0008, true);
  const archive = await openS760SampleZip(new Blob([bytes]));
  await assert.rejects(
    () => archive.getFile('001_Test.wav').arrayBuffer(),
    /LOCAL\/CENTRAL ZIP HEADER MISMATCH/,
  );
});

test('rejects a local entry offset that points into the central directory', async () => {
  const blob = makeStoredZip([
    { name: '001_Test.wav', payload: new Uint8Array([1, 2, 3]) },
  ]);
  const bytes = new Uint8Array(await blob.arrayBuffer());
  const view = new DataView(bytes.buffer);
  const eocd = bytes.length - 22;
  const centralOffset = view.getUint32(eocd + 16, true);
  // Point the central entry's local-header offset at the central directory.
  view.setUint32(centralOffset + 42, centralOffset, true);
  await assert.rejects(
    () => openS760SampleZip(new Blob([bytes])),
    /INVALID LOCAL ZIP HEADER BOUNDS/,
  );
});

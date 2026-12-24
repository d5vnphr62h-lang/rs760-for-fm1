#!/usr/bin/env node
/**
 * Optional real-source integration check for the production ZIP loader.
 *
 * Run:
 *   node tests/validate_real_s760_zip.mjs /path/to/CDROM2-real-pcm-validation.zip
 *
 * The source ZIP is intentionally not committed: it contains the original
 * sample payloads. The test indexes and reads every canonical sample through
 * openS760SampleZip(), so CRC/size checks run in the production code path.
 */
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { gunzipSync } from 'node:zlib';
import { fileURLToPath } from 'node:url';
import { openS760SampleZip } from '../web/s760-zip-bank.js';
import { sampleWavFilename, validateS760ObjectGraph } from '../web/s760-object-graph.js';

const archivePath = process.argv[2];
if (!archivePath) {
  console.error('Usage: node tests/validate_real_s760_zip.mjs /path/to/sample-bank.zip');
  process.exit(2);
}

const graphAsset = fileURLToPath(new URL('../web/data/s760-cdrom-graph.json.gz.b64', import.meta.url));
const encodedGraph = (await readFile(graphAsset, 'utf8')).trim();
const graph = JSON.parse(gunzipSync(Buffer.from(encodedGraph, 'base64')).toString('utf8'));
validateS760ObjectGraph(graph);

const archiveBytes = await readFile(archivePath);
const archive = await openS760SampleZip(new Blob([archiveBytes], { type: 'application/zip' }));
assert.equal(archive.wavCount, graph.samples.length, 'ZIP WAV count must match the CD-ROM graph');
assert.equal(archive.mappedNameCount, graph.samples.length, 'all canonical WAV basenames must be unique and indexed');

const rates = new Set([22050, 24000, 32000, 44100]);
let totalWavBytes = 0;
let totalPcmBytes = 0;
let largestWavBytes = 0;

for (let index = 0; index < graph.samples.length; index++) {
  const name = sampleWavFilename(graph.samples[index], index);
  const entry = archive.getFile(name);
  assert.ok(entry, `missing canonical sample entry: ${name}`);

  // This invokes the production lazy-read, DEFLATE, size and CRC32 path.
  const wav = new Uint8Array(await entry.arrayBuffer());
  assert.equal(wav.byteLength, entry.size, `entry size mismatch: ${name}`);
  assert.equal(String.fromCharCode(...wav.subarray(0, 4)), 'RIFF', `RIFF header: ${name}`);
  assert.equal(String.fromCharCode(...wav.subarray(8, 12)), 'WAVE', `WAVE header: ${name}`);
  assert.equal(String.fromCharCode(...wav.subarray(12, 16)), 'fmt ', `fmt chunk: ${name}`);

  const view = new DataView(wav.buffer, wav.byteOffset, wav.byteLength);
  assert.equal(view.getUint32(4, true), wav.byteLength - 8, `RIFF length: ${name}`);
  assert.equal(view.getUint32(16, true), 16, `PCM fmt chunk length: ${name}`);
  assert.equal(view.getUint16(20, true), 1, `PCM format code: ${name}`);
  assert.equal(view.getUint16(22, true), 1, `mono channel count: ${name}`);
  assert.ok(rates.has(view.getUint32(24, true)), `unsupported sample rate: ${name}`);
  assert.equal(view.getUint16(34, true), 16, `16-bit sample depth: ${name}`);
  assert.equal(String.fromCharCode(...wav.subarray(36, 40)), 'data', `data chunk: ${name}`);
  assert.equal(view.getUint32(40, true), wav.byteLength - 44, `PCM data length: ${name}`);

  totalWavBytes += wav.byteLength;
  totalPcmBytes += wav.byteLength - 44;
  largestWavBytes = Math.max(largestWavBytes, wav.byteLength);
}

console.log(JSON.stringify({
  result: 'PASS',
  source: archivePath,
  indexedWavEntries: archive.wavCount,
  productionLoaderReads: graph.samples.length,
  totalWavBytes,
  totalPcmBytes,
  largestWavBytes,
}, null, 2));

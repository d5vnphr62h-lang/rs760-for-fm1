#!/usr/bin/env node
/**
 * Optional real-source S-760 ZIP validation with RIFF chunk-aware WAV parsing.
 * Usage: node tests/validate_real_s760_zip_riff.mjs /path/to/CDROM2.zip [--strict-sampler-loops]
 */
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { gunzipSync } from 'node:zlib';
import { fileURLToPath } from 'node:url';
import { openS760SampleZip } from '../web/s760-zip-bank.js';
import { sampleWavFilename, validateS760ObjectGraph } from '../web/s760-object-graph.js';
import { parseRiffWave } from './helpers/s760-riff-wave.js';

const archivePath = process.argv[2];
const strictSamplerLoops = process.argv.includes('--strict-sampler-loops');
if (!archivePath) {
  console.error('Usage: node tests/validate_real_s760_zip_riff.mjs /path/to/sample-bank.zip [--strict-sampler-loops]');
  process.exit(2);
}
const graphAsset = fileURLToPath(new URL('../web/data/s760-cdrom-graph.json.gz.b64', import.meta.url));
const encodedGraph = (await readFile(graphAsset, 'utf8')).trim();
const graph = JSON.parse(gunzipSync(Buffer.from(encodedGraph, 'base64')).toString('utf8'));
validateS760ObjectGraph(graph);
const archive = await openS760SampleZip(new Blob([await readFile(archivePath)], { type: 'application/zip' }));
assert.equal(archive.wavCount, graph.samples.length, 'ZIP WAV count must match graph sample count');
assert.equal(archive.mappedNameCount, graph.samples.length, 'canonical WAV basenames must be unique');
const rates = new Set([22050, 24000, 32000, 44100]);
const loopWarnings = [];
let totalWavBytes = 0, totalPcmBytes = 0, largestWavBytes = 0, smplChunkFiles = 0;
for (let index = 0; index < graph.samples.length; index++) {
  const name = sampleWavFilename(graph.samples[index], index);
  const entry = archive.getFile(name);
  assert.ok(entry, `missing canonical sample entry: ${name}`);
  const wav = new Uint8Array(await entry.arrayBuffer());
  assert.equal(wav.byteLength, entry.size, `entry size mismatch: ${name}`);
  const parsed = parseRiffWave(wav);
  assert.equal(parsed.format, 1, `expected PCM format: ${name}`);
  assert.equal(parsed.channels, 1, `expected mono: ${name}`);
  assert.ok(rates.has(parsed.sampleRate), `unsupported sample rate: ${name}`);
  assert.equal(parsed.bitsPerSample, 16, `expected PCM16: ${name}`);
  assert.equal(parsed.byteRate, parsed.sampleRate * parsed.blockAlign, `invalid byte rate: ${name}`);
  assert.equal(parsed.blockAlign, parsed.channels * parsed.bitsPerSample / 8, `invalid block alignment: ${name}`);
  if (parsed.sampler.length) smplChunkFiles++;
  for (const warning of parsed.warnings) loopWarnings.push({ sample: name, warning });
  totalWavBytes += parsed.byteLength;
  totalPcmBytes += parsed.pcmBytes;
  largestWavBytes = Math.max(largestWavBytes, parsed.byteLength);
}
const report = {
  result: !loopWarnings.length ? 'PASS' : strictSamplerLoops ? 'FAIL' : 'PASS_WITH_WARNINGS',
  source: archivePath, indexedWavEntries: archive.wavCount,
  productionLoaderReads: graph.samples.length, totalWavBytes, totalPcmBytes,
  largestWavBytes, filesWithSmplChunk: smplChunkFiles,
  samplerMetadataWarnings: loopWarnings.length, warningSamples: loopWarnings.slice(0, 100),
};
console.log(JSON.stringify(report, null, 2));
if (strictSamplerLoops && loopWarnings.length) process.exitCode = 1;

import { gunzipSync } from 'node:zlib';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import test from 'node:test';
import assert from 'node:assert/strict';
import { getPartsForPerformance, resolveSampleForNote, sampleWavFilename, validateS760ObjectGraph } from '../web/s760-object-graph.js';

const graph = {
  schema_version: 1,
  counts: { volumes: 1, performances: 1, patches: 1, partials: 2, samples: 2 },
  volumes: [{ name: 'Test Volume', performances: [0] }],
  performances: [{ name: 'Test Performance', parts: [[1, 0]] }],
  patches: [{ name: 'Test Patch', key_zones: [[60, 63, 1]] }],
  partials: [{ name: 'Unused Partial', sample_slots: [null, null, null, null] },
    { name: 'Test Partial', sample_slots: [1, null, null, null] }],
  samples: [{ name: 'Unused Sample' }, { name: 'Test:Sample A' }],
};

test('validates the graph and preserves all five object classes', () => {
  assert.equal(validateS760ObjectGraph(graph), true);
  assert.equal(getPartsForPerformance(graph, 0)[0].patch.name, 'Test Patch');
});
test('resolves Volume → Performance → Part → Patch → key zone → Partial → Sample', () => {
  const resolved = resolveSampleForNote(graph, { volumeIndex: 0, performanceIndex: 0, part: 1 }, 61);
  assert.equal(resolved.patchIndex, 0);
  assert.equal(resolved.partialIndex, 1);
  assert.equal(resolved.sampleIndex, 1);
  assert.equal(resolved.sample.name, 'Test:Sample A');
});
test('returns an empty key-zone result instead of inventing a sample', () => {
  const resolved = resolveSampleForNote(graph, { volumeIndex: 0, performanceIndex: 0, part: 1 }, 64);
  assert.equal(resolved.sample, null);
  assert.equal(resolved.partial, null);
});
test('rejects broken object references and graph count drift', () => {
  const broken = structuredClone(graph);
  broken.performances[0].parts[0][1] = 9;
  assert.throws(() => validateS760ObjectGraph(broken), /invalid Part\/Patch/);
  const countDrift = structuredClone(graph);
  countDrift.counts.samples = 3;
  assert.throws(() => validateS760ObjectGraph(countDrift), /count mismatch/);
});

test('treats null SMT slots as explicit unused slots, not missing graph data', () => {
  const empty = structuredClone(graph);
  empty.patches[0].key_zones = [[70, 71, 0]];
  assert.equal(validateS760ObjectGraph(empty), true);
  const resolved = resolveSampleForNote(empty, { volumeIndex: 0, performanceIndex: 0, part: 1 }, 70);
  assert.equal(resolved.partial.name, 'Unused Partial');
  assert.equal(resolved.sampleIndex, null);
  assert.equal(resolved.sample, null);
});

test('rejects missing SMT slot arrays and non-null invalid sample references', () => {
  const missing = structuredClone(graph);
  delete missing.partials[1].sample_slots;
  assert.throws(() => validateS760ObjectGraph(missing), /exactly four SMT sample slots/);
  const invalid = structuredClone(graph);
  invalid.partials[1].sample_slots[1] = 999;
  assert.throws(() => validateS760ObjectGraph(invalid), /references missing Sample/);
  const short = structuredClone(graph);
  short.partials[1].sample_slots.pop();
  assert.throws(() => validateS760ObjectGraph(short), /exactly four SMT sample slots/);
});

test('derives the exact numbered WAV filename convention used by the extraction manifest', () => {
  assert.equal(sampleWavFilename(graph.samples[1], 1), '002_Test_Sample_A.wav');
});

test('committed CD-ROM runtime graph decompresses and validates against source inventory, including explicit null slots', async () => {
  const path = fileURLToPath(new URL('../web/data/s760-cdrom-graph.json.gz.b64', import.meta.url));
  const encoded = (await readFile(path, 'utf8')).trim();
  const graph = JSON.parse(gunzipSync(Buffer.from(encoded, 'base64')).toString('utf8'));
  assert.equal(validateS760ObjectGraph(graph), true);
  assert.deepEqual(graph.counts, { volumes: 10, performances: 10, patches: 93, partials: 376, samples: 562 });
  assert.equal(graph.partials.reduce((sum, partial) => sum + partial.sample_slots.filter(slot => slot === null).length, 0), 890);
  assert.ok(graph.partials.every(partial => partial.sample_slots.length === 4 && partial.sample_slots.some(slot => slot !== null)));
  assert.equal(graph.source_sha256, '1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618');
  assert.ok(graph.patches.some(patch => patch.key_zones.some(([start, end]) => start < 60 || end > 86)));
  assert.equal(sampleWavFilename(graph.samples[0], 0), '001_K4_K4-BassDrum1.wav');
  assert.equal(resolveSampleForNote(graph, { volumeIndex: 0, performanceIndex: 0, part: 1 }, 60).sample.name, 'K4 :K4-HiBongo');
});

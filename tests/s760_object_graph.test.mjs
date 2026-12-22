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
test('derives the exact numbered WAV filename convention used by the extraction manifest', () => {
  assert.equal(sampleWavFilename(graph.samples[1], 1), '002_Test_Sample_A.wav');
});

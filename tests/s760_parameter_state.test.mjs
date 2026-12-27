import test from 'node:test';
import assert from 'node:assert/strict';
import {
  createS760ParameterState,
  PART_PARAMETER_SPECS,
  PARTIAL_PARAMETER_SPECS,
} from '../web/s760-parameter-state.js';

test('Part parameter defaults and bounds match the firmware scaffold', () => {
  const state = createS760ParameterState();
  assert.deepEqual(state.getPart(0), { level: 100, pan: 0, midiChannel: 0, patchId: 0 });
  assert.deepEqual(PART_PARAMETER_SPECS, {
    level: { min: 0, max: 127, initial: 100 },
    pan: { min: -64, max: 63, initial: 0 },
    midiChannel: { min: 0, max: 15, initial: 0 },
    patchId: { min: 0, max: 127, initial: 0 },
  });
});

test('Partial parameter defaults and bounds match the firmware scaffold', () => {
  const state = createS760ParameterState();
  assert.deepEqual(state.getPartial(0), {
    tvfCutoff: 100, tvfResonance: 0, tvaLevel: 100, lfoRate: 20,
  });
  assert.deepEqual(PARTIAL_PARAMETER_SPECS, {
    tvfCutoff: { min: 0, max: 127, initial: 100 },
    tvfResonance: { min: 0, max: 127, initial: 0 },
    tvaLevel: { min: 0, max: 127, initial: 100 },
    lfoRate: { min: 0, max: 127, initial: 20 },
  });
});

test('all Part parameters clamp at both boundaries', () => {
  const state = createS760ParameterState();
  const cases = [
    ['level', 0, 127], ['pan', -64, 63],
    ['midiChannel', 0, 15], ['patchId', 0, 127],
  ];
  for (const [parameter, min, max] of cases) {
    assert.equal(state.adjustPart(2, parameter, -1000).value, min);
    assert.equal(state.adjustPart(2, parameter, 1000).value, max);
    assert.equal(state.adjustPart(2, parameter, 1).changed, false);
  }
});

test('all Partial parameters clamp at both boundaries', () => {
  const state = createS760ParameterState();
  for (const parameter of Object.keys(PARTIAL_PARAMETER_SPECS)) {
    assert.equal(state.adjustPartial(3, parameter, -1000).value, 0);
    assert.equal(state.adjustPartial(3, parameter, 1000).value, 127);
    assert.equal(state.adjustPartial(3, parameter, 1).changed, false);
  }
});

test('Part and Partial values are isolated by object index and object kind', () => {
  const state = createS760ParameterState();
  state.adjustPart(1, 'level', -10);
  state.adjustPart(2, 'level', 5);
  state.adjustPartial(1, 'tvaLevel', -20);
  assert.equal(state.getPart(1).level, 90);
  assert.equal(state.getPart(2).level, 105);
  assert.equal(state.getPart(0).level, 100);
  assert.equal(state.getPartial(1).tvaLevel, 80);
  assert.equal(state.getPartial(0).tvaLevel, 100);
});

test('invalid indices, parameter names and deltas fail closed', () => {
  const state = createS760ParameterState();
  for (const index of [-1, 1.5, NaN]) {
    assert.throws(() => state.getPart(index), RangeError);
    assert.throws(() => state.getPartial(index), RangeError);
  }
  assert.throws(() => state.adjustPart(0, 'notAParameter', 1), RangeError);
  assert.throws(() => state.adjustPartial(0, 'notAParameter', 1), RangeError);
  assert.throws(() => state.adjustPart(0, 'level', 0.5), TypeError);
});

test('reads return snapshots and do not expose mutable internal state', () => {
  const state = createS760ParameterState();
  const snapshot = state.getPart(0);
  snapshot.level = 0;
  assert.equal(state.getPart(0).level, 100);
});

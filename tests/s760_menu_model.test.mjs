import test from 'node:test';
import assert from 'node:assert/strict';
import {
  CAPABILITY, S760_MENU, getCapability, getControlAssignment, getMenuPage
} from '../web/s760-menu-model.js';

test('defines all six S-760 menu pages with complete FM-1 non-piano control inventory', () => {
  assert.deepEqual(S760_MENU.map(page => page.id), [
    'performance', 'patch', 'partial', 'sample', 'disk', 'system'
  ]);
  for (const page of S760_MENU) {
    assert.equal(page.knobs.length, 8, page.id);
    assert.equal(page.functions.length, 12, page.id);
    assert.equal(page.items.length > 0, true, page.id);
  }
});

test('27 musical keys are not represented as menu controls', () => {
  const serialized = JSON.stringify(S760_MENU);
  assert.equal(serialized.includes('KEYBED'), false);
  assert.equal(serialized.includes('NOTE ON'), false);
  assert.equal(serialized.includes('NOTE OFF'), false);
});

test('capability labels distinguish current live engine functions from planned DSP', () => {
  assert.equal(getCapability('master_gain'), CAPABILITY.LIVE);
  assert.equal(getCapability('original_key'), CAPABILITY.LIVE);
  assert.equal(getCapability('loop_point'), CAPABILITY.PLANNED);
  assert.equal(getCapability('tvf_cutoff'), CAPABILITY.PLANNED);
  assert.equal(getCapability('source_disk_write_back'), CAPABILITY.UNSUPPORTED);
});

test('control lookup returns logical targets without inventing physical MIDI identities', () => {
  assert.equal(getControlAssignment('performance', 'MASTER'), 'master_gain');
  assert.equal(getControlAssignment('partial', 'KNOB 2'), 'tvf_cutoff');
  assert.equal(getControlAssignment('system', 'KNOB 1'), 'midi_input_channel');
  assert.equal(getControlAssignment('system', 'UNKNOWN'), null);
  assert.equal(getMenuPage('not-a-page'), null);
});

test('every page uses only known capability states', () => {
  const allowed = new Set(Object.values(CAPABILITY));
  for (const page of S760_MENU) {
    for (const descriptor of page.items) assert.equal(allowed.has(descriptor.capability), true);
  }
});

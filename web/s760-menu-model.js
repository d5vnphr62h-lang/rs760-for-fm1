/**
 * S-760 menu and control descriptors for the FM-1 webplayer.
 *
 * Logical assignments are project-specific. Physical MIDI identities are
 * intentionally kept out of this module until hardware traces verify them.
 * Capability states describe the current Alpha browser engine, not the
 * capabilities of the original Roland hardware.
 */
export const CAPABILITY = Object.freeze({
  LIVE: 'LIVE',
  METADATA: 'METADATA',
  PLANNED: 'PLANNED',
  UNSUPPORTED: 'UNSUPPORTED'
});

const item = (id, label, capability, detail) =>
  Object.freeze({ id, label, capability, detail });

const page = (id, label, knobs, functions, items) => Object.freeze({
  id, label,
  knobs: Object.freeze(knobs.map(x => Object.freeze(x))),
  functions: Object.freeze(functions.map(x => Object.freeze(x))),
  items: Object.freeze(items)
});

export const S760_MENU = Object.freeze([
  page('performance', 'PERFORMANCE', [
    ['MASTER', 'master_gain'], ['SELECT', 'part_focus'], ['BANK', 'performance_select'],
    ['PART', 'part_select'], ['KNOB 1', 'part_level'], ['KNOB 2', 'part_pan'],
    ['KNOB 3', 'part_tune'], ['KNOB 4', 'part_midi_channel']
  ], [
    'Previous Performance', 'Next Performance', 'Previous Part', 'Next Part',
    'Select Patch', 'Part MIDI', 'Output Assignment', 'Part Tune',
    'Performance EQ', 'Voice Monitor', 'Save Working Performance', 'Back'
  ], [
    item('master_gain', 'Webplayer master gain', CAPABILITY.LIVE, '0–100%; browser output gain only.'),
    item('part_focus', 'Part focus', CAPABILITY.METADATA, 'Selects a part in the loaded object graph.'),
    item('performance_select', 'Performance selection', CAPABILITY.METADATA, 'Selects an indexed Performance.'),
    item('part_select', 'Part selection', CAPABILITY.METADATA, 'Selects an indexed Performance part.'),
    item('part_level', 'Part level', CAPABILITY.PLANNED, 'Requires per-part gain staging.'),
    item('part_pan', 'Part pan', CAPABILITY.PLANNED, 'Requires per-part stereo routing.'),
    item('part_tune', 'Part tuning', CAPABILITY.PLANNED, 'Requires per-part pitch offsets.'),
    item('part_midi_channel', 'Part MIDI channel', CAPABILITY.PLANNED, 'Channel assignment is not yet applied to part routing.')
  ]),
  page('patch', 'PATCH', [
    ['MASTER', 'master_gain'], ['SELECT', 'key_zone_focus'], ['BANK', 'patch_select'],
    ['PART', 'partial_assignment'], ['KNOB 1', 'patch_level'], ['KNOB 2', 'patch_pan'],
    ['KNOB 3', 'cutoff_offset'], ['KNOB 4', 'resonance_offset']
  ], [
    'Previous Patch', 'Next Patch', 'Previous Key Zone', 'Next Key Zone',
    'Edit Key Range', 'Partial Assignment', 'Patch Pitch', 'Attack Offset',
    'Release Offset', 'Velocity Offset', 'Controller Routing', 'Back'
  ], [
    item('patch_select', 'Patch selection', CAPABILITY.METADATA, 'Patch names and key-zone metadata are indexed.'),
    item('partial_assignment', 'Partial assignment', CAPABILITY.METADATA, 'Assignment is read from the object graph.'),
    item('patch_level', 'Patch level', CAPABILITY.PLANNED, 'Requires Patch-level gain stage.'),
    item('patch_pan', 'Patch pan', CAPABILITY.PLANNED, 'Requires Patch-level stereo routing.'),
    item('cutoff_offset', 'TVF cutoff offset', CAPABILITY.PLANNED, 'No TVF in the current Alpha sample engine.'),
    item('resonance_offset', 'TVF resonance offset', CAPABILITY.PLANNED, 'No TVF in the current Alpha sample engine.')
  ]),
  page('partial', 'PARTIAL', [
    ['MASTER', 'master_gain'], ['SELECT', 'partial_group'], ['BANK', 'partial_select'],
    ['PART', 'smt_slot'], ['KNOB 1', 'pitch_tune'], ['KNOB 2', 'tvf_cutoff'],
    ['KNOB 3', 'tvf_resonance'], ['KNOB 4', 'tva_level']
  ], [
    'Pitch', 'TVF', 'TVF Envelope', 'TVA Envelope', 'LFO',
    'Pitch Mod Depth', 'TVF Mod Depth', 'TVA Mod Depth',
    'Velocity Response', 'Sample Mix Table', 'Output / Pan', 'Back'
  ], [
    item('partial_select', 'Partial selection', CAPABILITY.METADATA, 'Partial identity and sample references are indexed.'),
    item('smt_slot', 'Sample Mix Table slot', CAPABILITY.METADATA, 'Sample references are visible; full SMT playback semantics are pending.'),
    item('pitch_tune', 'Partial pitch', CAPABILITY.PLANNED, 'Requires Partial-level pitch and key-follow processing.'),
    item('tvf_cutoff', 'TVF cutoff', CAPABILITY.PLANNED, 'Requires a verified TVF implementation.'),
    item('tvf_resonance', 'TVF resonance', CAPABILITY.PLANNED, 'Requires a verified TVF implementation.'),
    item('tva_level', 'TVA level', CAPABILITY.PLANNED, 'Requires Partial-level amplitude processing.')
  ]),
  page('sample', 'SAMPLE', [
    ['MASTER', 'master_gain'], ['SELECT', 'sample_parameter_group'], ['BANK', 'sample_select'],
    ['PART', 'smt_slot'], ['KNOB 1', 'original_key'], ['KNOB 2', 'sample_start'],
    ['KNOB 3', 'sample_end'], ['KNOB 4', 'loop_point']
  ], [
    'Sample Browser', 'Original Key', 'Start / End', 'Loop Settings',
    'Playback Mode', 'Waveform', 'Audition', 'Sample Info',
    'Undo', 'Offline Tools', 'Replace / Relink', 'Back'
  ], [
    item('original_key', 'Original key', CAPABILITY.LIVE, 'Current single-buffer audition root key.'),
    item('sample_select', 'Sample selection', CAPABILITY.METADATA, 'Sample names and metadata are indexed.'),
    item('sample_start', 'Sample start', CAPABILITY.PLANNED, 'No start-point trimming in the current engine.'),
    item('sample_end', 'Sample end', CAPABILITY.PLANNED, 'No end-point trimming in the current engine.'),
    item('loop_point', 'Loop point', CAPABILITY.PLANNED, 'Current loop is whole-buffer only.'),
    item('loop_enabled', 'Whole-buffer loop enable', CAPABILITY.LIVE, 'Toggles AudioBufferSourceNode looping.'),
    item('sample_info', 'Sample rate / frames / duration', CAPABILITY.LIVE, 'Available after a WAV is decoded.')
  ]),
  page('disk', 'DISK / VOLUME', [
    ['MASTER', 'master_gain'], ['SELECT', 'object_list_focus'], ['BANK', 'volume_select'],
    ['PART', 'performance_select'], ['KNOB 1', 'object_list_scroll'], ['KNOB 2', 'sort_mode'],
    ['KNOB 3', 'preview_gain'], ['KNOB 4', 'validation_detail']
  ], [
    'Volume List', 'Performance List', 'Patch List', 'Partial List',
    'Sample List', 'Import Soundbank ZIP', 'Validate Object Graph',
    'Relink Samples', 'Refresh Index', 'Source Integrity', 'Unload Bank', 'Back'
  ], [
    item('volume_select', 'Volume selection', CAPABILITY.METADATA, 'Selects an indexed Volume.'),
    item('performance_select', 'Performance selection', CAPABILITY.METADATA, 'Selects an indexed Performance.'),
    item('soundbank_import', 'ZIP / WAV import', CAPABILITY.LIVE, 'User-selected archives are parsed in the browser.'),
    item('object_graph_validation', 'Object graph validation', CAPABILITY.LIVE, 'Loads and validates the bundled metadata graph.'),
    item('source_integrity', 'Original disk write-back', CAPABILITY.UNSUPPORTED, 'Source disk images are read-only; no write-back is exposed.')
  ]),
  page('system', 'SYSTEM', [
    ['MASTER', 'master_gain'], ['SELECT', 'setting_focus'], ['BANK', 'system_section'],
    ['PART', 'midi_endpoint'], ['KNOB 1', 'midi_input_channel'], ['KNOB 2', 'midi_output_channel'],
    ['KNOB 3', 'voice_limit'], ['KNOB 4', 'diagnostic_scroll']
  ], [
    'MIDI Input', 'MIDI Output', 'Input Channel', 'Output Channel',
    'FM-1 Profile', 'MIDI Learn', 'Audio Engine', 'Voice / CPU Budget',
    'Diagnostics', 'Controller Calibration', 'Reset User Mapping', 'Back'
  ], [
    item('midi_input_channel', 'MIDI input channel filter', CAPABILITY.LIVE, 'Omni or channel 1–16 in the MIDI learner.'),
    item('midi_output_channel', 'MIDI output channel', CAPABILITY.PLANNED, 'Output channel selection is not yet surfaced in the UI.'),
    item('fm1_profile', 'FM-1 firmware profile', CAPABILITY.PLANNED, 'Physical control identity requires captured hardware traces.'),
    item('midi_cc_inventory', 'Raw MIDI CC inventory', CAPABILITY.LIVE, 'Records channel, CC, observed range and event count.'),
    item('voice_limit', 'Browser voice limit', CAPABILITY.PLANNED, 'Current engine is fixed at four voices in this Alpha.'),
    item('diagnostics', 'MIDI and audio diagnostics', CAPABILITY.LIVE, 'Current MIDI event log and browser audio status.')
  ])
]);

export function getMenuPage(id) {
  return S760_MENU.find(entry => entry.id === id) || null;
}

export function getCapability(id) {
  for (const entry of S760_MENU) {
    const found = entry.items.find(candidate => candidate.id === id);
    if (found) return found.capability;
  }
  return CAPABILITY.UNSUPPORTED;
}

export function getControlAssignment(pageId, controlLabel) {
  const entry = getMenuPage(pageId);
  return entry?.knobs.find(([label]) => label === controlLabel)?.[1] || null;
}

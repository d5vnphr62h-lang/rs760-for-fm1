// Single source of truth for the S-760 webplayer's physical FM-1 surface.
// MIDI numbers intentionally remain null until verified against authoritative FM-1 firmware.
export const FM1_CONTROL_REGISTRY = Object.freeze({
  protocol: Object.freeze({
    musicalChannel: 16,
    functionChannel: 15,
    encoderRelativeCCRange: [16, 22],
    master14BitCC: [7, 39],
    exactButtonNotes: null,
    exactEncoderCCAssignments: null,
    mappingStatus: 'SOURCE_VERIFICATION_REQUIRED',
  }),
  encoders: Object.freeze([
    { id: 'master', label: 'MASTER', action: 'master_gain', status: 'implemented', parameter: 'master.gain', unit: 'percent', min: 0, max: 100, step: 2 },
    { id: 'select', label: 'SELECT', action: 'select_performance', status: 'implemented', parameter: 's760.performance_index', step: 1 },
    { id: 'bank', label: 'PRESETS', action: 'select_volume', status: 'implemented', parameter: 's760.volume_index', step: 1 },
    { id: 'part', label: 'ALGORITHM', action: 'select_part', status: 'implemented', parameter: 's760.part_number', step: 1 },
    { id: 'root', label: 'KNOB1', action: 'sample_root_key', status: 'implemented_temporary_mapping', parameter: 'sample.root_key', unit: 'MIDI note', min: 0, max: 127, step: 1 },
    { id: 'tune', label: 'KNOB2', action: 'sample_fine_tune', status: 'implemented_temporary_mapping', parameter: 'sample.fine_tune_cents', unit: 'cent', min: -100, max: 100, step: 2 },
    { id: 'loop', label: 'KNOB3', action: 'sample_loop_toggle', status: 'implemented_temporary_mapping', parameter: 'sample.loop_enabled', step: 1 },
    { id: 'page', label: 'KNOB4', action: 'screen_page_select', status: 'implemented_temporary_mapping', parameter: 'ui.active_page', step: 1 },
  ]),
  functionKeys: Object.freeze([
    { id: 'fxButton', label: 'FX', action: 'open_effects_editor', status: 'unimplemented' },
    { id: 'selButton', label: 'SEL', action: 'open_selection_context', status: 'implemented' },
    { id: 'envButton', label: 'ENV', action: 'open_envelope_editor', status: 'unimplemented' },
    { id: 'lfoButton', label: 'LFO', action: 'open_lfo_editor', status: 'unimplemented' },
    { id: 'editButton', label: 'EDIT', action: 'open_patch_editor', status: 'implemented' },
    { id: 'gloButton', label: 'GLO', action: 'open_system_page', status: 'implemented' },
    { id: 'homeButton', label: 'HOME', action: 'open_performance_page', status: 'implemented' },
    { id: 'saveButton', label: 'SAVE', action: 'save_current_state', status: 'unimplemented' },
    { id: 'arpButton', label: 'ARP', action: 'toggle_arpeggiator', status: 'unimplemented' },
    { id: 'seqButton', label: 'SEQ', action: 'open_sequencer', status: 'unimplemented' },
    { id: 'audioButton', label: 'PLAY/STOP', action: 'audio_enable_or_stop_all', status: 'implemented' },
    { id: 'recButton', label: 'REC', action: 'record_audio_or_sequence', status: 'unimplemented' },
  ]),
  octaveButtons: Object.freeze([
    { id: 'octDown', label: 'OCT −', action: 'keyboard_octave_down', status: 'implemented', semitones: -12 },
    { id: 'octUp', label: 'OCT +', action: 'keyboard_octave_up', status: 'implemented', semitones: 12 },
  ]),
  musicalKeyboard: Object.freeze({
    id: 'keyboard', firstNote: 60, noteCount: 27, lastNote: 86,
    whiteKeys: 16, blackKeys: 11, status: 'implemented',
  }),
});

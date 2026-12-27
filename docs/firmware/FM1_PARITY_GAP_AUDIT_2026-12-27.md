# FM-1 parity gap audit — 2026-12-27

Status: Source inspection only. No hardware validation. No firmware code changed by this audit.
Scope: Roland S-760 × FM-1 repository only.

## Confirmed source-level observations

1. The browser musical keyboard is defined as MIDI 60–86 (web/s760-web-engine.js: first note 60, count 27).
2. The current firmware app scaffold defines S760_KEY_FIRST as 53 and therefore emits MIDI 53–79 for its 27 keys at octave zero (firmware/fm1/s760_fm1_app.c).
3. The firmware app's s760_send_key() chooses the outgoing MIDI channel from the currently selected S-760 Part. This is separate from the documented FM-1 physical keyboard input/control channel convention (channel 16). The distinction between local physical input channel and S-760 Part output channel must be explicit in the final routing design.
4. Firmware encoder behavior is context-dependent in s760_adjust(): in PERFORMANCE, four knobs change part level, pan, MIDI channel and patch ID; in PARTIAL, they change TVF cutoff, TVF resonance, TVA level and LFO rate. In other modes the function currently performs no parameter action.
5. The webplayer encoder behavior is currently fixed: MASTER gain, performance selection, volume selection, part selection, root key, fine tune, loop toggle and page stepping. The four right-side knobs are not yet context-sensitive in the browser.
6. Firmware function-key handling currently wires HOME, EDIT, SEL, ENV, LFO, GLO, SAVE and octave controls. FX, ARP, SEQ, PLAY/STOP and REC are not all wired as complete functions in this scaffold.
7. Firmware audio callback is explicitly silent; the firmware source describes this as a first UI/MIDI-control slice, not a complete sampler implementation.
8. Firmware display palette currently uses green tones, whereas the agreed Roland webplayer chassis/display palette is charcoal/grey. This is a visual parity issue to resolve before firmware UI acceptance.

## Required resolution before firmware parity sign-off

- Resolve the MIDI 60–86 browser vs MIDI 53–79 firmware keyboard-range discrepancy against the actual FM-1 physical firmware and owner-approved key map.
- Specify two distinct channel concepts if needed: physical key event/input channel and S-760 Part MIDI output channel. Preserve the user's channel 16 / function channel 15 convention only where verified against the FM-1 source.
- Make browser KNOB1–KNOB4 behavior context-aware and align its parameter IDs, ranges and scaling with the firmware control registry.
- Complete and test all twelve physical function-key actions; mark unavailable functions honestly until the engine supports them.
- Implement or explicitly defer the audio backend; do not treat the current silent firmware callback as sampler parity.
- Align firmware display colors to the approved charcoal/grey Roland palette.
- Verify all button note numbers, encoder CC assignments, key mapping and control semantics from the exact selected FM-1 base firmware revision. The current repository app source alone does not establish those physical MIDI numbers.

## Acceptance rule

These discrepancies are blockers for firmware parity, not necessarily blockers for continuing browser-only work. No flash is permitted until each is resolved, tested on host, and validated on the physical FM-1 with owner approval.
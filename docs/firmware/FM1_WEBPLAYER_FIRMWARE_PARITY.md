# FM-1 Webplayer → Firmware Parity Contract

Status: Draft / implementation contract for review. Not hardware-validated.
Project: Roland S-760 × FM-1 only.

## Owner requirement

When the S-760 webplayer is ported to FM-1 firmware, every webplayer capability that fits the real FM-1 hardware, firmware, memory, audio, MIDI and display limits must remain usable from the physical control surface. A capability is not considered ported merely because it exists in the browser UI: it must have a physical input path, a parameter/action mapping, visible feedback where appropriate, and host-side tests. Capabilities that cannot fit the hardware envelope must be listed explicitly as non-portable with a technical reason.

The physical FM-1 is the reference. The webplayer is the development and validation environment; it must not redefine the hardware layout.

## Physical control inventory

| Physical control | Hardware role | Required firmware contract | Current webplayer status |
|---|---|---|---|
| MASTER encoder | Master level | Adjust master output gain; clamp and update display | Mapped to master level |
| SELECT encoder | Selection | Context-sensitive selection of performance/patch/part/item | Currently changes performance selector |
| PRESETS encoder | Preset/bank navigation | Browse available preset/performance bank | Currently changes volume selector |
| ALGORITHM encoder | Context-sensitive algorithm/part selection | Select algorithm/partial/part only where the current screen supports it | Currently changes part selector |
| OCT− / OCT+ | Keyboard range | Shift 27-key musical range by one octave, bounded | Implemented |
| KNOB1 | Context parameter 1 | Context-sensitive parameter; target default is TVF cutoff where that editor exists | Currently ROOT key |
| KNOB2 | Context parameter 2 | Context-sensitive parameter; target default is TVF resonance where that editor exists | Currently fine tune |
| KNOB3 | Context parameter 3 | Context-sensitive parameter; target default is TVA attack where that editor exists | Currently loop toggle |
| KNOB4 | Context parameter 4 | Context-sensitive parameter; target default is TVA release where that editor exists | Currently page stepping |
| FX | Effects context | Enter effect controls only when effect implementation exists | UI key present; effect function not implemented |
| SEL | Selection context | Enter/confirm selection workflow | Currently opens performance page |
| ENV | Envelope context | Open envelope editing and expose envelope parameters | UI key present; envelope editor not implemented in this alpha |
| LFO | Modulation context | Open LFO editing/routing when implemented | UI key present; LFO editor not implemented in this alpha |
| EDIT | Edit context | Enter the current patch/partial/sample editor | UI key present; currently mapped to sample page |
| GLO | Global context | Open global/system settings | Currently opens disk page; mapping needs correction |
| HOME | Home/performance | Return to performance overview | Implemented |
| SAVE | Save | Persist supported state/preset with explicit success/failure feedback | Not implemented |
| ARP | Arpeggiator | Toggle/configure arpeggiator only if supported by firmware/audio engine | Not implemented |
| SEQ | Sequencer | Control sequencer only if supported by firmware/audio engine | Not implemented |
| PLAY/STOP | Transport | Start/stop the supported playback/transport action; deterministic stop-all behavior | Currently enables audio and stops active voices on repeat |
| REC | Record | Record only if a supported capture path exists; report unavailable otherwise | Not implemented |
| 27 musical keys | MIDI notes 60–86, 16 white + 11 black | Note-on/off with voice ownership and no stuck notes | Implemented in webplayer |

## MIDI / input transport

Known physical control protocol facts to preserve:
- Musical keys use MIDI channel 16.
- Function buttons use MIDI channel 15 and must be normalized as distinct function events, not treated as ordinary musical notes or arbitrary navigation shortcuts.
- Encoder controls use relative CC 16–22.
- MASTER uses 14-bit CC 7/39.
- Exact per-button MIDI note numbers and the precise encoder-to-CC assignment must be read from the current authoritative FM-1 firmware/protocol source before implementation. Do not infer them from labels or invent them.

Input pipeline required in firmware:
physical USB/BLE MIDI or local controls → event normalization → central router → ownership/echo prevention/priority handling → parameter or transport action → DSP/engine → display feedback and MIDI host feedback where applicable.

## Portability rules

1. Preserve the Roland hierarchy: Volume → Performance → Patch → Partial → Sample.
2. Keep the 27-key musical keyboard distinct from the 12 function keys.
3. Every physical control must have a documented action for every relevant UI context; otherwise show a clear unavailable/disabled state.
4. Context-sensitive knobs must show the current parameter name/value on the display. They must not silently change meaning.
5. The webplayer and firmware must share a machine-readable control/action registry where feasible, with the same parameter IDs, bounds, units, scaling, and default mappings.
6. All actions require deterministic bounds, input validation, and tests for min/max, invalid events, repeated events, note ownership and release.
7. Save/record/ARP/SEQ/FX/envelope/LFO features are not to be claimed as implemented until their engine behavior, physical control path, feedback, and tests exist.
8. Hardware-incompatible features must be documented as non-portable; do not silently omit them.

## Acceptance gates before firmware flash

- Complete control inventory with no unassigned physical buttons or encoders.
- Exact FM-1 MIDI event map sourced from firmware/protocol, including button note numbers and encoder CC mapping.
- Webplayer control registry and firmware registry parity tests.
- Every implemented browser feature classified: portable, portable with reduced limits, or non-portable with reason.
- Unit/host tests for all physical input mappings and actions.
- Hardware validation plan for each button, encoder, octave control and musical key.
- Explicit owner approval before firmware flashing.

## Current limitations

This document is a requirements baseline, not evidence that every listed function already exists. The current alpha has working sample/keyboard playback, object-graph selection, root/tune/master/loop controls, and six screen pages. FX, envelope/LFO editing, save, arpeggiator, sequencer and recording are not yet implemented as complete end-to-end features. Some current encoder assignments are temporary and must be replaced by context-aware assignments before claiming hardware parity.

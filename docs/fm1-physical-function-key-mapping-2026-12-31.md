# FM-1 physical function-key mapping for the S-760 WebPlayer

**Date:** 2026-12-31  
**Implementation branch:** `work/s760-physical-function-keys-2026-12-31`  
**Code/test head:** `e492e5f1d590e54459ab08fd57fdad3f8eee6d63`  
**Documentation head at this update:** recorded in Git history  
**Status:** Host-CI proven; physical-device/browser visual acceptance remains open.

## Scope

This change adds the twelve labelled FM-1 function buttons to the Roland S-760 browser panel. It is a WebPlayer UI change only. It does not change FM-1 firmware, physical MIDI mappings, USB/BLE transport, persistent storage, the S-760 PCM engine, or the diagnostic installer.

The six existing S-760 display pages remain:
- Performance
- Patch
- Partial
- Sample
- Disk / Volume
- System

The physical SELECT encoder cycles all six S-760 browser pages. The four right-hand KNOB encoders remain context controls. The hidden page router is retained as the encoder's page-selection target; it is not a second visible button row.

## Function-button behavior

| Physical label | Implemented behavior | Limitation / evidence boundary |
|---|---|---|
| FX | Shows an explicit unavailable status | No effects page or effects DSP exists in this S-760 WebPlayer slice |
| SEL | Opens Disk / Volume and focuses the Volume selector | Selection is limited to the existing Volume / Performance / Part selectors |
| ENV | Opens Partial view and reports the limitation | No envelope editor is implemented |
| LFO | Opens Partial view and reports the limitation | No LFO editor is implemented |
| EDIT | Opens Patch view | This is navigation only; direct patch parameter editing is not implemented |
| GLO | Opens System view | Existing browser-audio/system status only |
| HOME | Opens Performance view | Uses the existing Volume → Performance → Part → Patch graph |
| SAVE | Reports that saving is unavailable | No persistent save path is implemented; no user data is written |
| ARP | Reports that the arpeggiator is unavailable | Not implemented |
| SEQ | Reports that the sequencer is unavailable | Not implemented |
| PLAY/STOP | Stops all currently sounding voices and clears active key visuals | STOP is implemented; sequencer PLAY is not |
| REC | Reports that recording is unavailable | Not implemented |

The existing Audio enable control remains on the System page. LOAD WAV remains on the Sample page. The 27 musical keys remain separate from function buttons and continue to represent MIDI notes 60–86 in the default key position.

## Cross-project review

Before implementing this row, the current Moog project and Interspecs material were checked:

- Moog issue #168 requires project-specific control semantics to be grounded in the relevant firmware/profile and prohibits assuming that similar panel shapes establish protocol equivalence. The Moog RemoteFM1 audit distinguishes stock FM-1 MIDI, RemoteFM1 custom-firmware panel protocol, and the M55-native panel subset.
- Interspecs' Moog interoperability audit separates physical controls, transport, panel protocol, application adapter, engine/control model, audio and host integration. It assigns the M55 event-to-module mapping and M55 WebPlayer UI to the Moog repository, while general evidence and interoperability boundaries belong in Interspecs.
- Accordingly, this Roland mapping is kept in the Roland repository. It does not import Moog's channel/CC mapping or claim RemoteFM1 compatibility. The button labels are physical UI affordances; the behavior above is implemented locally in the S-760 WebPlayer.

References:
- Moog issue #168: https://github.com/d5vnphr62h-lang/moog55/issues/168
- Moog controller audit: https://github.com/d5vnphr62h-lang/moog55/blob/docs/moog-remotefm1-interop-audit-2026-12-31/docs/REMOTEFM1_M55_CONTROLLER_INTEROP_AUDIT_2026-12-31.md
- Interspecs audit: https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/audit/moog-remote-controller-auv3-2026-12-31/docs/moog-fm1-remote-controller-auv3-interoperability-audit-2026-12-31.md

## Layout refinement (31 Dec 2026)

The first visual-geometry review found that the original 34-design-pixel buttons would render at about 31.6 CSS pixels high on an 844×390 viewport. The grid was enlarged to 48 design pixels per button, with 6-pixel row gaps, and the hardware status indicator moved to the lower-left strip. The grid ends at y=282, immediately above the keyboard at y=284, without geometric overlap. Active page buttons now expose `aria-pressed` state.

A persistent 16-design-pixel live status line was added directly below the screen header so actions such as SAVE, FX and SEQ report their state on the display rather than only in the small footer. This improves visibility of unavailable/implemented actions without implying that the corresponding S-760 editing, effects, sequencing, or recording functions exist.

These are geometry calculations and source-level accessibility checks, not physical-device screenshots or touch tests. At an 844×390 viewport, the reported button height is approximately 44.6 CSS pixels. That is a calculated/render-geometry result, not a measured physical-device screenshot.

## Validation

The branch head `0a6991f915bf1c8cb60601905d64611e0bdb6383` was validated by GitHub Actions run **#332** (run ID `52986288574`), conclusion **success**. The workflow job completed all listed steps successfully: browser-module syntax checks, runtime graph integrity, browser-engine/object-graph tests, MR25A CD-ROM graph decoder tests, and portable PCM/key-state/sample-packer host tests. The code/test commit recorded in the earlier handover was `e492e5f1d590e54459ab08fd57fdad3f8eee6d63`; run #332 is associated with the later branch head `0a6991f915bf1c8cb60601905d64611e0bdb6383`.

The handover reports 33/33 web engine/UI tests and 7/7 CD-ROM graph tests, with PCM/key-state checks and runtime/syntax checks passing. These are host-side results only. They do not prove physical FM-1 button events, physical USB/BLE MIDI, touch/browser visual layout, or device acceptance.

## iPhone audio and physical-surface correction (1 Jan 2027)

The iPhone test exposed two user-facing defects and one geometry mismatch:

- A single imported WAV could decode successfully but remain inaudible when the metadata graph was loaded, because the keyboard handler selected the graph path before the standalone audition buffer. The handler now gives an explicitly imported single WAV priority and reports whether a voice was started. This is a source-level correction; actual iPhone speaker/headphone playback still requires device acceptance.
- The HOME display now exposes **ENABLE AUDIO** and **LOAD WAV** directly. Both controls are invoked by an explicit user tap, which is required for reliable Web Audio activation in iOS Safari. The existing SAMPLE-page LOAD WAV and DISK-page IMPORT WAV BANK remain available.
- The panel geometry now uses a 700×418 design stage, closely matching the FM-1's published 161.5×96.5 mm chassis ratio. The left-side controls are laid out as MASTER / SELECT over PRESETS / ALGORITHM; four assignable knobs sit at upper right; the twelve function buttons are arranged six across by two rows; and the 27 musical pads are shown as 11 upper black-note pads and 16 lower white-note pads.

The change is limited to the browser WebPlayer. It does not change FM-1 firmware, physical MIDI routing, or the Roland PCM engine. Host CI run **#357** (run ID `53194019635`) passed all listed steps, including browser syntax, runtime graph integrity, browser-engine/object-graph tests, CD-ROM graph tests, and PCM/key-state/sample-packer host tests. It does not replace iPhone Safari acceptance.

## Remaining acceptance

1. Inspect the panel visually on Android Chrome and iOS Safari at the FM-1-sized viewport and verify all twelve controls remain legible and tappable in landscape and rotated portrait.
2. Tap each function button and confirm the visible status/page behavior matches this table.
3. Verify the SELECT encoder still cycles all six pages and the Audio / LOAD WAV controls still work.
4. Record physical FM-1 button/MIDI behavior separately before adding any hardware-control adapter. Do not infer it from this browser-only mapping.

No PR was merged and no firmware was flashed. The combined Alpha + FM-1 Preview Pages deployment is managed separately; this branch's latest UI changes still require a fresh Pages publication and iPhone re-test.


## Literal FM-1 surface geometry correction (1 Jan 2027)

The user clarified that a merely FM-1-inspired chassis is insufficient: the control positions, legends and keybed arrangement must follow the actual physical surface. This revision uses the official M-VAVE FM-1 manual and a photograph of the real panel (the FMini-1 manual's annotated hardware photo) as geometry/legend references only. It does **not** copy the FMini-1 synthesizer's screen design or its Minimoog pages.

Reference sources:
- M-VAVE FM-1 User Manual: https://m.media-amazon.com/images/I/A1f3AttkBFL.pdf
- Real-panel photograph with physical labels: https://ruppert.github.io/fmini-1/manual/img/fm1-device.webp
- Annotated panel explanation: https://ruppert.github.io/fmini-1/manual/fm1/

### Physical surface order

- Left 2×2 rotary block: MASTER (top-left), SELECT (top-right), PRESETS (bottom-left), ALGORITHM (bottom-right).
- OCT− / OCT+ are a shared two-button block directly below the four left encoders.
- The 240×240 display sits centrally between the left controls and right control bank.
- Four right-hand encoders are horizontal, labelled KNOB1, KNOB2, KNOB3, KNOB4.
- The right-hand function matrix is exactly 2×6:
  - Top: FX, SEL, ENV, LFO, EDIT, GLO.
  - Bottom: HOME, SAVE, ARP, SEQ, PLAY/STOP, REC.
- The lower keybed has 27 vertical silicone pads: 11 upper pads and 16 lower piano pads. The upper pads carry the secondary legends OP1, OP2, OP3, OP4, OP5, OP6, PIT, GLO, MONO, POLY and one unlabelled pad. The lower 16 pads are unlabelled. All pads have a central vertical LED indicator.

### Coordinate model

The chassis remains 700×418 design units, preserving the published 161.5×96.5 mm panel ratio. Control coordinates were measured proportionally from the real-panel photograph and rounded to whole design pixels:

| Physical group | Approximate design position |
|---|---|
| Left MASTER / SELECT encoders | x=39 / 115, y=49 |
| Left PRESETS / ALGORITHM encoders | x=39 / 115, y=126 |
| OCT− / OCT+ housing | x=39, y=181, 114×38 |
| 240×240 display bezel | x=180, y=28, 180×180 |
| KNOB1–KNOB4 | x=378 / 458 / 539 / 619, y=49 |
| Function matrix | x=385, y=129, 270px wide, 6 columns × 2 rows |
| 27-pad keybed | x=24, y=247, 636×164 |

The 11 upper pads are positioned at the chromatic black-key intervals between the 16 white-key positions. This is a geometry rule, not a change to note identity or MIDI mapping.

### WebPlayer behavior boundary

The upper-pad OP/PIT/GLO/MONO/POLY legends are reproduced because they are part of the physical FM-1 surface. They are secondary FM-1 hardware legends; the Roland S-760 WebPlayer still treats all 27 pads as musical note input (MIDI 60–86) in this project. The WebPlayer does not pretend to implement the FM-1's internal FM operator-edit functions.

The four right-hand knobs and the twelve function buttons remain wired to the existing S-760 browser controls. Their visual labels and positions now match the hardware, but their application semantics remain the documented S-760 adapter behavior, not a claim of stock FM-1 firmware equivalence.

### Validation status

Source-level tests were updated to assert the physical control order, approximate panel geometry, keybed rows and combo legends. No browser screenshot or iPhone visual acceptance has yet been performed. The resized 170×170 design-unit display frame is intentionally proportional to the physical 1.54-inch screen; its content has been compacted and made scrollable within the display area. Confirm legibility and touch targets on the user's iPhone before treating the layout as accepted.


### Encoder action alignment

The visual correction also exposed a control-semantic mismatch in the earlier adapter. The printed FM-1 labels now determine the corresponding physical action:

| Physical control | S-760 WebPlayer action |
|---|---|
| MASTER | Main output level |
| SELECT | Cycle the six S-760 browser pages |
| PRESETS | Select the current Performance |
| ALGORITHM | Select the current Part/Patch |
| KNOB1 | Sample root key |
| KNOB2 | Fine tuning |
| KNOB3 | Loop toggle |
| KNOB4 | Select Volume |

This is an explicit S-760 application adapter for the physical controls. It does not claim that the stock FM-1 firmware sends a particular MIDI/CC event for each encoder, nor that the S-760 application implements FM-1 synthesis functions. The SELECT/PRESETS distinction is deliberate: page navigation is assigned to the physical SELECT control, while preset/performance browsing is assigned to PRESETS.

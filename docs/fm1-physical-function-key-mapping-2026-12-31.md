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

The physical PAGE encoder continues to cycle all six pages. The hidden page router is retained as the encoder's page-selection target; it is not a second visible button row.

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

The branch handover reports GitHub Actions run **#332** as successful on the stated latest branch head `0a6991f915bf1c8cb60601905d64611e0bdb6383`. The earlier code/test head `e492e5f1d590e54459ab08fd57fdad3f8eee6d63` is the code head recorded by the initial validation section. Keep those revisions distinct: a documentation-only commit does not itself rerun or expand the code tests.

The available project validation record lists:
- Browser module syntax checks
- Runtime graph integrity check
- Web engine/UI tests
- S-760 CD-ROM graph decoder tests
- Portable PCM and key-state checks
- Sample-packer host checks

The exact test counts and run URL should be copied from the workflow run's own record before this note is used as a formal acceptance certificate. Host-side tests do not prove physical FM-1 button events, physical USB/BLE MIDI, touch/browser visual layout, or device acceptance.

## Remaining acceptance

1. Inspect the panel visually on Android Chrome and iOS Safari at the FM-1-sized viewport and verify all twelve controls remain legible and tappable in landscape and rotated portrait.
2. Tap each function button and confirm the visible status/page behavior matches this table.
3. Verify the PAGE encoder still cycles all six pages and the Audio / LOAD WAV controls still work.
4. Record physical FM-1 button/MIDI behavior separately before adding any hardware-control adapter. Do not infer it from this browser-only mapping.

No PR was merged, no deployment was performed, and no firmware was flashed.

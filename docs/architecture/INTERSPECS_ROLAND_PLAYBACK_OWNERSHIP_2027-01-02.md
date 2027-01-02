# Interspecs applicability — Roland S-760 WebPlayer playback ownership

**Date:** 2027-01-02  
**Product repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Candidate branch:** `integration/s760-interspecs-generation-ownership-2027-01-02`  
**Base:** PR #41 head `db8722299417c10d6bdebd225b1195da35cf68fc`  
**Tested implementation head:** `8135964afd598f3ab4d5a30a16026f54ba4ed153`  
**Latest branch head:** `181335534a307a510444a1705aaed04e44c08df4` (documentation-only readback record)  
**Status:** implementation slice on an isolated review branch; not merged or hardware-validated.

## 1. Interspecs sources and applicability

Reviewed the generic proposal in `d5vnphr62h-lang/fm1-interop-specs`:

- [SPEC.md v0.3](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/main/SPEC.md), blob `e2b193779937f46482313b40b9ea2680ef925f27`.
- [Project status and integration boundaries](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/main/docs/project-status-and-integrations.md), blob `0db57bd57f0a66de9b8299f34a5a9fc698ad86a4`.
- [Cross-project reconciliation issue #1](https://github.com/d5vnphr62h-lang/fm1-interop-specs/issues/1), including the Roland applicability and S7 boundary records.

Applicable reusable principles:

1. **Generation-scoped validity:** asynchronous work must not publish into a later session/source generation after the original request is cancelled or invalidated.
2. **Explicit ownership and lifetime:** every started voice belongs to the input request that created it; release must target that voice, not an ambiguous note number.
3. **Publish after validation:** decoded data is placed in the active decoded-sample cache only after the request is still current.
4. **Bounded realtime separation:** browser decoding and file reads remain outside the audio render path; the guard only checks request identity and does not add blocking work to the audio engine.
5. **Evidence separation:** host tests do not establish iPhone browser behavior or physical FM-1 MIDI/hardware behavior.

These are adopted as Roland-local implementation rules. No generic runtime library or cross-repository dependency is introduced.

## 2. Implemented in this candidate

### Pointer-request generation guard

New module: `web/s760-playback-guard.js`.

- Each pointer Note On creates a request identified by pointer ID and the current playback epoch.
- The request is checked after `ensureAudio()`, after file read and after decode.
- Pointer release removes the pending request. If decoding or audio initialization completes afterwards, the stale request cannot start a voice.
- STOP, octave changes and sample import invalidate the current epoch before stopping/replacing playback state.
- Decoded sample cache publication occurs only after the request passes the generation check.

### Exact voice ownership

Updated `web/s760-web-engine.js`:

- Added `noteOffVoice(voice)`, which releases the exact voice object created by the originating pointer request.
- Existing `noteOff(note)` remains available for legacy note-based callers.
- This prevents overlapping same-note pointer activations from releasing the wrong voice when their release order differs.

Updated `web/app.js`:

- Keyboard pointer-down creates a guarded request.
- Pointer-up, pointer-cancel and lost-pointer-capture release only the voice owned by that pointer.
- Late completions after pointer release, STOP, octave shift or source replacement are ignored.

This slice is deliberately narrower than the earlier full Web MIDI ownership proposal. The current CD-ROM-bank branch does not yet wire a MIDI session/port/channel lifecycle into the WebPlayer. The old PR #14 implementation is based on the earlier lazy-ZIP branch and was not copied wholesale; its G01–G18 harness also mirrors event handlers rather than loading the actual app handlers. Its tests are useful design evidence, not proof of the current application wiring.

## 3. Validation

Exact candidate head: `8135964afd598f3ab4d5a30a16026f54ba4ed153`.

- [Web and PCM host workflow run #365](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239477730): SUCCESS.
- WebPlayer suite: 44 tests passed, 0 failed.
- MR25A CD-ROM graph decoder: 7 Python tests passed.
- Portable PCM/key-state/sample-packer host checks: 5 Python tests passed; the C host suites completed successfully in the same workflow.
- New `tests/s760_playback_guard.test.mjs` cases cover pending Note On cancellation, pointer-specific voice ownership, source-epoch invalidation, STOP invalidation, pointer ID reuse and exact same-note voice release through the engine.

The workflow is host-side evidence only. No iPhone Safari/Chrome, physical FM-1, USB-MIDI or BLE-MIDI acceptance is claimed.

## 4. Explicit non-adoption: generic SysEx v0.3

Do **not** substitute Interspecs generic DATA/ACK/NACK v0.3 for Roland S7 SysEx v1.

- S7 v1 begins `F0 7D 53 37`; generic v0.3 begins `F0 7D 03`.
- S7 transfers complete 16 KiB slot images and uses its own CRC16/CRC32 integrity contract.
- Generic v0.3 is limited to 16 payload bytes per frame and at most 2,032 assembled bytes, with an XOR checksum.
- The shared placeholder manufacturer ID `0x7D` does not make the protocols compatible.

The existing [Roland PR #21 boundary note](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/21) remains the relevant protocol boundary record. Any future common endpoint needs explicit protocol demultiplexing and strict rejection; no generic framing, retry policy or completion-cache numeric limit is imported here.

## 5. Remaining work

1. Integrate and validate MIDI session/port/channel ownership against the current WebPlayer branch, not the old PR #14 base.
2. Add real app-handler integration tests for pointer cancellation, MIDI disconnect and source replacement; avoid relying only on mirrored test handlers.
3. Confirm decoded-cache eviction cannot remove buffers still referenced by active/releasing voices in the browser implementation.
4. Re-run the complete host suite on any later integration head.
5. Perform iPhone Safari practical acceptance and separate physical FM-1 USB/BLE tests.

## 6. Change-control boundary

This is an isolated implementation branch based on PR #41. No PR was created, no merge or deployment was performed, no firmware or physical storage was changed, no sample payload was committed, and no license was changed.

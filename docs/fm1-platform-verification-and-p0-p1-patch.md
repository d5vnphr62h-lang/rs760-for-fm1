# FM-1 Platform Verification and S-760 P0/P1 Patch

Date: 2026-12-21

## Scope and governance

Patch branch: `work/s760-fm1-platform-p0-p1-patch`
Base branch: `work/s760-fm1-hardware-firmware-slice`
Target file: `firmware/fm1/s760_fm1_app.c`

This is a non-merged source patch. No firmware was built or flashed. No licence was changed. The Dinghy platform source was inspected as an external reference and was not copied into this repository.

## Platform contract verified from upstream Dinghy

Inspected:
- `docs/API.md`, blob `1a0fe32a94c1f2f46b727355a4f52ce911f258e4`
- `firmware/src/platform.c`, blob `70c8af33d5adade24c5b6455aa413f52e17950e3`
- `firmware/src/dinghy.c`, blob `346e268910167ff360d0acb363c2b6ce19bd7abb`

Findings:
- Dinghy is a single-translation-unit build: `dinghy.c` includes `platform.c` first, then app code.
- Audio callback: 256 stereo frames at 44,100 Hz, approximately 5.8 ms per half-buffer; interleaved L/R int32_t values, Q15 amplitude, output starts zeroed.
- Audio callback must not perform flash, display, waits or filesystem work.
- MIDI get/send are main-loop operations; updater SysEx does not reach the app.
- `fm1_input_edges(&released)` returns button-press edges and separately fills release edges.
- The 27-note held mask is bit 0 F3 through bit 26 G5. `fm1_input_note_edges()` is also available for short presses.
- `platform_poll()` feeds the watchdog, services USB/updater and reads MASTER ADC. The platform applies MASTER scaling to audio output.
- Settings API accepts up to 256 bytes. It stores record length and CRC32 in a single 4 KiB sector at 0xFC000. A sector erase disables interrupts for tens of milliseconds (upstream docs specify approximately 50 ms); save only when all voices are silent.
- Flash writes are guarded by `FL_RANGE_OK`; sample-bank writes require a separately reviewed platform storage design.
- This Dinghy `platform.c` recognizes JEDEC `0x856014`. The second reported flash ID remains unverified against this exact base.

## Patch contents

1. Bounded scaffold capacities: 8 Partials and 8 Samples. These are engineering limits for the scaffold, not S-760 maximums or sample-memory claims.
2. All bounded Partial and Sample records are initialized by defaults.
3. Read-only Partial access fails closed (returns NULL) on an invalid index.
4. Writable Partial access rejects invalid indices; it never silently redirects edits to Partial 0.
5. The Partial screen reports invalid object selection and sample-slot counts above four instead of wrapping or masking values.
6. `ENC_ALGORITHM` selects among the bounded scaffold Partials; it is not represented as a DSP algorithm engine.
7. Settings include application magic and schema version. Parameter domains are checked on load.
8. The platform settings API already supplies exact record-length validation and CRC32. An extra app-level CRC8 was deliberately not duplicated.
9. SAVE only sets a request. The main loop performs the synchronous platform save only after `s760_voices_silent()` returns true. This function returns true only because the current `app_audio()` is intentionally silent; it MUST be replaced by real voice and release-tail accounting before PCM playback is enabled.
10. Failed saves are surfaced and can be retried by pressing SAVE again.
11. The MASTER pot is already handled by Dinghy's `platform_poll()`; the app no longer persists a disconnected `master_level` setting.

## Validation status

- Repository branch and source file were fetched from GitHub before editing.
- Updated source and this report are committed to the dedicated patch branch and fetched back for verification.
- No target compile was run: this environment does not contain the JieLi PI32v2 toolchain and matching AC79 SDK.
- No host build or hardware test was run.
- No A/B settings scheme: the inspected platform API owns one settings sector. A/B storage requires a separately designed and reviewed platform storage layer, not an app-only patch.
- Full-screen redraw remains and needs measurement/dirty-region optimization.
- No PCM playback, decoder, SMT, TVF/TVA/LFO DSP, voice allocator, sample cache or sample-bank storage is implemented.

## Required gates before hardware use

1. Pin the exact Dinghy upstream commit and deliberately integrate its single-TU build arrangement.
2. Run the exact PI32v2 build and record linker/section budget.
3. Add/run host tests for invalid Partial index, sample_count > 4, settings version/domain rejection and save failure/retry.
4. Confirm no voice can be active, including release tails, when settings_save() is called.
5. Confirm panel revision, flash JEDEC ID and display initialization.
6. Only after review and explicit authorization consider flashing.

No merge to `main`, no flashing and no licence change are part of this patch.

## Follow-up code-audit fixes (2026-12-21)

A second review identified five application-layer issues. The patch branch now contains these corrections:

1. **MASTER persistence:** `master_level` remains a UI default only and is explicitly documented as not persisted. On the inspected Dinghy platform, `platform_poll()` reads the physical MASTER ADC and the platform applies output gain. This must be revisited if a different base is selected.
2. **Signed MIDI note clamp:** note arithmetic remains signed until both lower and upper bounds are applied. Only then is it cast to `uint8_t`.
3. **Dirty-state separation:** `dirty` tracks instrument/object edits; `settings_dirty` tracks the two fields actually stored by this settings record (octave and selected Part). A successful settings save clears only `settings_dirty`; it cannot falsely mark Part/Patch/Partial edits as saved.
4. **Held-key release on context change:** before changing selected Part or audition octave, the app sends Note Off using the note and MIDI channel captured at Note On. The held-key mask is reset so a physically held key is re-articulated on the next poll under the new context. This is a MIDI-output release helper, not yet a DSP voice allocator panic.
5. **Part/Patch selection coherence:** selecting a Part from either SEL or the SELECT encoder reloads `selected_patch` from that Part's `patch_id`.

The changed source was fetched back from GitHub after commit and checked for all five corrections. This is a source-level verification only; it is not a compiler or hardware test.

### Remaining limitations

- The platform settings CRC32/length behavior is based on the inspected Dinghy API/platform source. Before claiming it as the final target contract, pin the exact upstream Dinghy commit in the project and compile against that exact source.
- The current patch still does not implement a voice allocator. The MIDI release helper prevents orphaned external MIDI notes on Part/octave context changes, but cannot flush future internal DSP voices until that engine exists.
- `s760_voices_silent()` remains a deliberate silent-engine stub. Do not enable PCM playback while it returns unconditional true.
- Object edits and settings are still separate persistence domains. The SAVE label currently requests the platform settings record only; it does not save Part/Patch/Partial object edits. The UI must not imply otherwise when object editing becomes persistent.

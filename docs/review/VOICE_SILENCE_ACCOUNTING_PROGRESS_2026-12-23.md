# Voice-silence accounting progress — 2026-12-23

Action note for commit `b48e37e924793b85748175872db6e146788e4da7`.

## Change
- The FM-1 app now includes the portable PCM engine API and owns a static engine instance plus an explicit readiness flag.
- Playback-enabled builds remain fail-closed while the real renderer has not initialized/bound the engine.
- Once the renderer marks the engine ready, `s760_voices_silent()` consults `s760_pcm_active_voices()` instead of a playback macro constant.
- `s760_backup_stop()` now requests release of all local PCM voices when the engine is ready, in addition to releasing held MIDI keys.

## Evidence boundary
The app's `app_audio()` is still a silent stub and does not initialize, render, or mark the engine ready. Therefore the production path remains fail-closed; this commit does not claim that the actual FM-1 renderer is integrated.

The PCM engine's `active` flag remains set during release and is cleared by render only when the release reaches zero (or the sample naturally ends). Thus `s760_pcm_active_voices()` includes release tails when called on the live engine.

## Next
Add app-level tests proving: unready engine blocks save; ready/empty engine allows save; active voice blocks save; Note Off leaves the release tail counted; completed release allows save; backup stop initiates release. Run strict C99 and sanitizers on the exact new head. No merge, flash, deployment, or licence change.

## Test action note — 2026-12-23

Added app-level regression tests in commit `1befa1c5acd9d01985818a029379cae02e226b52`:
- unbound engine is fail-closed in playback-enabled builds;
- initialized/ready empty engine reports silent;
- Note On makes the gate busy;
- Note Off keeps the gate busy throughout the release tail;
- rendering the final release frame retires the voice and allows silence;
- backup stop initiates local PCM release and does not report silence early.

The test harness still needs to link the portable PCM implementation into the app integration test; CI has not yet validated this change.

## Test-runner action note — 2026-12-23

Updated `tests/run_s760_pcm_tests.sh` in commit `d78aeb57cfb3cef18d164f7970d9772a2e1aa1ce` so both normal and explicit silent-build app tests link `firmware/common/s760_pcm.c` and `-lm`. This makes the app-level gate tests exercise the real portable PCM implementation rather than a stub.

## CI sanitizer wiring note — 2026-12-23

Updated `.github/workflows/s760-pcm-host-tests.yml` in commit `da9b2e98b3199964ceafad1d722588c42f5517e6`. Both normal and silent app integration tests now link the real PCM implementation and math library in the ASan/UBSan step, matching the strict host test runner. The workflow should now validate the same integration code on the exact branch head.

## First CI finding and correction — 2026-12-23

Host CI run `51448646795` (tested commit `da9b2e98b3199964ceafad1d722588c42f5517e6`) reached the strict C99 step and failed in the pre-existing fail-closed assertion because the preceding new tests had left the static engine readiness flag set. This was test-fixture state leakage, not a production-code assertion failure.

Commit `075508316b24f42793d84f7a0ba64885ffd365d4` resets the app fixture at the start of the fail-closed test. Re-run host CI on this corrected head before accepting the change.

## Second CI finding and correction — 2026-12-23

Host CI run `51448718463` (tested commit `075508316b24f42793d84f7a0ba64885ffd365d4`) passed the normal app gate assertions but failed the explicit silent-build variant. That build intentionally compiles with `S760_PCM_PLAYBACK_ENABLED=0`, where the documented predicate always permits the silent-build path; the new tests had incorrectly expected playback-enabled semantics in that variant.

Commit `95f966b00b36725c321236ee3f9b5412df14047d` makes the gate assertions conditional on the compile-time playback mode while retaining direct active-voice assertions in both variants. Re-run CI on this corrected test head.

## Third CI finding and correction — 2026-12-23

Host CI run `51448793273` (tested commit `95f966b00b36725c321236ee3f9b5412df14047d`) found one remaining unconditional busy-gate assertion after three release frames in the explicit silent-build test. The engine's active-voice assertion passed; only the compile-mode-specific predicate expectation was wrong.

Commit `99513fe93a2e84bf21e0d4879ec5a7eba848d8f8` makes that final predicate assertion conditional on `S760_PCM_PLAYBACK_ENABLED`, consistent with the earlier test corrections. Re-run CI on this corrected head.

## Validation result — 2026-12-23

Corrected voice-accounting code/test head `99513fe93a2e84bf21e0d4879ec5a7eba848d8f8` passed GitHub Actions run [51448864436](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51448864436).

All workflow steps passed:
- strict C99 host test runner;
- Dinghy entry wrapper static contract;
- deterministic host benchmark;
- AddressSanitizer / UndefinedBehaviorSanitizer, including both normal and explicit silent-build app tests.

The later branch head contains documentation-only follow-up notes; the validated code/test files are unchanged after the tested SHA.

## Final status and remaining boundary

**Host-level predicate contract: PASS.** The app gate blocks when the engine is not ready, blocks while a voice is active or in release, and allows only after the release completes. Backup stop initiates local PCM release. The portable engine counter already counts release-tail voices because they remain active until render retires them.

**Actual FM-1 audio integration: NOT DONE.** `app_audio()` remains silent and does not initialize, render, or mark the engine ready. Production playback-enabled builds therefore remain fail-closed. No target build, full image, RAM/timing proof or hardware evidence is claimed.

No merge, PR-state change, flash, deployment, sample payload commit, licence change or `main` modification occurred.

## Handoff synchronization note — 2026-12-23

Updated `docs/review/CHATGPT_HANDOFF_ROLAND_S760_FM1_2026-12-23.md` in commit `b592d21066603ccb53421925173deb2e8d0b60c8` with the validated voice-silence host work, exact CI run, evidence boundary, and revised next-step order. It explicitly distinguishes the host predicate test from a live FM-1 renderer integration.


## Dinghy freestanding formatter remediation — 2026-12-24

Updated `firmware/fm1/s760_fm1_app.c` in commit `13c21a7725cff6cda9e8ce09dbf6bd47ae81225f` after the pinned Dinghy 0.6.1 target probe exposed an unsupported hosted-libc dependency.

- Removed `<stdio.h>` and `<string.h>` from the firmware app translation unit.
- Replaced all 12 `snprintf()` display calls with bounded, null-terminated local text-builder helpers for literal text, characters, unsigned integers, and signed integers.
- Preserved the existing field widths and display formats, including zero padding and explicit signs.
- Replaced the two `memset()` calls with a small local byte-zeroing helper, so the app no longer depends on a hosted string header or an implicit libc declaration.
- Retained `<stdint.h>` and `<stddef.h>` for the integer and size types used by the app.

This is a source-level compatibility change only. Host tests and the Dinghy target compile must still run against the resulting branch head; no target-build success, complete firmware image, flash, or hardware runtime is claimed here.


## Formatter host-test correction — 2026-12-24

The first host CI run after the formatter change (run `51476494934`, tested source commit `13c21a7725cff6cda9e8ce09dbf6bd47ae81225f`) caught an over-escaped C null character literal in the new bounded text builder (`'\\\\0'` rather than `'\\0'`). Corrected both terminators in commit `30fd0a9b990b9991ea2f5cb478860c0db5fe803d`. The host workflow must be rerun on this correction; the first run is recorded as FAIL, not waived.


## Dinghy target probe finding and workflow correction — 2026-12-24

Inspected target probe run #5 (`51476552492`), tested at `30fd0a9b990b9991ea2f5cb478860c0db5fe803d`. The pinned JieLi PI32v2 compiler completed the assembly and S-760 entry compilation, and the linker completed successfully and created `s760-dinghy.elf`. The job then failed during evidence collection because the workflow invoked a nonexistent `$JIELI_TOOLCHAIN/common/bin/size` executable. This is a workflow tooling-path failure after link, not a C compile or linker failure.

Corrected `.github/workflows/s760-dinghy-target-build.yml` in commit `3596fc6d5a8e28998fbb3256faa5d48114fa6381` by removing the unsupported `size` invocation. The existing `objdump -h` section report remains the source for section layout evidence. Re-run the target probe on this correction before claiming a completed target probe. This remains a non-flashing application link probe, not a full Dinghy firmware package or hardware validation.


## Dinghy target link inspection and PCM callback bring-up — 2026-12-24

Target probe run #6 (`51479322497`) completed successfully at workflow-fix commit `3596fc6d5a8e28998fbb3256faa5d48114fa6381`. Its artifact contains `s760-dinghy.elf`, section table, symbols, disassembly, and `.text` binary. The ELF section sizes are: `.text` 0x76F4 (30,452 B), `.ram_text` 0x0B6C (2,924 B), `.data` 8 B, `.bss` 0x41F8 (16,888 B), `.pool` 0x7800 (30,720 B), `.noinit` 0x4C (76 B). These are baseline figures for the prior silent app stub; they do not include a live PCM engine because the PCM implementation was not part of that link and the compiler removed the unused engine paths.

Inspection of pinned Dinghy `platform.c` and `docs/API.md` confirms the app callback runs in the ALNK0 audio interrupt, with 256 stereo frames at 44.1 kHz (5.8 ms per block), in interleaved Q15 format. The platform zeroes the output buffer before the callback and applies MASTER gain, clipping, USB audio tap, and DAC handoff afterwards. The callback must not perform flash, UI, MIDI, waits, or allocation. The platform enables IRQs before entering `app_main()`, so the PCM workspace is initialized lazily on the first `app_audio()` callback rather than relying on `app_main()` to win a race against the first audio interrupt.

Implemented the first bounded callback integration in commit `84ad9120c3caf7175a4ea35db728cd1db65179ab`: the static PCM engine is initialized at Dinghy's `FS` rate on the first callback, readiness is published through a volatile byte, and each block is passed to `s760_pcm_render()`. No sample descriptors or note-event producer are wired yet; the callback therefore remains silent by design. Main-loop code must not directly mutate active voice state once note triggering is introduced; that future path needs an ISR-safe command handoff.

Added an app regression test for callback initialization, sample rate, release default, empty voice count, zero output, and readiness in commit `51b90e108ac996203b84d042960213684bb98d23`. Updated the target workflow in commit `298342373b7aa5063db3d25adb0f7297df022f9c` to compile and link `firmware/common/s760_pcm.c` explicitly, so the next target run validates the actual PCM implementation rather than only the app stub. Host and target workflows are triggered by the code changes and must complete before this integration slice is accepted.

Evidence boundary: run #6 proves the pre-integration S-760 app wrapper compiles and links with Dinghy. It does not prove the new PCM callback integration until the new target workflow completes. No full Dinghy `.fwsc` package, runtime timing measurement, active sample playback, hardware test, flash, or deployment is claimed.

## 24 December 2026 — PI32v2 link blocker and correction

- Target probe run #8 (51480033139) reached the compile/link step but failed at link: s760_pcm_render referenced unavailable __divdi3 (64-bit division runtime helper). Toolchain and pinned AC79 SDK setup both completed successfully.
- Corrected the PCM render arithmetic in commit f752ec2f203b54d65ec6e114bb8b267d5880df0f: Q32 interpolation now uses a 32-bit fractional shift, and signed gain/envelope divisions use a bounded 64-by-32 restoring divider. This removes unsupported 64-bit divide operations from the render path.
- This is a source-level correction only. Host regression and target link must be rerun before claiming target success; no firmware package, flash, or hardware validation is implied.

- Follow-up realtime review: the first no-`__divdi3` correction used a restoring divide inside the per-sample render loop. That was rejected as unsuitable for a bounded low-latency ISR. The final render path instead uses Q32 interpolation by shift and compile-time constant divisions for envelope/pan scaling; the variable restoring divider remains confined to non-render pitch-step/release setup.
- The isolated PI32v2 probe and host CI passed on the preceding correction commit. The final render-path constant-time revision is being revalidated by fresh host and target workflows; it is not yet a timing benchmark on physical FM-1 hardware.

## 24 December 2026 — bounded PCM command handoff

Implemented a fixed-capacity single-producer/single-consumer command queue in:
- `firmware/common/s760_pcm_queue.h`
- `firmware/common/s760_pcm_queue.c`

Contract:
- Main-loop code is the sole producer; the Dinghy ALNK0 audio ISR is the sole consumer and sole mutator of `s760_pcm_engine`.
- Note On, Note Off and channel All Notes Off are queued as compact fixed-size commands.
- The ISR drains at most 16 commands per 256-frame callback before rendering. No allocation, waiting, flash, MIDI or UI work is performed by the queue consumer.
- Sample descriptors and their PCM storage must be immutable and resident for the lifetime of queued commands and voices.
- Queue capacity is 16 entries (15 usable). On overflow, the producer raises a resync flag and rejects further commands. The ISR then requests release of all voices, discards pending events and clears the flag. This deliberately fails closed rather than allowing a stale Note On to survive a lost Note Off.
- Backup Stop now queues All Notes Off instead of directly mutating the PCM engine from the main loop.
- The local keyboard routes Note On/Off into the queue only when a valid active sample descriptor has been bound. The production descriptor is still not bound to the CD-ROM sample bank; no real S-760 PCM payload is claimed.

Added `tests/s760_pcm_queue_test.c` for FIFO ordering, bounded drain, index wraparound, invalid commands, overflow resynchronization and recovery. Extended the app integration test to assert that key events do not mutate voices until the audio callback consumes the queue. Updated the strict host runner to link and test the queue and updated the Dinghy target workflow to compile/link the queue object.

Validation is pending on the exact resulting branch head. The existing PASS runs predate this queue change and do not validate it. No sample bank binding, physical timing measurement, hardware test, flash, merge, or deployment is claimed.


### Queue test correction — 24 December 2026

The first host run for the queue change exposed a fixture mismatch in the overflow test: its engine output rate was still 48 kHz while the sample fixture and four-frame release expectation were 1 kHz. The production queue's resync path correctly initiated release; the test's four rendered frames were simply too short for the configured 48 kHz release. Corrected the test engine rate to 1 kHz so the asserted four-frame release duration matches the fixture. The failed run is retained as a real test failure; the corrected head must pass fresh host and target CI.


The first correction only changed the wraparound test's 48 kHz initialization; the overflow test still had its separate 48 kHz initialization. The next host run therefore reproduced the same assertion failure. Corrected the remaining overflow fixture as well. This second failure is retained in CI history; the new commit must pass the full host suite before acceptance.


### Silent-build link correction — 24 December 2026

The corrected strict host run passed the standalone queue suite and normal PCM tests, then exposed a missing queue translation unit in the explicit silent-build app test link command. Added `firmware/common/s760_pcm_queue.c` to that second app-test link line as well. This was a test-runner linkage omission; the production queue implementation and normal app-test link were already present. The new head must rerun the complete strict, benchmark and sanitizer steps.


### Backup Stop ownership test update — 24 December 2026

The next strict host run passed the queue unit tests, PCM tests and sample-page tests, then caught an app integration test that still expected `s760_backup_stop()` to mutate the engine synchronously. That expectation is no longer valid under the new ISR-ownership contract. Updated the test to assert the voice remains unchanged after the producer queues All Notes Off, then becomes releasing only after `app_audio()` consumes the command, and retires after the expected release frames. Production behavior is unchanged by this test-only correction.


### Sanitizer and target-linker CI corrections — 24 December 2026

The latest host run passed strict C99 tests, app integration tests, the Dinghy entry wrapper and the deterministic host benchmark. The sanitizer step then failed at link time because its two app-test variants still omitted `s760_pcm_queue.c`. Added the queue source to both sanitizer app links and added a dedicated ASan/UBSan build/run for the queue tests. Also added the queue source/header to the workflow path filter.

The non-flashing PI32v2 target job compiled the new queue object but the link command failed because the YAML shell block contained doubled backslashes at line endings; the linker received a literal backslash argument. Corrected the shell continuations to single backslashes. Both changes require fresh CI on the updated head; no target PASS is claimed.

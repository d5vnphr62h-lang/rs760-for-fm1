# Claude verification report - Roland S-760 x FM-1 - 2026-12-23

Repository: d5vnphr62h-lang/rs760-for-fm1. Branch: `work/s760-audit-remediation-2026-12-23`. PR #10 (draft, open, unmerged, not touched).
Base: `a75571b9c083c7ef785311833a3b95babd76077d`. Candidate head verified: `3c00cb866712e6a08c050937098720af06107fe2`.
Environment: Linux x86_64 cloud container, gcc 13.3.0, Python 3. No hardware, no firmware flash, no target build.

## Evidence grades
| Grade | Status |
|---|---|
| Host tests | PASS at 3c00cb8 (own run, see commands) |
| Isolated PI32v2 compile/link probe | CI run 51360020314 PASS on 3c00cb8 (not re-run by me) |
| Full Dinghy target image | NOT done |
| Hardware runtime | NOT done |

## Commands run at 3c00cb8
- `sh tests/run_s760_pcm_tests.sh` -> pcm tests (fine-tune worst error 0.152 cent), key-state, sample page, packer (5), app key (x2): all PASS.
- `python3 tests/test_s760_dinghy_entry.py` -> PASS (static contract only).
- ASan+UBSan on PCM and app-key tests earlier today (a75571b base code): no reports.

## AUD-06 (CI SHA mismatch) - resolved as follows
Host-test workflow last ran on 15b7dac. `git diff 15b7dac 3c00cb8` touches only 4 docs files, so no code or test changed after that run, and the path filter correctly skipped it. The PI32v2 probe did run on 3c00cb8 (run 51360020314, success). Re-run host CI after the commit below changes `tools/` and `tests/`.

## Finding status
| ID | Status | Evidence |
|---|---|---|
| SP-01 int() coercion before type check | REPRODUCED, FIXED | float 60.9, "60", True, 1.5 loop, "5" start were accepted. Now PackError. |
| SP-02 raw exceptions | REPRODUCED, FIXED | None/"abc"/[1] raised TypeError/ValueError; 2**40 raised struct.error. Now PackError. |
| SP-03 sample_index exact int | REPRODUCED, FIXED | True accepted, 1.0 raised struct.error. Now PackError. |
| SP-04 store_magic uint32 | REPRODUCED, FIXED | -1 and 2**40 were silently masked. Now PackError. |
| UP-01..03 (S7 uploader) | NOT CHECKED | `tools/s760_s7_upload.py` is not on this branch (PR #7 branch). |
| PAR-01..05 (C/Python parity) | NOT CHECKED | Needs the S7 branches and a round-trip test. |
| AUD-01 voice/release-tail counter | PARTIAL | `s760_pcm_active_voices()` exists and is tested, but counts `active` only and `s760_voices_silent()` in `firmware/fm1/s760_fm1_app.c` does not use it; it returns `S760_PCM_PLAYBACK_ENABLED == 0` (fail-closed default 1). The earlier claim "returns 1 unconditionally" is outdated. Release tails: verify that `active` stays set during release before wiring it in. |
| AUD-02 COMMIT power loss / flash map | OPEN | Not in scope of this branch; flash range 0x97000..0xB6FFF still unapproved. |
| AUD-03 Dinghy wrapper | OPEN | Static contract test passes; no SDK build. |
| AUD-04 sample page | OPEN | Validator only; no cache/pinning/publication. |
| AUD-07/08 | NOT CHECKED | |

## Change made
Commit adds `_strict_int()` to `tools/s760_sample_pack.py` (exact int type, range check, PackError) and covers sample_index, store_magic, original_key_midi, loop_mode_raw and the five 24.8 position fields. Two new tests in `tests/test_s760_sample_pack.py`; they fail on the old code (confirmed by reverting the tool) and pass on the new. Numeric JSON ints remain accepted, so existing manifests are unaffected.

## Next patch order (recommendation)
1. Wire `s760_voices_silent()` to a real counter that includes release tails, with tests; keep fail-closed until then.
2. Fetch PR #4-#7 heads; check UP-01..03 and add Python-to-C round-trip fixtures (PAR-01..05).
3. Non-flashing Dinghy build trial with ELF + map.
4. Owner sign-off on P0 items p0-1..p0-8.

No merge, flash, licence change or `main` change was made.

## Update 2026-12-23 (late): S7 uploader and parity (UP-01..03, PAR-01..05)
Work and evidence are on branch `work/s7-parity-verification-2026-12-23` (commit `a50f99a`, based on PR #7 head `579a0ca`), file `docs/review/S7_UP_PAR_VERIFICATION_2026-12-23.md`. Host only; no target or hardware evidence.

| ID | Status |
|---|---|
| UP-01 | FIXED at 579a0ca (strict ACK slot check, incl. HELLO 0x7F) |
| UP-02 | REPRODUCED, low: fatal NAK offsets are not checked; upload still aborts |
| UP-03 | REPRODUCED, design limit: ACK has no command echo; ABORT reuses the failed sequence; lost final COMMIT ACK makes the uploader report failure although the device committed |
| PAR-01..05 | No divergence in 6,502 mutated slot images (C `record_valid()` vs Python `validate_slot()`); 1,208 accepted |
| SP-01..04 | Still open on the PR #4-#7 chain packer; fixed only here (c1f6de6). Reconcile the two `tools/s760_sample_pack.py` versions before merging |

Next in the handoff order: step 3 (voice counter with release tails), then the non-flashing Dinghy build trial.

## Note 2026-12-26 (Claude): AUD-01 implementation not pushed
I implemented a quiescence predicate and app probe hook locally (all host tests, ASan/UBSan green) but the branch had meanwhile gained its own engine-bound gate (`s760_voices_silent()` using `s760_pcm_active_voices()` / `s760_pcm_is_silent()`). To avoid a conflicting duplicate I did not push that code. Still-useful fact from my check: `active` stays set through the release tail (render() ramps the envelope to zero before clearing it), so a releasing voice is counted. Still to verify on the new gate: Note Off / CC123 paths keep the counter correct, and the render loop must keep running while storage quiesce waits.

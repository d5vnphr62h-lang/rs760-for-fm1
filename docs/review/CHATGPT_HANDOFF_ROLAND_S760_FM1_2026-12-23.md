# ChatGPT handoff - Roland S-760 x M-VAVE FM-1
Snapshot: 2026-12-23 (evening). Written by Claude. The owner is the final decision-maker.
Repository: `d5vnphr62h-lang/rs760-for-fm1`. Branch: `work/s760-audit-remediation-2026-12-23`. PR #10: draft, open, unmerged.
Base: `a75571b9c083c7ef785311833a3b95babd76077d` (`work/s760-fm1-platform-p0-p1-patch`).
Code verified by Claude: `3c00cb8`; Claude's change on top: `c1f6de6` (packer fix + report). Re-fetch the branch and use the live head before you work; do not trust SHAs written here.

## 1. Read in this order
1. This file.
2. `docs/review/CLAUDE_VERIFICATION_REPORT_2026-12-23.md` (commands, statuses, evidence grades).
3. `docs/review/ROLAND_S760_PROJECT_HANDOFF_2026-12-23.md` and `docs/review/CLAUDE_HANDOFF_ROLAND_S760_FM1_2026-12-23.md` (finding register SP/UP/PAR/AUD, P0 list, S7 audit scope). Two statements there are outdated, see section 3.
4. `docs/architecture-consistency-audit-2026-12-21.md`.
5. Validation note on a separate branch: `notes/validation-2026-12-23`, file `docs/validation-2026-12-23.md` (claims about stock V16 MIDI, checked against the repos).

## 2. Hard rules (unchanged)
- Do not merge, change PR state, flash firmware, change licences, copy GPL-only helpers, commit extracted sample payloads, or touch `main`.
- Do not claim a test passed unless you ran it; record the SHA, command, environment and result.
- All 27 FM-1 keys stay musical Note On/Off. Do not invent stock V16 button, encoder or CC mappings; they need raw hardware captures.
- Keep this project separate from `moog55` and `fm1une`. Do not copy instrument mappings between them.
- Push only narrow commits to the remediation branch. After each action, write a short note in the repo (the owner asked for this because of usage limits).

## 3. State of the evidence
| Grade | Status |
|---|---|
| Host tests | PASS at `3c00cb8` and after `c1f6de6` (Claude's own run). |
| Isolated PI32v2 compile/link probe | CI run 51360020314 PASS on `3c00cb8`. Not a full image. |
| Full Dinghy 0.6.1 image, linker map, RAM budget, ISR/DMA timing | NOT done. |
| Hardware runtime | NOT done. No hardware result exists. |

Corrections to older text:
- "`s760_voices_silent()` returns 1 unconditionally" is outdated. It returns `S760_PCM_PLAYBACK_ENABLED == 0`, default 1 (fail closed). `s760_pcm_active_voices()` exists and is tested but is NOT wired in and counts `active` only; release-tail behaviour is unverified.
- SP-01..SP-04 (packer) are fixed in `c1f6de6` with tests that fail on the old code. The host-test workflow has not yet run on that commit; check the run.
- The CI SHA mismatch (AUD-06) was caused by docs-only commits after `15b7dac` that the path filter skips. Confirm with `git diff 15b7dac 3c00cb8`.

## 4. What is proven and what is not
Proven on host: PCM pitch -60..+60 semitones inclusive (+-61 rejected), worst fine-tune error 0.152 cent over all 24,321 combinations; channel-scoped Note Off, generation-checked handles; unscoped Note Off removed in PR #10; sample-page validator (bounds, CRC32); Dinghy entry wrapper contract (static only); packer strictness after `c1f6de6`.
Not proven: everything in section 3 marked NOT done; S7 uploader (UP-01..03) and C/Python parity (PAR-01..05) - those files live on the PR #4-#7 branches and Claude has not read them; COMMIT power-loss safety; flash map (`0x97000..0xB6FFF` is not approved); sample cache, pinning and eviction; stereo SMT; full MIDI -> Part -> Patch -> Partial route; 24-voice capacity (Roland reference, engine max is 4, nothing measured on the FM-1).
Stock V16 facts (FX CC70-93, CC7 master, 8 parts, 20 voices, 64 steps) come from M-VAVE release notes as cited in the moog55 docs. Nobody has read the notes directly in this project, and the 20 voices do not apply to our engine. Encoder, button and preset MIDI of stock V16 has not been captured.

## 5. Suggested tasks, in order
1. DONE by Claude (late 2026-12-23): UP-01..03 and PAR-01..05 checked on branch `work/s7-parity-verification-2026-12-23` (commit `a50f99a`); see `docs/review/S7_UP_PAR_VERIFICATION_2026-12-23.md` there. Open follow-ups: offset check on fatal NAK, ABORT sequence / command echo, committed-state query, reconcile the two packer versions.
2. DONE: Python-to-C round trip (fuzz of 6,502 images, no divergence) is in the same branch.
3. Make `s760_voices_silent()` use a counter that includes release tails; test Note On/Off, sustain, release, channel ownership. Keep fail-closed until proven.
4. Non-flashing Dinghy build trial pinned to `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`; keep ELF, map, symbols.
5. Prepare owner decision requests for P0 items p0-1..p0-8 and the licence question; do not decide them.
For each finding report: path, line, head SHA, reproduced yes/no, regression test, status (fixed / partial / open / regressed / not reproducible).

## 6. Do not
Describe Gemini's audit as source-verified, call the project ready for merge or flash, or present host benchmarks as FM-1 performance.

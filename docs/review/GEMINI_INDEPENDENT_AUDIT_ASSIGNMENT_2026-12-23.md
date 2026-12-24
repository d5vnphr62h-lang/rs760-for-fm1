# Independent Gemini Audit Assignment — Roland S-760 × M-VAVE FM-1
**Audit date:** 2026-12-23  
**Repository under audit:** `d5vnphr62h-lang/rs760-for-fm1`  
**Active remediation branch:** `work/s760-audit-remediation-2026-12-23`  
**Current PR #10 head:** `323efa9f3b3ebcda7164000806e90c1426fa07ba`  
**PR #10 base branch:** `work/s760-fm1-platform-p0-p1-patch`  
**Base SHA:** `a75571b9c083c7ef785311833a3b95babd76077d`

## Mission
Perform a genuinely independent, read-only audit of the Roland S-760 × FM-1 project. Review every relevant current repository/PR workstream, identify all changes since your previous Roland S-760 audit, and independently verify the latest claims attributed to Claude as well as all changes made by ChatGPT since that audit. Do not accept PR descriptions, handoff text, CI badges, or prior model conclusions as proof.

This is an audit, not an implementation task. Do not commit, push, merge, deploy, flash firmware, modify hardware, overwrite files, alter licences, or change PR state.

## First: establish the previous Gemini audit baseline
1. Locate your most recent actual Gemini-authored Roland S-760 × FM-1 audit report, including attachments or project documents if available.
2. Record its exact date, repository, branch, commit SHA, scope, verdict and all findings.
3. If you cannot locate the report, say so explicitly. Do not substitute the FM1UNE or Moog55 audits; those are separate projects. Do not infer the old baseline from a summary.
4. Conversation history references an older Dec 20 checkpoint: branch `work/s760-fm1-hardware-firmware-slice`, commit `616d442ac5a46bdd085c9864ba2b254d1ec22597`. Treat this only as a lead until verified.

## Repositories and scope
- Primary project repository: `d5vnphr62h-lang/rs760-for-fm1`.
- This is the only writable Roland S-760 project repository found under the connected GitHub account.
- External references such as `Sound-Research/Roland-S-760` may be consulted read-only where relevant, but do not assume they are forks or project-owned repositories.
- Do not mix in `moog55` or `fm1une`.

Audit all relevant branches/PRs, not just PR #10:
- PR #2 — PCM lifecycle, pitch overflow, key state, benchmark and platform/firmware baseline.
- PR #3 — historical/superseded NULL-render checkpoint; verify it is not accidentally treated as active work.
- PR #4 — clean-room S7 SysEx v1 protocol and host uploader.
- PR #5 — S7 sequence bounds, storage quiescence and validation hardening.
- PR #6 — S7 ABORT slot and recovery validation.
- PR #7 — host recovery/input-bound follow-up.
- PR #8 — standalone browser Alpha 0.1.
- PR #9 — FM-1 MIDI auto-discovery and CC learning.
- PR #10 — current ownership/storage safety remediation, Dinghy wrapper and sample-page validator.

For each PR fetch the exact current head/base, complete diff, changed files, review threads, comments, commits and CI runs. Detect stale PR heads, shared ancestry, duplicated or contradictory implementations, missing workflow triggers, and whether the claimed CI run actually tested the exact head.

## Claude claims — attribution must be proven
The repository PR timelines retrieved for this assignment currently show comments from `d5vnphr62h-lang`, not a clearly identified Claude account. Do not attribute those comments to Claude without evidence. If Claude's latest report/message is available in conversation history, attachments, or another linked source, identify it and cite exact text/date. Otherwise list “Claude-attributed claims unavailable/unverified” and ask for the original Claude handoff; do not invent claims.

Claims in the current PR descriptions that must be independently checked (regardless of author):
- PR #2: channel/voice ownership, pitch bounds, NULL-engine render behavior, 27-key edge handling, benchmarks, PI32v2 portability statements, Dinghy API compatibility and sample storage feasibility.
- PR #4: S7 framing, state machine, 16 KiB staging, sequence/offset checks, CRC, retry/idempotency and slot-only callback. Verify the power-loss limitation and absence of target adapter.
- PR #5: sequence upper bounds, acquire/restore storage quiescence, timeout rollback, FAULTED latch, S7PG raw 24.8 validation, archive/JSON limits, ACK field validation, canonical 7-bit/CRC16 rules, ABORT and lost-ACK recovery.
- PR #6: ABORT slot/session/status validation and completed-COMMIT retry-cache behavior. Verify the claim is only host-fixture evidence.
- PR #7: compressed ZIP 512 MiB pre-parse bound; retryable `ERR_NOT_SILENT` COMMIT NAK only with matching accepted-offset fields; exact current-head CI.
- PR #8: browser AudioBuffer audition engine, object hierarchy, voice allocation, local import, 27-key layout, and stated omissions (SMT/TVF/TVA/LFO, Roland loop/de-emphasis and verified object semantics).
- PR #9: MIDI discovery/CC inventory and the explicit boundary that CC observation does not identify control semantics; V16 panel mappings and iOS WebMIDI/SysEx remain unverified.
- PR #10: unscoped Note Off removal, fail-closed flash gate, freestanding PCM core, LCD-idle MIDI drain, Dinghy entry wrapper, sample-page validator and PI32v2 isolated link probe.

## ChatGPT changes since the prior Gemini baseline — verify exact diffs
At minimum independently inspect:
1. `firmware/common/s760_pcm.[ch]`: channel-scoped Note Off, ownership/generation handling, no unscoped API, no libc memset dependency.
2. `firmware/fm1/s760_fm1_app.c`: fail-closed flash eligibility; ensure the current silence function cannot falsely report silent while PCM playback is enabled; verify MIDI drain and redraw dirty-flag race behavior.
3. `firmware/fm1/s760_dinghy_entry.c`: include order, macro scope, declarations, duplicate app symbols, exact Dinghy 0.6.1 compatibility and callback execution context.
4. `tests/test_s760_dinghy_entry.py`: ensure tests are meaningful and not merely string-presence tests that can pass broken code.
5. `firmware/common/s760_sample_page.[ch]`: arithmetic overflow, null pointers, invalid loop metadata, page-index calculation, CRC-32 known vector, payload bounds and API contracts.
6. `tests/s760_sample_page_test.c`: boundary/negative coverage and sanitizer behavior.
7. `.github/workflows/s760-pcm-host-tests.yml` and `.github/workflows/s760-pi32v2-pcm-probe.yml`: triggers, exact source inclusion, shell continuations, toolchain pin, artifact correctness and exact commit association.
8. `docs/fm1-pi32v2-portability-audit.md`: confirm every claim against source/CI; identify stale statements and distinguish isolated probe from full firmware build.
9. Sample packer/uploader/protocol cross-compatibility and shared golden vectors; check no wire-format drift between Python and C.
10. Browser Alpha and MIDI work against the original S-760 object graph and FM-1 physical constraints.

## Required technical audit areas

### A. Firmware and realtime safety
- strict C99/C11 portability, target compiler assumptions, undefined behavior and integer overflow;
- no heap allocation, filesystem/card I/O, blocking locks, USB waits, decompression or display work in audio ISR;
- voice ownership, channel isolation, Note Off, voice stealing, release-tail lifecycle and All Notes Off;
- null/zero-frame render contracts and invalid engine/input handling;
- pitch-step and release arithmetic on the actual PI32v2 target;
- ISR worst-case execution time, stack use and memory placement.

### B. Dinghy 0.6.1 integration
- Verify the pinned upstream commit `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e` and the actual source API.
- Verify that `LCD_IDLE` is defined before `platform.c`, callback signature/context is valid, and the S-760 guard cannot run on update/crash screens.
- Confirm one and only one `app_main()`/`app_audio()` definition and no accidental demo app linkage.
- The current wrapper has only a static source-contract test. Do not call it a successful Dinghy build.
- Confirm the licensing status of every Dinghy source/header that a proposed build would compile/link. No GPL-only helper may be copied or linked absent an explicit licence decision.

### C. Flash and S7 protocol
- Verify the exact state-machine transitions and every malformed/duplicate/reordered/lost frame path.
- Confirm host cannot supply arbitrary flash addresses and only logical slots 0..7 are reachable.
- Verify sequence wrap/bounds, session replay, ACK/NAK status/offset/slot fields, CRCs, idempotent COMMIT and ABORT semantics.
- Validate quiescence acquisition, timeout, rollback, restore failure and permanent FAULTED behavior.
- Determine whether the implementation truly preserves old slot contents on power loss; current PR #4 explicitly says it does not guarantee atomic preservation.
- Audit ZIP bomb limits, duplicate ZIP paths, symlink/path traversal, encrypted entries, JSON type validation, file-size checks before parsing, WAV chunk bounds and packer/uploader consistency.
- Verify the real Dinghy flash geometry/linker map before any adapter design. Historical `0x97000..0xB6FFF` map is explicitly unapproved and must not be used as fact.

### D. Sample page/cache and audio architecture
- Audit page descriptor arithmetic, PCM16 alignment, CRC coverage and page identity.
- Define gaps in directory/parser format and versioning.
- No cache or concurrency behavior is implemented yet: identify safe next architecture with fixed buffers, active voice pinning, publication protocol and prefetch outside ISR.
- Check underrun behavior and loop-boundary prefetch.
- Do not infer stereo pair semantics from two active sample slots; mark hypotheses and propose required source/measurement evidence.

### E. S-760 fidelity and object graph
- Verify Volume → Performance → Patch → Partial → Sample hierarchy against original CD-ROM structures.
- Validate all parser offsets/counts, FAT chains and sample references from the ISO.
- Keep the 562-sample CD-ROM inventory distinct from the separate 647-sample L-Series manifest.
- Review sample rate-code mapping, de-emphasis, loop semantics, stereo pair assumptions, TVF/TVA/LFO and multi-partial routing; mark each confirmed/partial/hypothesis/open.
- Check the malformed base64 browser graph asset; require deterministic regeneration from the ISO and hashes, not manual byte patching.

### F. Browser/MIDI/iOS
- Verify the browser AudioBuffer renderer is a test harness and not incorrectly described as firmware-equivalent.
- Verify 27 keys are always musical input.
- Check port discovery, input/output routing, channel filtering, echo prevention and CC observation.
- No V16 control labels/mappings without raw physical capture.
- iOS Chrome/Safari WebMIDI/SysEx and native CoreMIDI fallback must be explicitly tested; host unit tests are not device evidence.

### G. Governance/licensing
- No merges, flashes, deployment, hardware changes, destructive writes or licence changes.
- Original sample payloads must remain uncommitted pending rights review.
- Dinghy storage/backup helper was identified in prior source review as GPL-3.0-only; verify the exact files and provenance. Do not copy or link them without a user-approved licensing decision.
- Distinguish the clean-room S7 protocol from any GPL helper.

## Evidence standards
For every finding state:
- ID, severity (Critical/High/Medium/Low/Info);
- exact file path and line range, branch and SHA;
- reproducible explanation and concrete failure mode;
- whether it is a regression, prior finding, new finding or accepted limitation;
- exact test/command and result;
- whether evidence is host-only, target compile/link, simulator, or physical hardware.

Separate the following evidence levels:
1. Static source inspection.
2. Host unit/integration tests.
3. Host sanitizer tests.
4. Isolated target compile/link probe.
5. Complete Dinghy target firmware build and map.
6. Target runtime/benchmarks.
7. Physical FM-1 tests.

Known current evidence:
- Host run `51307991101`, commit `15b7dacc13cc08341cbea5ebb7d94c29d2185833`: PASS.
- Isolated PI32v2 probe `51307903953`: PASS for PCM + sample-page validator only.
- Neither run proves a complete firmware image or physical hardware readiness.

## Required output
1. Executive verdict: PASS / CONDITIONAL PASS / HOLD / FAIL, with precise scope.
2. Previous Gemini findings matrix: fixed / partial / open / regressed / not reproducible.
3. Claude-claim verification matrix, with author attribution evidence; if unavailable, state that explicitly.
4. ChatGPT changes since previous audit matrix, each exact SHA/diff/test verified.
5. PR-by-PR findings (#2–#10) with stale/stacked/base/head analysis.
6. Severity-ranked findings with exact file/line evidence.
7. CI and test evidence matrix with exact commit SHAs.
8. Licensing and provenance findings.
9. Hardware/target blockers.
10. Ordered remediation plan.

Do not modify code or PRs. Return an independent audit report only. Be explicit where evidence is unavailable. Never convert an unverified claim into a fact.

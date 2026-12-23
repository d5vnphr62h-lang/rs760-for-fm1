# Claude handoff — Roland S-760 × M-VAVE FM-1
**Snapshot:** 2026-12-23  
**Project repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Active PR:** [#10 — S-760 audit remediation](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/10)  
**Current PR head (retrieved live):** `092e9d018ab2b6ecdf73a5fe2ed0a52691b4ba12`  
**Base:** `work/s760-fm1-platform-p0-p1-patch` @ `a75571b9c083c7ef785311833a3b95babd76077d`  
**State:** Draft / Open / Unmerged. Keep it that way unless the owner explicitly instructs otherwise.

## 1. Instructions to Claude

You are joining as an implementation and verification worker on the Roland S-760 × FM-1 project. The owner is the final decision-maker.

Start by reading, in this order:
1. This handoff.
2. [Project handoff](ROLAND_S760_PROJECT_HANDOFF_2026-12-23.md).
3. [Independent audit assignment](GEMINI_INDEPENDENT_AUDIT_ASSIGNMENT_2026-12-23.md).
4. PR #10 and its exact current diff.
5. The exact source files and tests named in the audit findings below.

Do not assume the previous summaries are proof. Re-open the repository at the exact SHAs and verify source, tests, and CI.

### Hard governance constraints
- Do not merge any PR or change PR state.
- Do not flash firmware, deploy, or perform physical hardware modifications.
- Do not overwrite or delete user data or sample assets.
- Do not change licences, copy GPL-only helpers into the project, or commit extracted sample payloads without explicit owner approval.
- Do not make changes to `main`; use the existing remediation branch unless the owner approves another branch.
- Do not claim a test passed unless you ran it and record the exact commit SHA, command, environment, and result.
- Keep this project separate from `moog55` and `fm1une`.
- All 27 FM-1 physical keys remain musical Note On/Off inputs. Do not repurpose them for navigation.
- Do not invent stock FM-1 V16 button/encoder/CC mappings. Require raw hardware captures.

You may inspect, test, document, and propose changes. Make narrow, reviewable commits on the remediation branch when a fix is justified. Report each commit SHA. Stop before any action requiring owner approval.

## 2. Current repository and PR state

The writable repository is `d5vnphr62h-lang/rs760-for-fm1`; it is public and the connected account has push permission. It is the only project repository found under the owner's connected account.

PR #10:
- URL: https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/10
- Branch: `work/s760-audit-remediation-2026-12-23`
- Current head reported by GitHub at handoff creation: `092e9d018ab2b6ecdf73a5fe2ed0a52691b4ba12`
- Base branch: `work/s760-fm1-platform-p0-p1-patch`
- Base SHA: `a75571b9c083c7ef785311833a3b95babd76077d`
- State: Draft, Open, not merged.
- GitHub metadata reported 41 commits and 18 changed files at the time checked.

Important: an earlier handoff listed PR #10 head `323efa9f3b3ebcda7164000806e90c1426fa07ba`; that value is stale. Use the live head above and re-fetch before doing work.

Related PRs #2–#9 are documented in the project handoff. Their descriptions are leads, not verified audit conclusions. Inspect exact current heads, diffs, review threads, and workflow runs before relying on them.

## 3. Independent Gemini audit — governing assessment

The owner supplied an independent Gemini audit dated 2026-12-23 15:16 CET. Gemini explicitly had no GitHub/git/CI/shell/filesystem access and relied on supplied handoff material and the P0 checklist. It made no repository or hardware changes. Treat its conclusions as a risk assessment and verification backlog, not as line-level source verification.

**Overall verdict: HOLD** for:
- merging PRs #2–#10;
- firmware flashing or deployment;
- hardware modifications;
- claiming Dinghy 0.6.1 target readiness;
- claiming flash-write safety.

The following evidence boundaries are material:
- Host CI and an isolated PI32v2 compile/link probe passed only for their stated limited scope.
- Neither proves a complete Dinghy firmware image, linker/RAM budget, ISR timing, DMA quiescence, or hardware readiness.
- PR #10's host CI run `51307991101` is on `15b7dacc13cc08341cbea5ebb7d94c29d2185833`, not the live PR head. Exact-head CI must be established.
- The active-voice/release-tail counter is absent. Earlier code/context indicated `s760_voices_silent()` returned 1 unconditionally; verify this against the live source before relying on the claim.
- The flash gate fails closed while PCM playback is enabled, with silent-build mode restricted to tests; this is not a replacement for real voice accounting.
- S7 end-to-end behavior across PRs #4–#7 and the raw PR #10 diff had not been independently checked by Gemini.
- All P0 checklist items p0-1 through p0-8 were marked unchecked.

## 4. Gemini finding register — preserve and verify

### Python sample packer
- **SP-01 / PY-01 — OPEN:** `int()` coercion occurs before strict type validation in `build_slot_image()`.
- **SP-02 / PY-02 — OPEN:** conversion exceptions are not normalized to `PackError`.
- **SP-03 / PY-03 — OPEN:** `sample_index` lacks an exact `type(x) is int` check in `build_slot_image()`.
- **SP-04 / PY-04 — OPEN:** `store_magic` lacks a standalone uint32 validation in `build_slot_image()`.

Relevant file lead: `tools/s760_sample_pack.py`. Re-check exact current file and historical blob `7790cf78f3fc4fa707d47007f0f4fd0562990aa1`.

### Python S7 uploader
- **UP-01 — PARTIAL / unverified current head:** `exchange()` reportedly rejects strict `reply_slot != slot`, including `0x7F`. Historical lead: PR #7 head `579a0cae72295664e81310f2a8eab8ab44285a38`, file `tools/s760_s7_upload.py`, blob `4343e3a0acd54b41aa730c31def0df1b5014f1e3`.
- **UP-02 — OPEN:** non-retryable NAK path skips accepted-offset checks.
- **UP-03 — OPEN:** missing attempt-ID / command correlation across retries and ABORT.

### C/Python parity
- **PAR-01..PAR-05 — OPEN:** parity gaps between C `record_valid()` and Python packer; missing Python-to-C round-trip coverage.
- Historical blob leads: `1cb302f7ffb7478e66da689eb4a3dcfa022c63dd`, `b2e6a6e799d16ff737d93af43b7916b53658aa41`, `c127da46a0aa7e560b4ddee4cc125f4fe888446d`, `4ce392d3f6913d2669720c22411dd0400b0801ab`.

For every finding, record exact current path, line(s), head SHA, whether reproduced, a regression test, and disposition: fixed / partial / open / regressed / not reproducible. Do not silently drop findings.

## 5. Severity-ranked system findings

- **AUD-01 — High:** active voice/release-tail counter absent; storage eligibility semantics incomplete.
- **AUD-02 — High:** S7 COMMIT power-loss risk; flash map unverified. Historical range `0x97000..0xB6FFF` is not approved.
- **AUD-03 — Medium:** Dinghy wrapper only has a static contract test; full SDK build, linker map, ISR/DMA guards unproven.
- **AUD-04 — Medium:** sample-page validator lacks parser/cache/voice pinning/eviction/atomic publication; 512-frame page size is unmeasured.
- **AUD-05 — Medium:** SP-01..04, UP-02/03 and C/Python round-trip remain unverified.
- **AUD-06 — Medium:** CI run SHA mismatch with current PR #10 head.
- **AUD-07 — Low:** malformed browser graph base64 asset; regenerate deterministically from the ISO, never byte-patch manually.
- **AUD-08 — Info:** no Claude attribution proven in the retrieved PR records; keep the 562-sample CDROM2 inventory and separate 647-sample L-Series manifest distinct.

## 6. P0 target/hardware blockers

All eight checklist items remain unchecked until source evidence is collected:
1. Pin exact firmware basis and commit.
2. Confirm platform API headers and symbols.
3. Confirm CPU clock and SPI-NOR sector geometry.
4. Confirm linker script and usable RAM window.
5. Confirm audio DMA format, sample rate and block size.
6. Confirm flash/interrupt policy and safe quiescence.
7. Confirm button/encoder/MIDI masks.
8. Establish a `-Wall -Wextra -Werror` dry-run baseline.

Required before any flash test:
- Full Dinghy 0.6.1 build pinned to `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`.
- Verify unique ownership/definitions of `app_main()` and `app_audio()`.
- Complete firmware ELF and linker map; RAM/stack budget.
- Worst-case ISR/audio callback timing and DMA interaction evidence.
- Owner sign-off on p0-1 through p0-8.
- No flashing is authorized by this handoff.

## 7. PR #10 implementation boundary

The PR description currently claims:
- unscoped `s760_pcm_note_off(note)` removed; channel-scoped Note Off retained;
- flash-save eligibility fails closed by default when PCM playback is enabled; explicit silent-build opt-out is test-only;
- PCM core no longer depends on libc `memset`;
- shared MIDI drain and guarded LCD-idle service; dirty flag retained when MIDI arrives during draw;
- `firmware/fm1/s760_dinghy_entry.c` defines `LCD_IDLE` before external platform include and includes app after platform declarations;
- bounded mono PCM16 sample-page metadata validator with overflow, loop, exact length and CRC-32 checks;
- pinned PI32v2 compiler workflow and isolated target link probe.

Files/tests to inspect:
- `firmware/common/s760_pcm.[ch]`
- `firmware/fm1/s760_fm1_app.c`
- `firmware/fm1/s760_dinghy_entry.c`
- `tests/test_s760_dinghy_entry.py`
- `firmware/common/s760_sample_page.[ch]`
- `tests/s760_sample_page_test.c`
- workflow files and portability/build documentation.

Sample-page validator scope is limited. It does **not** implement binary directory/manifest parsing, backend I/O, cache, active-voice pinning, eviction, producer/consumer synchronization, atomic publication, prefetch, or underrun policy. The 512-frame page size is provisional.

Known CI leads:
- Host CI run `51307991101`, commit `15b7dacc13cc08341cbea5ebb7d94c29d2185833`: reported PASS for strict C99, sample page tests, Dinghy static contract, benchmark, ASan/UBSan.
- PI32v2 isolated probe `51307903953`: reported PASS for PCM + sample-page translation units and absence of forbidden 64-bit divide/modulo helpers.
- Neither is a full Dinghy image or hardware qualification. Fetch current workflow runs for the live PR head.

## 8. S7 protocol audit

Verify PR #4–#7 from exact current heads and raw source/diffs:
- state machine, 16 KiB staging, sequence/offset checks, CRC and retry behavior;
- BEGIN/DATA/COMMIT sequence bounds;
- storage-quiescence acquire/restore lifecycle and FAULTED latch;
- S7PG v1 raw 24.8 alignment;
- ZIP/JSON bounds, duplicate/encryption/type validation;
- ACK field consistency and canonical 7-bit/CRC16 validation;
- ABORT slot identity, stale-session protection and completed-COMMIT retry cache;
- lost-BEGIN/DATA-ACK recovery;
- PR #7 512 MiB compressed ZIP pre-parse limit;
- COMMIT retry only for temporary `ERR_NOT_SILENT` when accepted-offset fields match.

Known limitations in the earlier protocol description: no real flash adapter, no audio silence integration, no physical MIDI receive-path integration, no inactivity timer, no target build or hardware validation. Power loss during COMMIT may invalidate the selected slot. Manufacturer ID `0x7D` is a development/non-commercial placeholder, not a production identity.

## 9. Project architecture and sample provenance

Preserve the Roland hierarchy: **Volume → Performance → Patch → Partial → Sample**.

A Partial may contain up to four mono samples or two stereo pairs, but stereo-pair semantics remain unverified. The long-term target is a standalone sampler; browser/phone is for library management/import, not required real-time audio hosting. No allocation, filesystem/card I/O, blocking locks, USB waits, decompression or display work in the audio callback.

Sample provenance:
- `CDROM2.iso` SHA-256: `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`.
- ISO inventory: 10 Volumes, 10 Performances, 93 Patches, 376 Partials, 562 Samples.
- 562 WAV records; 55,553,192 PCM bytes; 614 Partial→Sample refs; no unresolved/out-of-range refs; zero FAT-chain errors.
- Separate L-Series manifest: 647 mono WAV / 55,857,472 bytes. Never merge inventories without provenance mapping.
- 17 Partials with two active pairs are stereo candidates only.
- Do not commit extracted sample payloads until redistribution rights are established.
- Regenerate malformed browser graph base64 deterministically from the source ISO.

## 10. Recommended execution sequence

1. Re-fetch PR #10 metadata, exact diff and all changed files; pin current head/base SHAs.
2. Fetch exact-head CI and workflow logs; resolve AUD-06 before making validation claims.
3. Inspect and reproduce SP-01..04, UP-01..03 and PAR-01..05; add focused negative and cross-language round-trip tests.
4. Implement real active-voice and release-tail accounting, with tests for Note On/Off, sustain/release tails, channel ownership and transitions. Keep storage fail-closed until a real quiescence proof exists.
5. Audit S7 protocol across C and Python and add wire-level fixtures; specifically test lost ACK, retry correlation, NAK offsets, ABORT and COMMIT power-loss behavior.
6. Define sample directory/parser and cache ownership only after format and memory budgets are evidence-based; publish pages outside ISR/audio callback.
7. Perform non-flashing Route A/B Dinghy build trials; collect ELF/map/symbol/disassembly and resource measurements.
8. Resolve licence provenance only as a documented decision request; do not change licence or copy restricted helper.
9. Update the finding matrix and this handoff with exact commit/test evidence.

## 11. Required output from Claude

Provide a concise but inspectable report containing:
- exact repository, branch, PR, base/head SHA;
- files and line references for each finding;
- finding status (fixed / partial / open / regressed / not reproducible);
- exact commands, environment and test outputs;
- CI run IDs tied to the exact candidate SHA;
- separate evidence grades: host tests, isolated target compile/link, full target image, hardware runtime;
- remaining blockers and recommended next patch order;
- commit SHAs for any changes made.

Do not describe Gemini's report as source-verified. Do not claim authorship for work without GitHub evidence. Do not mark the project ready for merge, flash, or deployment while any required gate remains open.

# Roland S-760 × M-VAVE FM-1 — project handoff
**Snapshot:** 2026-12-23  
**Writable project repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Active remediation PR:** [#10](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/10)  
**No merge, flash, deployment, destructive write, or licence change is authorized by this document.**

## 1. Scope and repository inventory

This handoff covers the Roland S-760 × M-VAVE FM-1 project only.

| Repository | Relationship | Access/status |
|---|---|---|
| `d5vnphr62h-lang/rs760-for-fm1` | Main project repository: firmware, portable C core, S7 protocol, packer, browser Alpha, docs and CI | Writable; this is the only project repository found under the user's connected GitHub account |
| `Sound-Research/Roland-S-760` | External Roland S-760 reference/research repository | Read-only to connected account; treat as reference only, not as a project fork |
| `RealTimeAudioLab/RTAL-EAI-017-SoundSampler761` | Separate external sampler project; relationship to this FM-1 project is not established | Read-only; do not assume it is part of this project |

A repository search for `rs760` under the connected account returned only `d5vnphr62h-lang/rs760-for-fm1`. Do not mix in `moog55` or `fm1une`; they are separate projects.

## 2. Governance and architecture decisions

- The user is project owner/head developer and makes final decisions.
- No merge to `main`, no firmware flashing, no physical hardware modification, no deployment, no destructive overwrite, and no licence change without explicit user approval.
- Keep original sample payloads out of Git until redistribution rights are established.
- Preserve the Roland hierarchy: Volume → Performance → Patch → Partial → Sample.
- A Partial may contain up to four mono samples or two stereo pairs, but exact stereo-pair semantics remain unverified.
- All 27 FM-1 keys remain musical Note On/Off inputs; do not repurpose keys for navigation.
- Long-term target: standalone S-760-style sampler; browser/phone is library management/import tooling, not a required real-time audio host.
- No filesystem/card I/O, allocation, blocking locks, USB waits, or display work in the audio callback.
- Internal flash, host transfer and any future M-Card are distinct storage backends. M-Card is optional and requires separate hardware/licensing/signal-integrity review.

## 3. Pull-request map

All PRs below are in `d5vnphr62h-lang/rs760-for-fm1`; they remain Draft/Open/unmerged in the latest retrieved GitHub state.

| PR | Purpose | Current interpretation |
|---|---|---|
| #2 | PCM lifecycle, pitch overflow, key state, host benchmark, portability baseline | Main P1/platform branch and baseline for the firmware slice; not target/hardware-ready |
| #3 | NULL-render contract and host CI | Superseded historical checkpoint; do not merge separately |
| #4 | Clean-room S7 SysEx v1 protocol and host uploader | Portable protocol/uploader; no flash adapter or physical transfer |
| #5 | S7 sequence bounds, quiescence lifecycle, archive/metadata hardening | Stacked on #4; host validation only |
| #6 | S7 ABORT/slot/recovery validation | Stacked on #5; host fixture only, no physical flash evidence |
| #7 | S7 recovery/input-bound follow-up | Stacked read-only audit remediation; PR description claims R7-01 and R7-02 addressed, current-head CI evidence is listed in its PR body |
| #8 | Standalone browser Alpha 0.1 | UI and local WAV audition harness; not a faithful S-760 reconstruction and not physical FM-1 control |
| #9 | FM-1 MIDI auto-discovery and CC learning | Browser MIDI discovery/learning; no verified V16 control semantics and no iOS WebMIDI support claim |
| #10 | Ownership/storage safety gates and portability remediation | Current active remediation PR, Draft/Open, based on PR #2 base |

### PR #10 exact checkpoint

- Branch: `work/s760-audit-remediation-2026-12-23`
- Latest known head: `323efa9f3b3ebcda7164000806e90c1426fa07ba`
- Base branch: `work/s760-fm1-platform-p0-p1-patch`
- Base SHA: `a75571b9c083c7ef785311833a3b95babd76077d`
- PR: https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/10
- State: Draft/Open; not merged.

## 4. Work since the earlier platform/PCM checkpoint

### 4.1 Firmware ownership and safety
- Removed unscoped `s760_pcm_note_off(note)`; callers use channel-scoped Note Off.
- Flash-save gate now fails closed by default when PCM playback is enabled. Explicit silent-build mode is test-only; the real active-voice/release-tail counter is not implemented.
- Removed PCM-core libc `memset` dependency with bounded zeroing helper.
- Shared MIDI drain between main loop and guarded LCD-idle path.
- MIDI arriving during draw preserves the dirty flag for a subsequent redraw.

### 4.2 Dinghy wrapper
- Added `firmware/fm1/s760_dinghy_entry.c`.
- Defines `LCD_IDLE` before including the external platform source.
- Includes the S-760 app after platform declarations.
- LCD idle hook only drains MIDI while the app draw guard is active.
- Does not vendor Dinghy source.
- Added static contract test `tests/test_s760_dinghy_entry.py`.

**Evidence boundary:** static wrapper contract only. Full Dinghy 0.6.1 SDK/platform build, linker map, RAM/stack audit, real DMA interaction and hardware stress remain unverified.

### 4.3 Sample page validator
Added:
- `firmware/common/s760_sample_page.h`
- `firmware/common/s760_sample_page.c`
- `tests/s760_sample_page_test.c`

It validates bounded mono PCM16 pages (512 frames / 1,024 bytes maximum), metadata and loop bounds, overflow-safe page offsets, final short pages, exact page identity/length and IEEE CRC-32.

**Not implemented:** binary directory/manifest parser, storage backend I/O, cache, active-voice pinning, eviction, producer/consumer synchronization, atomic publication, prefetch or underrun policy. The 512-frame page size is provisional, not hardware-measured.

### 4.4 Latest validation
- Host CI run [51307991101](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51307991101), commit `15b7dacc13cc08341cbea5ebb7d94c29d2185833`: PASS. Strict C99, sample page tests, Dinghy wrapper static contract, benchmark and ASan/UBSan.
- PI32v2 isolated probe [51307903953](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51307903953): PASS. Production PCM and sample-page translation units compile/link with pinned PI32v2 LLVM toolchain; forbidden 64-bit divide/modulo helpers absent.
- PI32v2 probe is not a full Dinghy firmware image and does not establish RAM budget, ISR timing or hardware readiness.

## 5. Existing S7 protocol claims that need independent verification

PR #4 describes a clean-room S7 SysEx v1 state machine, 16 KiB staging, sequence/offset checks, CRC validation, retry handling and slot-only write callback. It explicitly excludes the real flash adapter, audio silence integration, MIDI receive-path integration, inactivity timer, target build and hardware validation. Power loss during COMMIT may invalidate the selected slot. Manufacturer ID 0x7D is a development/non-commercial placeholder.

PR #5 describes:
- BEGIN/DATA/COMMIT sequence upper-bound correction;
- explicit storage-quiescence acquire/restore lifecycle and FAULTED latch;
- S7PG v1 raw 24.8 validation alignment;
- ZIP/JSON bounds and duplicate/encryption/type validation;
- ACK field consistency;
- canonical 7-bit/CRC16 validation;
- stricter ABORT behavior and lost-BEGIN/DATA-ACK recovery.

PR #6 describes ABORT slot identity, precise error statuses, stale-session protection and completed-COMMIT retry cache behavior. Its stated independent review is explicitly limited to host fixture behavior.

PR #7 describes:
- rejecting compressed ZIP files above 512 MiB before central-directory parsing;
- retrying COMMIT only for temporary `ERR_NOT_SILENT` when both accepted-offset fields match;
- current-head host CI pass on its stated SHA.

These are PR-description assertions, not a substitute for re-reading the exact source, diffs, tests, and CI artifacts. The auditor must verify each assertion against the current PR head and relevant base.

## 6. Browser Alpha and MIDI limitations
- PR #8 is a local browser audition harness with six S-760-oriented pages, 27 virtual keys and local WAV import. Its own description says it is not yet a faithful S-760 reconstruction: no verified SMT/TVF/TVA/LFO or complete Roland object semantics.
- PR #9 discovers Web MIDI ports and learns observed CC values; it does not infer control semantics. Exact stock FM-1 V16 mappings require raw physical captures.
- iOS Chrome/Safari WebMIDI/SysEx remains unverified/unsupported in the described path. Native CoreMIDI fallback is not complete.
- Do not claim physical FM-1 MIDI control, upload or firmware integration based solely on browser host tests.

## 7. Original CD-ROM evidence and sample data
- Research image: `CDROM2.iso`, SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`.
- Inventory from the ISO: 10 Volumes, 10 Performances, 93 Patches, 376 Partials, 562 Samples.
- 562 WAV records; 55,553,192 PCM bytes; 614 Partial→Sample references; no unresolved/out-of-range references; zero FAT-chain errors.
- A separate L-Series manifest lists 647 mono WAV files / 55,857,472 bytes. Do not merge this inventory with the ISO inventory without a provenance mapping.
- 17 Partials with two active pairs are only stereo candidates; do not declare their exact semantics confirmed.
- Extracted sample payloads are not committed pending redistribution/licensing review.
- Existing browser graph base64 asset was previously found malformed (length 13,475 vs expected 13,476). It must be regenerated deterministically from the ISO, not manually patched.

## 8. Outstanding audit work — priority order
1. Validate wrapper against the exact pinned Dinghy 0.6.1 source and a complete supported SDK build; confirm app symbol ownership and include context.
2. Obtain final target linker map, memory/stack budget, callback placement and measured worst-case ISR/audio timing.
3. Replace placeholder voice-silence logic with real active-voice and release-tail ownership; only then revisit storage write eligibility.
4. Audit S7 protocol state machine end-to-end across C, Python uploader, packer, host tests and exact wire bytes. Verify all PR #4–#7 assertions.
5. Define and test sample directory format/parser, then cache ownership/pinning/eviction and safe page publication. No audio callback I/O.
6. Implement and test stereo SMT and multi-partial/Part routing against original S-760 evidence; distinguish verified semantics from hypotheses.
7. Decide whether GPL-3.0-only Dinghy backup helper can be used; do not copy/link until explicit licence decision. Assess clean-room offline restore alternative.
8. Verify iOS WebMIDI/SysEx and native CoreMIDI path, including real device traces.
9. Obtain raw stock V16 panel captures for encoders/buttons/MASTER/presets. No invented mappings.
10. Regenerate and verify the CD-ROM graph asset deterministically from the ISO.
11. Inspect HTML claims against source and evidence; remove or qualify any statement that is not proven. The user specifically warned that some HTML claims are not established.

## 9. Attribution and prior Gemini baseline — important caveat
The connected GitHub records retrieved for PRs #2–#10 show the repository account `d5vnphr62h-lang` as author of visible PR discussion comments; no Claude-authored PR review/comment was identified in the retrieved timelines. The current conversation context also does not contain an actual Gemini-authored Roland S-760 audit report. An older December 20 hardware/firmware audit checkpoint is referenced in conversation history (branch `work/s760-fm1-hardware-firmware-slice`, commit `616d442ac5a46bdd085c9864ba2b254d1ec22597`), but its complete report and precise finding list are not present in the retrieved source set.

Therefore:
- Do not attribute PR text or implementation to Claude unless an author/source artifact confirms that attribution.
- Do not pretend to know Gemini's previous exact findings. Ask the user for the missing Gemini report only if it cannot be located in the repo/history.
- Start the new audit by locating the previous Gemini audit, identifying its exact baseline SHA, and computing the full change set from that baseline to each relevant current PR head.
- Treat all claims in this handoff as leads to verify, not as audit conclusions.

## 10. Required final report
Provide:
- exact repos, branches, base/head SHAs and PR states;
- file-by-file findings with severity and line references;
- each previous finding marked fixed / partially fixed / open / regressed / not reproducible;
- independent review of Claude-attributed claims, with attribution evidence;
- host CI versus target compile/link versus hardware evidence separated;
- exact commands and reproducible test results;
- blockers and recommended patch order;
- no code changes unless the user separately authorizes remediation.

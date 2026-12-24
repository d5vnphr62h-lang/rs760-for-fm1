# Roland S-760 × FM-1 — project status and handover

**Snapshot date:** 24 December 2026  
**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Status:** Documentation snapshot only. No product code or firmware changed.

## Project identity and separation

This repository is the Roland S-760 × FM-1 project. Keep it separate from FM Tune/FM1UNE and Moog Modeler 55. The goal is a sampler architecture, not a generic WAV player.

Required hierarchy: **Volume → Performance → Patch → Partial → Sample**.

- A Partial uses SMT with up to 4 mono samples or 2 stereo pairs.
- The complete original CD-ROM sample bank (562 samples, approximately 55.55 MB PCM/WAV payload) is a distinct inventory from the 647-file L-Series inventory.
- Preserve the original bank in the webplayer using lazy loading and a bounded decoded-audio cache; do not decode the full bank into memory at once.
- External host/library storage is required because FM-1 internal storage is limited. Upload selected content into internal sample slots; retain a small built-in/fallback set in firmware.
- Internal sample-slot and flash constraints must be respected. No SD-card dependency.

## Current repository / PR snapshot

Open PRs were read from GitHub on 24 December 2026:

| PR | Scope | State |
|---|---|---|
| #12 | Project status / handover documentation | Draft, open |
| #10 | Audit remediation: ownership and storage safety gates | Draft, open |
| #9 | FM-1 MIDI auto-discovery and CC learning | Draft, open; GitHub reports not mergeable |
| #8 | Standalone S-760 virtual instrument Alpha 0.1 | Draft, open |
| #2 | PCM lifecycle, null-render and host benchmark work | Draft, open |

Only PRs #12, #10, #9, #8 and #2 were confirmed open in the current repository listing. Earlier PR numbers are not included here as open work.

PR #10 head: `cb0f27fe9497e9246f39cf7c4cbc69c5ea264789`.  
PR #8 head: `a7d45269f72fc1059a71a71848ce2eaf7c60d8a2`.  
PR #2 head: `a75571b9c083c7ef785311833a3b95babd76077d`.

These are independent PR states, not proof that the full stack is integrated or hardware-validated. PR #9's non-mergeable status requires investigation before any merge consideration.

## Known technical baseline

- Alpha work includes browser-side sample decode / voice lifecycle tests and a Pages workflow entrypoint.
- S7 SysEx transfer and host uploader are developed on isolated work branches; keep protocol transport separate from sampler hierarchy and audio rendering.
- Storage ownership, abort/recovery, sequence bounds, and quiescence remain explicit audit gates.
- Hardware validation and firmware flash are separate from host CI. No hardware pass is claimed by this document.

## Owner constraints / change control

- Do not merge PRs without explicit owner approval.
- Do not flash FM-1 firmware.
- Do not overwrite existing files or change licenses without permission.
- Keep the 562-sample CD-ROM inventory separate from the 647-sample L-Series inventory.
- Do not allow Dinghy/firmware investigations to displace CD-ROM sample-library and webplayer work.
- Preserve the Volume → Performance → Patch → Partial → Sample hierarchy.
- No unsupported claim of complete S-760 emulation or hardware interoperability.

## Next work

1. Continue the CD-ROM sample-library webplayer path: verify the source inventory, metadata and hierarchy mapping.
2. Implement/validate lazy loading and bounded cache behaviour with memory accounting; preserve original samples.
3. Continue Alpha browser voice lifecycle and sample-selection validation.
4. Review PR #10 ownership/storage gates and PR #9 MIDI auto-learning independently; resolve mergeability and CI evidence before considering any integration.
5. Keep host tests, firmware build evidence and physical FM-1 validation clearly separated.

**This file is a dated snapshot, not an instruction to merge any PR.**

# Roland S-760 × FM-1

A sampler-focused project exploring a Roland S-760-style instrument for the M-VAVE FM-1 control surface. This is **not** a generic WAV player.

## Core instrument model

Preserve the original hierarchy:

**Volume → Performance → Patch → Partial → Sample**

A Partial uses SMT-style sample structure: up to four mono samples or two stereo pairs. Keep sample selection, layering, key/velocity zones and playback behaviour within this hierarchy rather than flattening the instrument into a file browser.

## Sample-library architecture

- Preserve the original CD-ROM inventory of **562 samples** (approximately 55.55 MB PCM/WAV payload).
- Keep it distinct from the separate **647-file L-Series inventory**.
- Retain the full original bank in the webplayer using lazy loading and a bounded decoded-audio cache; do not decode the entire bank into memory at once.
- Use phone/external host storage for the library and upload selected material into the FM-1's limited internal sample slots.
- Firmware should retain only a small built-in/fallback set where required. No SD-card dependency is assumed.

## Project boundaries

- This repository is separate from FM Tune/FM1UNE and Moog Modeler 55.
- SysEx transport and host uploader work must remain separate from sampler hierarchy, sample selection and audio rendering.
- Do not claim complete S-760 emulation or physical FM-1 interoperability without evidence from the relevant hardware tests.
- No firmware flashing, PR merging, file overwrites or license changes without the owner's explicit approval.

## Current status

The work is split across open Draft PRs for the standalone virtual instrument, MIDI auto-discovery, storage/ownership safety and related validation. Host CI and static review do not prove physical-device behaviour.

See [Project status and handover — 24 December 2026](docs/PROJECT_STATUS_2026-12-24.md) for the current PR inventory, technical baseline, owner constraints and next steps.

## Validation language

Always distinguish:
- host tests and CI;
- static source/documentation review;
- target firmware build;
- physical FM-1 validation.

Never report one evidence class as proof of another.

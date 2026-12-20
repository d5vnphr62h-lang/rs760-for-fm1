# Roland S-760 for FM-1

Research and development repository for inspecting Roland S-7xx sampler media, preserving S-760 sound-disk structure, extracting sample assets where permitted, and preparing a documented sample-engine integration path for the M-VAVE FM-1.

## Scope

This repository is exclusively for the Roland S-760 / S-7xx sampler project. It is not the Modular Synth Emulator, Moog55, or FM Tune project.

## Current evidence

The initial intake includes a 720 KiB raw disk image, `waves760.sdk`, identified by its embedded header as an `S770 MR25A` / `S-760 Sound Disk Ver. 2.23`. Its SHA-256 and the accompanying historical documentation are recorded in `docs/collection-inventory.md`.

The supplied documentation describes a conversion of an S-550 patch/tone collection into S-760 partial/sample terminology and states that the S-760 Volume contains the waveforms. This is a source claim; the complete on-disk hierarchy has not yet been decoded or independently validated.

## Principles

- Preserve original disk images unchanged and record checksums.
- Keep source provenance and redistribution permissions attached to every collection.
- Distinguish verified disk metadata, source-document claims, and inferred structure.
- Preserve Volume → Performance → Patch → Partial → Sample relationships wherever the format permits.
- Do not redistribute sample binaries unless their permissions explicitly allow it.
- Do not change the repository licence without explicit approval.

## Status

Initial source intake and raw-image inspection are documented. A complete MR25A filesystem parser, sample extraction, patch reconstruction, and FM-1 playback integration are not yet implemented.

# Roland S-760 for FM-1

A Roland S-760-inspired instrument and sampler architecture adapted to the M-VAVE FM-1.

## Project purpose

Recreate the **Roland S-760 as a complete modular sampler instrument**, not merely as a WAV player. The implementation is organized around the S-760's Volume → Performance → Patch → Partial → Sample hierarchy, with its sample-mix behavior, TVF/TVA/LFO synthesis functions, key zones, multitimbral MIDI routing, controller response, output/EQ structure, storage model and operating modes.

The sound libraries and extracted WAV files are source material for the Sample layer. They are not the product architecture or the project's primary goal.

## Primary technical reference

- Roland S-760 Owner's Manual (Basic and Advanced Operation): https://static.roland.com/assets/media/pdf/S-760_OM.pdf
- Roland S-760 Technical Specifications: https://support.roland.com/hc/en-us/articles/201947519-S-760-Technical-Specifications
- Roland S-760 Supplemental Manual (SN29): https://llamamusic.com/s50s550/Roland_S-760_Supplemental_Manual.pdf
- The Roland S-760 Demystified (SN42): https://www.sgroup.ca/archive/docs/S760_Demystified.pdf

See [the reference architecture and project definition](docs/roland-s760-reference-architecture.md) for the documented modules, signal/control flow, implementation phases and acceptance criteria.

## Alpha 0.1 — standalone browser instrument

The first webplayer milestone is a standalone browser test instrument with an FM-1-inspired visual surface. It does **not** require a physical FM-1 or use physical MIDI, USB, BLE, firmware or flash storage. It imports a user-selected WAV locally, exposes 27 musical virtual keys (MIDI 60–86), and provides a four-voice sample-audition path using the browser Web Audio API.

- Open the [webplayer](web/) when serving this repository over HTTP or HTTPS.
- Read the [Alpha 0.1 scope and limitations](docs/alpha-0.1-browser-prototype.md).
- Run browser-engine host tests with `npm run test:web`.

This is a browser audition prototype, not yet a faithful S-760 disk-image decoder or complete Roland instrument reconstruction. The current disk image has not yet yielded an independently verified and auditioned sample. Alpha 0.1 therefore uses a WAV selected by the tester.

## Project scope

This repository is exclusively for the Roland S-760 / S-7xx sampler project. It is not the Modular Synth Emulator, Moog55, or FM Tune project.

## Engineering principles

- Preserve the Roland object hierarchy and module boundaries.
- Build and test the engine before expanding sample-library coverage.
- Keep Sample, Partial, Patch, Performance and Volume as distinct data types.
- Separate verified Roland behavior from project interpretations and unverified hardware assumptions.
- Preserve source provenance and redistribution permissions.
- Do not redistribute sample binaries unless their permissions explicitly allow it.
- Do not change the repository license or flash hardware without explicit approval.

## Current status

The initial S-760 disk and L-Series extraction have been inspected and documented. A reference-architecture specification and host-tested PCM core are available on development branches. The standalone browser Alpha 0.1 is being built as the first audible virtual-instrument test path. Full S-760 object decoding, synthesis functions, faithful disk import and FM-1 integration remain later work.

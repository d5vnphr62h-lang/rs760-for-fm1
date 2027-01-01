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

## Project scope

This repository is exclusively for the Roland S-760 / S-7xx sampler project. It is not the Modular Synth Emulator, Moog55, or FM Tune project.

## Engineering principles

- Preserve the Roland object hierarchy and module boundaries.
- Build and test the engine before expanding sample-library coverage.
- Keep Sample, Partial, Patch, Performance and Volume as distinct data types.
- Separate verified Roland behavior from project interpretations and unverified hardware assumptions.
- Preserve source provenance and redistribution permissions.
- Do not redistribute sample binaries unless their permissions explicitly allow it.
- Do not change the repository licence or flash hardware without explicit approval.

## Current status

The initial S-760 disk and L-Series extraction have been inspected and documented. A reference-architecture specification based on Roland's manuals and technical specifications is now in the development branch. The DSP engine, complete media parser, faithful instrument reconstruction and FM-1 integration remain implementation work.


## WebPlayer-to-firmware handover (1 January 2027)

The WebPlayer's single-WAV audition is now user-confirmed on iPhone. The CD-ROM graph remains metadata-only; original library playback requires a Sample-ID-indexed WAV/PCM bank and a complete Patch → Partial → SMT → Sample → PCM resolution path. The firmware implications, storage/cache constraints and shared browser/C test fixtures are recorded in [the WebPlayer findings for the firmware roadmap](docs/handovers/webplayer-findings-for-firmware-roadmap-2027-01-01.md), tracked in [issue #40](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/40).

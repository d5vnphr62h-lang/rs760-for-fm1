# Roland S-760 for FM-1

A Roland S-760-inspired instrument and sampler architecture adapted to the M-VAVE FM-1.

## Project purpose

Recreate the Roland S-760 as a complete modular sampler instrument, not merely as a WAV player. The implementation is organized around the S-760's Volume → Performance → Patch → Partial → Sample hierarchy, with its sample-mix behavior, TVF/TVA/LFO synthesis functions, key zones, multitimbral MIDI routing, controller response, output/EQ structure, storage model and operating modes.

See [the reference architecture and project definition](docs/roland-s760-reference-architecture.md) for the documented modules, signal/control flow, implementation phases and acceptance criteria.

## Alpha 0.1 — standalone browser instrument

The first browser milestone is a standalone instrument test harness with an FM-1-inspired control surface. It does not require a physical FM-1 or use physical MIDI, USB, BLE, firmware or flash storage.

The webplayer now loads the original CD-ROM's metadata-only Volume → Performance → Patch → Partial → Sample graph. Users can select a Volume, Performance and Part/Patch, import the corresponding extracted WAV files locally, and audition the resolved sample through the existing 27 musical keys (MIDI 60–86). The browser uses a four-voice Web Audio sample engine.

- Open the [webplayer](web/) when serving this repository over HTTP or HTTPS.
- Read the [Alpha 0.1 scope and limitations](docs/alpha-0.1-browser-prototype.md).
- Read the [CD-ROM object-graph reconstruction](docs/s760-cdrom/object-graph-reconstruction.md).
- Extract the original CD-ROM Sample PCM to numbered WAVs with `python tools/s760_cdrom_extract.py CDROM2.iso --output-dir extracted --archive S760CD-WAV-bank.zip`; see [the extraction and WAV-bank validation record](docs/s760-cdrom/pcm-extraction-and-wav-bank-validation-2027-01-01.md). The default 44.1 kHz WAV rate is explicitly assumed because the source image does not encode a rate.
- Run browser-engine host tests with `npm run test:web`.

This is not yet a faithful S-760 renderer. It currently auditions the first non-empty sample slot of the resolved Partial. Stereo pair semantics, multi-slot mixing, original loop/release behavior, de-emphasis, TVA, TVF, LFO and modulation remain unimplemented or unverified. Extracted PCM files are not included in the repository pending rights review.

## Project scope

This repository is exclusively for the Roland S-760 / S-7xx sampler project. It is not the Modular Synth Emulator, Moog55, or FM Tune project.

## Engineering principles

- Preserve the Roland object hierarchy and module boundaries.
- Keep Sample, Partial, Patch, Performance and Volume as distinct data types.
- Separate verified raw disk relationships from provisional DSP/playback interpretations.
- Preserve source provenance and redistribution permissions.
- Do not redistribute sample binaries unless their permissions explicitly allow it.
- Do not change the repository license, merge pull requests, or flash hardware without explicit approval.

## Current status

The CD-ROM object graph is decoded and validated against the original ISO hash. The compact metadata graph is integrated into the browser player, with local WAV-bank import and key-to-sample resolution. Browser and parser tests are being expanded. Hardware playback fidelity and the remaining S-760 synthesis semantics are still under investigation.


## FM-1 physical surface layout

The WebPlayer's physical control geometry and legends are documented in [the FM-1 surface mapping and layout correction](docs/fm1-physical-function-key-mapping-2026-12-31.md). The latest literal hardware-layout refinement is tracked in [draft PR #44](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/44); it is based on the official FM-1 control layout and an annotated photograph of the real panel, not on copying another instrument's screen UI.

## WebPlayer, CD-ROM audio and firmware handover

The browser WebPlayer is the companion library manager and acceptance harness for the firmware instrument. The CD-ROM object graph contains metadata, not PCM; original-library audition therefore requires importing and resolving the extracted WAV bank against the Sample identities. The current user-confirmed iPhone test covers single-WAV audition only. See [the 1 January 2027 WebPlayer/CD-ROM/firmware handover](docs/handovers/webplayer-cdrom-audio-firmware-handover-2027-01-01.md) for the verified result, remaining work, and firmware integration contract. The original Roland S-760 reference repository is [Sound-Research/Roland-S-760](https://github.com/Sound-Research/Roland-S-760); it is treated as an external read-only reference, not a repository we have modified.

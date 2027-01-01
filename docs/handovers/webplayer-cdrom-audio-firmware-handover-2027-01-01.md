# WebPlayer CD-ROM audio integration and firmware handover

Date: 2027-01-01  
Status: user-confirmed WAV audition on iPhone; CD-ROM-to-PCM bank resolution remains to be completed.

## Why this handover exists

The WebPlayer work is not a separate WAV-player product. It is the browser-side inspection, library-management and acceptance-test surface for the Roland S-760 instrument being implemented for the FM-1. This note links the current WebPlayer findings to the canonical Roland S-760 reference repository and to the firmware architecture in this repository.

- Project implementation repository: https://github.com/d5vnphr62h-lang/rs760-for-fm1
- Current physical-surface WebPlayer branch: `work/s760-physical-function-keys-2026-12-31`
- Original Roland S-760 reference repository: https://github.com/Sound-Research/Roland-S-760
- Firmware conversion roadmap branch previously established in this project: `docs/rs760-firmware-conversion-roadmap-2026-12-27`

The Sound-Research repository is treated as an external reference/source repository. This project currently has read access, not write access; no change is claimed to have been made there. This document provides the durable backlink and records exactly which findings should be reconciled with that reference material.

## User acceptance result — 1 January 2027

The user confirmed that, on iPhone Safari, a locally imported WAV file can be played from the WebPlayer's virtual keys. This verifies the basic user-gesture audio unlock, local WAV import/decode and audible sample audition path on the tested device.

This does **not** yet verify that the selected CD-ROM Patch/Partial is playing its original associated PCM sample. The user observed that choices such as CRYSTAL appear to alter the sound, but the currently audible source may still be the separately imported single WAV. Do not treat this observation as proof of correct CD-ROM sample resolution or of a faithful CRYSTAL patch.

## The critical distinction: CD-ROM metadata versus PCM payload

The decoded CD-ROM graph is metadata, not waveform audio. The validated graph contains:

- 10 Volumes
- 10 Performances
- 93 Patches
- 376 Partials
- 562 Samples

The hierarchy is `Volume → Performance → Patch → Partial → Sample`. The graph preserves object relationships and four SMT sample slots per Partial, but it does not contain PCM sample data. See [CD-ROM object-graph reconstruction](../s760-cdrom/object-graph-reconstruction.md).

Therefore two inputs are required for an audible original-library patch:

1. **CD-ROM object graph / metadata** — tells the instrument which Samples belong to which Partial, which Partials are mapped by a Patch, and how Patches are assigned within a Performance and Volume.
2. **Extracted WAV/PCM bank** — supplies the actual waveform data referenced by those Sample objects.

The WAV bank must be matched to the metadata's Sample identities, not merely loaded as an unrelated audition buffer. The documented extraction naming convention uses the sample ordinal plus a sanitized sample name, for example `001_K4_K4-BassDrum1.wav`. Import should build a deterministic lookup/index from those identities.

## Current WebPlayer workflow and known boundary

- **Single WAV audition**: a user chooses one local WAV through HOME / LOAD WAV and plays it from the 27-key virtual keyboard. This path is confirmed audible on the user's iPhone.
- **CD-ROM metadata selection**: the user selects Volume, Performance and Part/Patch using the metadata graph.
- **WAV-bank import**: the user must import the extracted WAV files that provide PCM for the CD-ROM Sample objects. The exact on-device user flow and confirmation state still need to be made explicit and validated.
- **Patch audition**: must resolve the selected note through Patch keymap → Partial → SMT slot → Sample identity → imported PCM asset. Until this chain is verified, a previously loaded single WAV must never be silently used as a fallback for a missing CD-ROM sample.

The WebPlayer should distinguish these states in its UI:
- metadata loaded;
- PCM bank not loaded;
- PCM bank partially loaded (with missing Sample identities listed);
- PCM bank complete for the selected Patch/Partial;
- selected Patch audible from its resolved CD-ROM Sample data.

A missing PCM asset should produce a clear diagnostic, not silently play the last standalone audition WAV.

## Firmware implications and recommended reconciliation

The firmware remains the instrument/source of truth; the WebPlayer is its companion library manager, visual inspector and browser acceptance harness. Preserve this boundary.

### Firmware data model

The firmware must retain the same distinct object layers:
`Volume → Performance → Patch → Partial → Sample`.

In particular:
- a Patch keymap resolves a note to a Partial;
- a Partial owns an SMT with up to four mono Sample slots (or the documented stereo pairing semantics once verified);
- each Sample reference resolves to PCM plus sample metadata;
- Partial-level TVF, TVA, envelopes and LFO operate on the Partial's sample mix, rather than treating each imported WAV as an independent instrument;
- Performance Parts own MIDI channel, Patch assignment, level, pan and output routing.

Do not flatten the CD-ROM graph into a flat list of WAVs or make the WAV importer the firmware's primary sound model.

### Storage, memory and PCM pipeline

The browser can hold decoded WAVs in Web Audio AudioBuffers, but this is not a valid assumption for the FM-1 firmware. Firmware work should define a bounded PCM asset store and deterministic Sample-ID-to-PCM lookup, with explicit handling for:
- supported PCM encoding, sample rate, channel count and byte/frame length;
- start/end, loop points, original key and tuning metadata;
- mono/stereo interpretation and SMT slot pairing;
- storage offsets, asset validity and integrity checks;
- bounded/lazy loading and cache policy within FM-1 RAM/flash constraints;
- voice lifetime, release tails and safe buffer ownership while voices are active.

The existing project roadmap's sample-directory/storage work should be reconciled against this import/index contract. The WebPlayer must not imply that a browser AudioBuffer implementation is already firmware-compatible.

### Shared behavioral contract and tests

Use one canonical, documented Sample identity and object-reference contract across the browser and firmware. Where possible, create shared fixtures describing:
- one Volume → Performance → Patch → Partial → Sample resolution;
- multiple SMT slots, including intentionally empty slots;
- missing and mismatched PCM assets;
- root-key and fine-tune playback;
- sample start/end and loop boundaries;
- key-zone selection and velocity-dependent sample selection;
- release behavior and voice stealing.

For numerical parity, feed identical deterministic PCM fixtures and equivalent parameters into the browser engine and portable C renderer. Compare sample selection, playback-rate calculation, loop boundaries, envelope/control trajectories and rendered output within declared tolerances. The current browser AudioBuffer audition path is a functional test harness, not proof of parity with `firmware/common/s760_pcm.c` or any firmware renderer.

## Required next implementation steps

1. Make WAV-bank import discoverable on the iPhone UI (explicit DISK / Import WAV Bank action and clear file-selection instructions).
2. Build and display a deterministic Sample identity index from the imported files.
3. Add a selected-patch readiness report: required Sample IDs, loaded IDs, missing IDs and active SMT slots.
4. Route CD-ROM patch audition exclusively through the resolved Sample PCM assets; keep single-WAV audition as a separate explicit test mode.
5. Add regression tests proving that CD-ROM playback cannot fall back to a stale standalone WAV buffer.
6. Reconcile the browser Sample-ID/index schema with firmware sample-directory/storage code and update the firmware roadmap with agreed shared fixtures and memory limits.
7. Validate a known CD-ROM Patch end-to-end on iPhone, recording the Volume, Performance, Patch, note, resolved Partial, SMT slot and Sample ID used.

## Evidence and limits

- User-confirmed device result: single imported WAV plays audibly on iPhone (1 January 2027).
- Metadata evidence: [CD-ROM object-graph reconstruction](../s760-cdrom/object-graph-reconstruction.md), including the source ISO SHA-256 and relationship validation.
- Browser prototype boundary: [Alpha 0.1 browser prototype](alpha-0.1-browser-prototype.md).
- Instrument architecture: [Roland S-760 reference architecture](roland-s760-reference-architecture.md).
- No firmware flash, merge, or external reference-repository write was performed as part of this handover.

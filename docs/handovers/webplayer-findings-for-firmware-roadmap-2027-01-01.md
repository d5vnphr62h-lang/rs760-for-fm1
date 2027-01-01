# WebPlayer findings for the firmware roadmap

Date: 2027-01-01  
Purpose: firmware-facing companion note to the WebPlayer CD-ROM/PCM acceptance work.

The WebPlayer is the companion library manager, visual inspector and browser acceptance harness. The firmware remains the instrument and source of truth. This is a cross-workstream handover; it does not claim that browser Web Audio code is already portable firmware code.

## Confirmed user test

On 1 January 2027, the user confirmed that a locally imported single WAV file plays audibly from the WebPlayer on iPhone. This verifies the standalone browser WAV audition path on the tested device.

It does not yet verify playback of the original S-760 CD-ROM library. The decoded CD-ROM graph is metadata-only: it describes Volume → Performance → Patch → Partial → Sample relationships but contains no PCM payload. The extracted WAV bank must be imported and indexed against the graph's Sample identities before a selected CD-ROM Patch can be claimed to play its own original audio.

## Firmware architecture contract

Preserve the S-760 hierarchy as distinct firmware data types:

`Volume → Performance → Patch → Partial → Sample`.

The required note-to-audio resolution is:

`MIDI note / key → Performance Part → Patch keymap → Partial → SMT slot → Sample identity → PCM asset → Partial processing → output`.

A Partial's Sample Mix Table has four sample slots in the decoded CD-ROM representation. Do not flatten these slots into unrelated WAV instruments. The semantics of stereo pairing, multi-slot mixing, velocity layers and crossfades must be verified and implemented explicitly.

Partial-level TVF, TVA, envelopes and LFO operate on the Partial's sample mix. Patch-level key zones and controller response, and Performance-level Part/MIDI routing, remain separate layers.

## Firmware work directly informed by the browser test

1. **Sample directory / storage** — establish a deterministic Sample-ID-to-PCM-asset index. The index must preserve the identity from the CD-ROM graph and must not rely on display names alone.
2. **PCM asset contract** — define encoding, sample rate, channel count, frame length, start/end, loop points, original key, tuning and provenance metadata.
3. **Memory discipline** — browser AudioBuffers are not a firmware memory model. Define bounded storage/cache behavior, lazy loading where applicable, and ownership rules that prevent active voices from reading released or overwritten PCM buffers.
4. **Voice lifecycle** — sample resolution must coexist with voice allocation, note ownership, release tails and safe voice stealing.
5. **DSP layering** — sample playback is only the source stage. The firmware still needs Partial SMT mixing, TVF/TVA/envelopes/LFO, Patch key mapping and Performance routing.
6. **Diagnostics** — expose missing Sample IDs, invalid PCM headers, unsupported formats, and unresolved SMT references. Never silently substitute the last standalone audition WAV.

## Shared browser/C acceptance fixtures

Use deterministic fixtures shared conceptually (and, where practical, byte-for-byte) by the browser and portable C tests:

- one valid Volume → Performance → Patch → Partial → Sample resolution;
- multiple SMT slots and explicit empty slots;
- missing, duplicate and mismatched Sample IDs;
- mono and stereo PCM metadata;
- root-key/fine-tune playback-rate calculation;
- sample start/end and loop boundaries;
- key-zone and velocity-layer selection;
- release tail, note-off and voice-stealing behavior.

Browser and C renderers should receive equivalent PCM fixtures and parameters. Compare discrete resolution decisions exactly and numerical/rendered behavior against declared tolerances. The browser AudioBuffer audition implementation is not evidence of firmware parity by itself.

## Immediate firmware roadmap actions

- Reconcile the current sample-directory/storage implementation with the Sample-ID index described above.
- Confirm the PCM asset header and supported-format policy before expanding import formats.
- Add a bounded cache / active-voice ownership design that fits the FM-1 RAM and persistent-storage budget.
- Add shared tests for metadata-to-PCM resolution, missing assets and loop boundaries.
- Keep the browser's standalone WAV audition mode separate from CD-ROM patch audition.
- Complete one known CD-ROM Patch end-to-end on browser and firmware test harnesses before claiming original-library playback.

## Cross-links

- WebPlayer implementation and user acceptance handover: https://github.com/d5vnphr62h-lang/rs760-for-fm1/blob/work/s760-physical-function-keys-2026-12-31/docs/handovers/webplayer-cdrom-audio-firmware-handover-2027-01-01.md
- Tracking issue: https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/40
- CD-ROM graph evidence: https://github.com/d5vnphr62h-lang/rs760-for-fm1/blob/work/s760-physical-function-keys-2026-12-31/docs/s760-cdrom/object-graph-reconstruction.md
- Original Roland S-760 reference repository (external/read-only from this account): https://github.com/Sound-Research/Roland-S-760

No firmware was flashed, no PR was merged, and no external reference repository was modified by this handover.

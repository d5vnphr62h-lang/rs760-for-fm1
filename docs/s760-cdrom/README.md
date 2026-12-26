# S-760 CD-ROM extraction baseline

Status: metadata extraction, full object-relationship decoding and browser runtime integration. This is not hardware validation or a complete S-760 synthesis implementation.

## Source image

- Source: `CDROM2.iso`
- Media signature: `S770 MR25A`
- System text: `S-760 System Disk Ver. 2.24`
- Image size: `606,709,760` bytes
- SHA-256: `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`

## Directory inventory

| Object | Count |
|---|---:|
| Volumes | 10 |
| Performances | 10 |
| Patches | 93 |
| Partials | 376 |
| Samples | 562 |

Volumes: K4 (KAWAI K4), U20 (Roland U-220), HS5 (Yamaha HS5), ABS (Analog Bass), VL (Yamaha PLG-VL), BST (B-Station), CRY (Crystal), NGH (NoteGraphica), SW8 (SuperWave P8), DRC (Drumatic).

## Decoded object graph

The full Volume → Performance → Patch → Partial → Sample graph has been decoded from the original ISO parameter records. See [object-graph-reconstruction.md](object-graph-reconstruction.md).

- Volume → Performance: 10 valid references.
- Performance → Patch: 93 valid Part assignments.
- Patch key → Partial: 6,790 valid key assignments.
- Partial → Sample: 614 valid sample-slot references across 376 Partials.
- The four SMT slots contain 890 explicit `null` values for unused slots; every Partial has at least one active Sample reference.
- All 10 Performances, 93 Patches, 376 Partials and 562 Samples are reachable.
- Invalid references: 0. Orphan objects: 0.
- All 1,051 parameter-record names match their directory entries.
- Source ISO SHA-256 recomputed and confirmed.

## Browser integration

The standalone webplayer now loads a compact, metadata-only runtime graph from `web/data/s760-cdrom-graph.json.gz.b64`. It includes the original Volume/Performance/Part/Patch/Partial/Sample references and the original Patch key map (MIDI 21–108). The player preserves its 27 musical keys (MIDI 60–86) and resolves those notes through the selected Performance Part.

The user can select a Volume, Performance and Part/Patch, then import the corresponding extracted WAV files as a local multi-file sample bank. WAV names are matched to the extraction convention (for example `001_K4_K4-BassDrum1.wav`). Audio bytes remain local to the browser and are not uploaded. The repository contains metadata only, not the extracted PCM.

The browser currently auditions the first non-empty sample slot of the resolved Partial. An explicit `null` in an SMT slot means unused; it is not a failed or missing Sample reference. This is a deliberate first playback slice: stereo pair semantics, multi-slot mixing, loop/release metadata, sample-rate correction and original Partial synthesis parameters are not yet implemented. Do not describe this as full S-760 playback fidelity.

## Sample extraction

- 562 WAV samples extracted; total PCM payload 55,553,192 bytes.
- 16-bit little-endian mono PCM, copied without normalization, resampling, de-emphasis or editing.
- Sample-rate-code mapping remains provisional.
- Stereo L/R pairing remains provisional.
- Loop and release fields are retained in the extraction manifest but not yet faithfully rendered.
- The sample ZIP is not committed pending redistribution-rights review.

## Validation

- Metadata-only Python decoder: `tools/s760_cdrom_graph.py`.
- Synthetic parser tests: `tests/test_s760_cdrom_graph.py`.
- Browser object-graph tests: `tests/s760_object_graph.test.mjs`, including validation of the committed compressed runtime graph.
- Web Audio tests cover per-note buffer selection, voice allocation, release and bounds.
- No physical S-760 hardware validation is claimed.

## Next steps

1. Confirm the runtime graph and sample-bank mapping on iOS Safari and Android Chrome.
2. Implement all active sample slots with explicit provisional stereo/zone behavior, keeping L/R interpretation separate from proven facts.
3. Decode sample root key, rate, loop and release fields into a documented sample model.
4. Add loop/release-aware playback only after the raw fields are validated.
5. Progress toward TVA, TVF, LFO and modulation using documented parameter decoders.

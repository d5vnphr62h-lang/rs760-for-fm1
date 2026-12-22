# S-760 CD-ROM extraction baseline

Status: research artifact / host-side extraction only. This is not a firmware implementation and is not yet a complete S-760 object-graph reconstruction.

## Source image

- Source: `CDROM2.iso`
- Media signature: `S770 MR25A`
- Media code: `0` (SCSI/CD-ROM)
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

Volumes identified in the directory: K4 (KAWAI K4), U20 (Roland U-220), HS5 (Yamaha HS5), ABS (Analog Bass), VL (Yamaha PLG-VL), BST (B-Station), CRY (Crystal), NGH (NoteGraphica), SW8 (SuperWave P8), DRC (Drumatic).

## Sample extraction

- 562 sample objects extracted to WAV.
- PCM payload: 55,553,192 bytes.
- PCM representation: 16-bit, little-endian, mono.
- PCM bytes are copied from the image without normalization, resampling, de-emphasis or editing.
- Sample rate is derived from the stored rate code using the candidate Roland rate table. Observed WAV rates: 44,100, 24,000, 32,000 and 22,050 Hz. This mapping remains provisional pending independent validation against hardware or a trusted reference image.
- Original sample names, FAT chains, source offsets, sample parameters, loop/release points and per-sample PCM/WAV hashes are retained in the generated extraction manifest.

## Validation performed

- 562 / 562 sample directory records extracted.
- FAT-chain errors: 0.
- 6,100 distinct referenced clusters.
- 376 Partial parameter records inspected.
- Sample-reference fields inspected at byte offsets 16, 32, 48 and 64.
- 614 resolved non-empty Partial-to-Sample references.
- Unresolved or out-of-range references: 0.
- The extracted ZIP passed its CRC integrity test and contains 562 WAV files plus manifest and README.

## Important limits

1. The CD-ROM sample parameter records are contiguous 48-byte records. This differs from the floppy sample-table layout. Do not reuse the floppy parser for CD-ROM records.
2. Partial-to-Sample references are resolved, but complete Volume → Performance → Patch → Partial parameter semantics are not yet decoded.
3. Stereo L/R pairing is a candidate interpretation based on paired sample names and Partial sample-reference slots; it still needs validation.
4. Roland emphasis/de-emphasis behavior has not been applied or verified. The extracted WAVs are raw PCM containers, not a confirmed final tonal rendering.
5. The generated sample ZIP is intentionally not committed to this repository at this stage. The original PCM may have third-party rights; repository redistribution should wait for a licensing/permission review. Metadata and validation notes are committed separately.
6. No hardware writes, firmware changes, flash operations, merges or deployment actions were performed by this extraction.

## Next engineering steps

1. Decode and document Patch-to-Partial and Performance-to-Patch relationships.
2. Validate sample-rate codes and de-emphasis against a trusted S-760 reference or hardware capture.
3. Validate stereo-pair semantics and loop/release behavior.
4. Add a parser test fixture using a legally distributable synthetic/minimal disk image.
5. Integrate the resulting object model into the standalone webplayer without claiming full hardware fidelity.

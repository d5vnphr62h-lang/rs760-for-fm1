# CDROM2 PCM extraction and WAV-bank validation

Date: 2027-01-01  
Source: `CDROM2.iso`, SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`  
Source upload: `S760CD(3).zip`, 42,681,636 bytes, SHA-256 `678be7c5e02c42f3c86555f7f8ea0b2061c9bc462a1dceb946bc65bba27ab912`  
Related: [Issue #40](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/40), [PR #41](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/41)

## Extraction result

The supplied source image was revalidated and the Sample payloads were extracted locally as numbered mono PCM16_LE WAV files.

| Check | Result |
|---|---:|
| Source Sample entries | 562 |
| Exported WAV files | 562 |
| PCM payload bytes | 55,553,192 |
| Total frames | 27,776,596 |
| Allocated clusters traversed | 6,100 |
| FAT chains matching declared lengths and end markers | 562 / 562 |
| Shared clusters | 0 |
| Payloads truncated to allocation | 0 |
| WAV/manifest PCM hash mismatches | 0 |

The output archive contains 562 WAV files plus `manifest.json`. The archive is a local working artifact and is not committed to GitHub. The extracted PCM is not redistributed by this repository.

Generated local archive: `S760CD_WAV-bank.zip`, 41,109,210 bytes, SHA-256 `7a52796ea6de1037a3cd078c7f7258f758a7cea0a7c3f6d3f4b66a046120a9f7`.

## Source fields and identity rules

- The Sample directory at block 1644 supplies the authoritative Sample name, first cluster and cluster count.
- The 48-byte parameter record at block 4780 is paired with its directory entry by **array position**. Its 16-byte name can be stale and is not used as the join key.
- On this exact ISO, the u16 field at directory offset +22 ranges from 64 to 625; it is retained as `directory_id` metadata and is **not** the zero-based Sample ordinal.
- The FAT at block 1028 is followed for exactly the declared number of clusters. Every chain in this image terminates correctly, stays in bounds and does not share clusters.
- The PCM extent is derived from the maximum of the 24.8 end-address fields at parameter offsets +24, +28 and +32, shifted right by eight to obtain frames, then bounded by the allocated cluster bytes. No Sample required truncation in this image.
- Sample payloads are signed 16-bit little-endian mono PCM.

## WAV names and manifest

WAV names follow the WebPlayer's `sampleWavFilename(sample, index)` contract exactly: one-based, three-digit, zero-padded Sample ordinal plus the sanitized directory name, for example `001_K4_K4-BassDrum1.wav`.

The manifest preserves the zero-based Sample index, directory ID, original name, frame/byte counts, PCM SHA-256, original MIDI key, loop mode and raw 24.8 start/sustain/release addresses. These loop and key fields are preserved as metadata; the current WebPlayer importer maps PCM by Sample identity and does not yet implement original loop, root-key, stereo-pair or full SMT playback semantics.

## Sample-rate limitation

The 48-byte Sample parameter record contains no sample-rate field. The extracted WAVs use 44,100 Hz as an explicit **assumption**, recorded in the manifest as `sample_rate_is_assumed: true`. Do not treat this as a value read from the ISO or as hardware-confirmed for every Sample. The CLI allows a different assumed rate to be supplied if later evidence establishes one.

## Import procedure

1. Extract the WAV-bank ZIP into a folder, preserving the filenames.
2. Open the WebPlayer's DISK page.
3. Choose all numbered WAV files using IMPORT WAV BANK. The importer can be used in batches; it maps files by the exact numbered filename.
4. Select a Performance and Part/Patch and inspect the reported Sample coverage.
5. Keep standalone WAV audition separate from CD-ROM bank playback. A missing bank Sample must remain missing; it must not fall back to an unrelated audition WAV.

## Validation boundary

- Synthetic extractor tests cover WAV format, manifest metadata, stale parameter names, cluster-chain truncation/overrun and image rejection.
- The full source-image extraction was run locally against the exact SHA-256 above; all 562 WAV headers and PCM hashes were re-read and verified.
- CI does not contain the proprietary ISO or WAV payloads, so CI validates synthetic fixtures only.
- The current player still resolves the first non-empty SMT slot. The stereo pair audit and the S-760 manual describe richer semantics, but the five non-adjacent stereo placements remain unexplained.
- No firmware, DSP, deployment or hardware state was changed. No PR was merged.

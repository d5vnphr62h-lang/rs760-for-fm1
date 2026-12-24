# Roland S-760 × FM-1 — offline handover bundle

**Snapshot branch:** `work/s760-lazy-zip-payload-2026-12-24`  
**PR #9 rebased head:** `dd9cd9466f2531c4ddf7d0fb3c1c23dc14833315`  
**PR #13 lazy-loader integration baseline:** `4421a154cfe6eabff48cf3cb5ff9a2320e49bd03`  
**Exact snapshot commit:** recorded in `SNAPSHOT_INFO.txt` at the root of this ZIP.

This archive is a complete repository source snapshot for offline review by Claude and Gemini. Gemini does not have GitHub repository access; the archive therefore contains the source tree rather than only links or patches.

## Review boundaries

- Review only the Roland S-760 × FM-1 repository and this snapshot.
- Keep this project separate from FM Tune/FM1UNE and Moog Modeler 55.
- Do not merge PRs, deploy the Pages site, flash firmware, write FM-1 flash, alter licenses, or redistribute original PCM samples.
- Keep the 562-sample original CD-ROM bank separate from the 647-sample L-Series inventory.
- Preserve the Volume → Performance → Patch → Partial → Sample hierarchy.
- Treat physical FM-1 MIDI semantics as unverified until real traces are supplied.

## Current branch state

- PR #9 was reconstructed on the current Alpha base as a single integration commit. Its original 43-commit feature history was consolidated; it was not replayed commit-by-commit.
- PR #13 was reconstructed as a single integration commit on top of the new PR #9 head.
- Both PRs are Draft, open, unmerged and reported mergeable at handover preparation.
- CI passed for PR #9 run 51687149814 and PR #13 run 51687245972. The later artifact-building workflow run is recorded by the artifact metadata.
- The online Pages deployment was not started.

## Source-data validation

The supplied `S760CD(1).zip` contains `CDROM2.iso`, a Roland S-7xx MR25A disk image. The extracted image is 606,709,760 bytes, SHA-256:

`1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`

All 562 PCM sample chains were extracted and their SHA-256 values matched the manifest. Total PCM payload: 55,553,192 bytes. Zero FAT-chain errors. A temporary DEFLATE ZIP containing 562 WAV wrappers was independently checked; the source audio files are intentionally not included in this repository snapshot.

## Outstanding review items

1. Run `tests/validate_real_s760_zip.mjs` locally with the externally supplied real-source ZIP fixture. This harness imports the production `openS760SampleZip()` function.
2. Test `DecompressionStream('deflate-raw')` on current iOS Safari/WebKit and Android Chrome.
3. Review app.js cache generation, concurrent decode, and Note Off cancellation behavior.
4. Review whether the UI exposes unsupported S-760 synthesis semantics as unavailable rather than implemented.
5. Keep PRs Draft until independent review and device tests are complete.

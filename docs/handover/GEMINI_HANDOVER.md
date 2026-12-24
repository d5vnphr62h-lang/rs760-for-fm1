# Gemini handover — independent offline audit

## Important access note

You do not have GitHub repository access. This ZIP is therefore the source of truth for your review. Do not assume that you can open the repository or PR links. All files needed for source inspection are in this archive.

## Snapshot identity

- Repository: `d5vnphr62h-lang/rs760-for-fm1`
- Snapshot branch: `work/s760-lazy-zip-payload-2026-12-24`
- PR #9 integration head: `dd9cd9466f2531c4ddf7d0fb3c1c23dc14833315`
- PR #13 lazy-loader integration baseline: `4421a154cfe6eabff48cf3cb5ff9a2320e49bd03`
- Exact archived snapshot commit: see `SNAPSHOT_INFO.txt` at the root of this ZIP.

The PR branches were reconstructed as single integration commits on top of their updated bases. The previous PR #9 branch had 43 feature commits; those were consolidated rather than replayed one by one. PR #13 was likewise consolidated into one commit. Review the final tree and the handover notes; do not infer commit-by-commit history.

## Audit objectives

1. Independently audit the ZIP parser in `web/s760-zip-bank.js`: EOCD search, central directory bounds, local header validation, compressed payload bounds, CRC32, decompression output limits, duplicate basenames, ZIP64/multi-disk/encryption rejection.
2. Audit `web/app.js`: lazy read path, decode deduplication, source-generation invalidation, cache behavior, keyboard release and MIDI Note Off races.
3. Audit `web/s760-decoded-cache.js` for correct LRU semantics and bounded memory.
4. Review `tests/s760_zip_bank.test.mjs` and identify missing adversarial cases.
5. Check the real-source harness `tests/validate_real_s760_zip.mjs` for correct validation of all 562 canonical names and WAV metadata.
6. Check that the Volume → Performance → Patch → Partial → Sample hierarchy is preserved.
7. Identify any claims that overstate S-760 fidelity or FM-1 MIDI certainty.

## Evidence already available

- Source ISO SHA-256: `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`.
- 562 PCM chains extracted; 562/562 hashes match the manifest; total PCM bytes 55,553,192; zero FAT-chain errors.
- Temporary real-source DEFLATE ZIP: 562 WAV entries; 41,070,050 bytes; WAV structure and metadata checked.
- PR #9 CI run 51687149814 succeeded.
- PR #13 CI run 51687245972 succeeded.
- The committed production-loader harness has not yet been run against the external original source ZIP as part of hosted CI.
- iOS Safari/WebKit `deflate-raw` support is not hardware-verified.

## Restrictions

Do not request or assume GitHub access. Do not merge, deploy, flash hardware, write flash, modify licenses, or redistribute original PCM. Do not combine this project with FM Tune/FM1UNE or Moog55.

## Deliverable

Return an independent audit report with:
- severity (Blocker / High / Medium / Low);
- exact file and line reference;
- technical reasoning;
- reproducible test or counterexample;
- recommended correction;
- explicit distinction between confirmed defects and unverified hardware assumptions.

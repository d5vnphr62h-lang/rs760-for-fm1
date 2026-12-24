# Claude handover — S-760 × FM-1

## Role

Act as implementation reviewer for the offline repository snapshot. You may inspect and propose code changes, but do not merge, deploy, flash hardware, write flash, or change licenses.

## What changed

### PR #9 — MIDI auto-discovery / learning

- Reconstructed on Alpha base `a7d45269f72fc1059a71a71848ce2eaf7c60d8a2`.
- Integration commit `dd9cd9466f2531c4ddf7d0fb3c1c23dc14833315`.
- Web MIDI input/output discovery, port selection, channel filtering, raw CC inventory and Note On/Off forwarding.
- MIDI spec and FM-1 logical control map included.
- Current Alpha stage-fit logic retained in `web/app.js`.
- Current graph integrity workflow retained and extended with MIDI syntax and contract tests.

### PR #13 — lazy ZIP sample loading

- Reconstructed on PR #9 head `dd9cd9466f2531c4ddf7d0fb3c1c23dc14833315`.
- Lazy-loader integration baseline `4421a154cfe6eabff48cf3cb5ff9a2320e49bd03`.
- ZIP central directory is indexed without expanding all WAV payloads.
- Entry bytes are read and decompressed only when a sample is first requested.
- CRC32, declared size, local/central filename, method and flags are validated.
- Decoded sample cache capacity is eight, with in-flight decode deduplication and source-generation invalidation.
- Pending keyboard/MIDI Note On is cancelled if Note Off arrives before asynchronous decode completes.

## Required review

1. Inspect `web/app.js` and `web/s760-zip-bank.js` together. Confirm the new lazy source object API matches every caller.
2. Check keyboard and MIDI Note Off race handling, including repeated Note On for the same note.
3. Check source replacement during an in-flight decode and LRU eviction while a voice is active.
4. Review ZIP security limits and malformed archive tests.
5. Check browser compatibility of `DecompressionStream('deflate-raw')`; do not assume iOS Safari support without a device test.
6. Run `npm run test:web` and the existing Python/C host tests.
7. Run `node tests/validate_real_s760_zip.mjs /path/to/real-source.zip` after confirming the harness argument syntax; the original sample ZIP is not in this archive.
8. Return findings with severity, file/line, reproduction, and suggested patch. Do not silently change project contracts.

## Acceptance boundaries

- 562 original CD-ROM samples, not the separate 647-file L-Series inventory.
- Keep Volume → Performance → Patch → Partial → Sample.
- No original PCM redistribution.
- No merge, deployment, firmware flash or flash write.
- No invented physical FM-1 V16 CC mappings; require hardware traces.

# S-760 G2 FM-1 diagnostic package verification — 2026-12-31

## Build result

- Workflow: `S760 G2 full FM-1 diagnostic package`
- Run: `52965789132`
- Result: **SUCCESS**
- Source commit used by the run: `41a20b99197217aa6ef7e814895c2598a8b0d1f5`
- Dinghy platform: `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`
- AC79 SDK resolved commit: `d179b4484759423312073f5fbb232501aa491047`
- JieLi toolchain archive SHA-256: `f686586bcfb45e0f0bb27fd2b39c7a7f313cb4f0e88a66a14da621ffa8225958`

The previous linker failure was corrected by disabling `LCD_MIRROR` only for the diagnostic app variant. The normal Dinghy build retains its original mirror behavior.

## Tests

The workflow ran `sh tests/run_tests.sh`; the log ended with **ALL TESTS PASSED**. The FM-1 package-specific checks confirmed:

- `dinghy.fwsc` parses as identity `FM-1_990`.
- Felucca update-loader marker is present.
- The package is a valid 20-block FM-1 package.
- Package CRC and loader CRC checks passed.
- Wrong-model package rejection tests passed.

Two upstream test branches were explicitly skipped by the upstream script:
- Stock SMK-37 package tests (no `SMK_STOCK_DIR` configured).
- Logical-image comparison against `web/fm1pkg.js` (the pinned Dinghy repository has no `web/` directory).

These skips do not change the FM-1 parser/CRC test result, but they are retained as validation limitations.

## Downloaded artifact and SHA-256

GitHub artifact:
- ID: `18329028792`
- Name: `s760-g2-fm1-diagnostic-build`
- Artifact ZIP size: 231,552 bytes
- Artifact ZIP SHA-256: `3404554ee4029a4a4dc07a4c6ff716d3a522b57d48fba8499aa72c8ca530eebd`

The ZIP was downloaded and inspected independently. Its SHA-256 matched the digest reported by GitHub Actions. Its embedded `SHA256SUMS` values were independently recomputed and matched:

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `dinghy.bin` | 29,284 | `e842584580af504b35e2e0a067d4a93687b49ef15b4debb01e2f9d9adb4941e3` |
| `loader/ota.bin` | 9,100 | `b3f2065d70e477e9da0a7510dcacd32c9d435ed999ac3e9c525b90865d51201f` |
| `dinghy.fwsc` | 612,256 | `889527827e2ba2891502f695434a4e09e206e315b1c0d07f3ec1c7ad293a50b8` |

## Independent package inspection

The downloaded `.fwsc` was independently deinterleaved and checked against the pinned Dinghy installer/parser algorithm:

- Product identity: `FM-1_990`.
- Interleave layout: 20 identity blocks.
- Loader marker: present.
- Logical package image: 612,236 bytes.
- Header CRC, file-list CRC, flash image CRC and loader CRC: valid.
- No package damage reported.

The extracted logical package contains exactly two payload entries:
- `flash.bin`: offset `0x400`, size `0x93000`.
- `ota.bin`: offset `0x93400`, size 9,100 bytes.

The FM-1 flash image was independently decrypted/inspected using the pinned package format:

- Flash image size / PRCT boundary: `0x93000`.
- App slot: offset `0x4000 + 0x120`, size `0x8DFBC`.
- App binary length: 29,284 bytes.
- Remaining app-slot padding: all `0xFF`.
- App slot CRC16: `0x8129`, matching the package descriptor.
- App-area descriptor CRC16: `0xAEA7`, matching the decrypted descriptor.
- App-area end: `0x9225B`, within the `0x93000` PRCT boundary.
- FM-1 region descriptors present: `VM`, `PRCT`, `BTIF`, `USR`.
- `PRCT` size: `0x93000`.
- `BTIF`: `0xE9000` / `0x1000`.
- `USR`: `0xEA000` / `0x12000`.

The diagnostic application string `S760 G2 DIAGNOSTIC` and `AUDIO OUTPUT: SILENT` were found in the app binary.

## Scope and evidence status

This is now a **built and package-validated FM-1 diagnostic firmware artifact**, not merely a standalone ELF. It is not yet hardware-execution evidence.

- No physical FM-1 flash has been performed.
- No live screen, audio-silence or runtime-counter result has been observed on hardware.
- The IRQ-1 mask-window experiment remains disabled and uninvoked.
- PR #37 remains untouched and unmerged.
- No persistent user data has been intentionally written by the diagnostic application. The full Dinghy platform still contains its normal OTA/update service; this package must be installed only through the verified FM-1 update path, never by raw flash writes.

Before hardware execution, disconnect/mute audio and use the exact artifact/hash above. Treat runtime behavior as unverified until the user reports the device screen and diagnostic counters.

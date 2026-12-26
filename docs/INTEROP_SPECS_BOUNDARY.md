# FM-1 interop specification boundary — Roland S-760 × FM-1

**Status: informational cross-reference only — no adoption or implementation.**  
**Reviewed:** 2026-12-26

## Canonical external proposal

The separate [fm1-interop-specs repository](https://github.com/d5vnphr62h-lang/fm1-interop-specs) owns a generic, transport-independent SysEx framing proposal and reusable fixtures.

- Current proposal: [SPEC.md, v0.3](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/bab2aa2cd9e2d96e60b7646f365846cc4baa2e08/SPEC.md)
- Status: proposal only; not implemented or hardware-validated.
- v0.2 is incompatible and historical.
- Generic v0.3 uses the experimental/non-commercial placeholder manufacturer ID 0x7D; this is not a production manufacturer-ID decision.

## Critical distinction: S7 SysEx v1 is not generic v0.3

The Roland-specific S7 transfer proposal is documented in [PR #4](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/4) and its [S7 protocol document](https://github.com/d5vnphr62h-lang/rs760-for-fm1/blob/work/s760-s7-sysex-protocol/docs/s760-s7-sysex-protocol.md).

| Property | Roland S7 SysEx v1 | Generic interop v0.3 |
|---|---|---|
| Purpose | Transfer complete 16 KiB sample-slot images to logical slots 0–7 | Generic bounded DATA/ACK/NACK message framing |
| Prefix | F0 7D 53 37 | F0 7D 03 |
| Integrity | S7-specific CRC16/CRC32 checks | XOR checksum |
| Payload/transfer model | S7 command, offset and slot-image semantics | 0–16 bytes per frame; up to 127 frames / 2032 assembled bytes |
| Application | S-760 sample-slot transfer and slot safety | No application object or product semantics defined |

Both proposals currently use placeholder 0x7D, but they are not the same protocol and must not be substituted for each other. A future shared MIDI/SysEx endpoint requires an explicit protocol demultiplexer using the complete protocol signature/version and strict rejection of unknown or ambiguous frames. The generic parser must never consume S7 traffic, and the S7 parser must never consume generic v0.3 traffic.

Generic v0.3's 2032-byte assembled-message ceiling is not suitable for replacing S7's 16 KiB slot-image transfer. Its XOR checksum is not a substitute for S7's CRC checks or storage-integrity gates.

## Transport and safety boundary

The generic proposal separates USB-MIDI Event Packet and BLE-MIDI GATT decoding before common SysEx parsing. That layering may be useful as a future architectural reference, but it does not supply an S7 transport adapter, slot-write implementation, flash safety, atomic commit, rollback, or hardware evidence.

Keep S7 command semantics, slot bounds, staging, validation, CRC, abort/recovery and commit safety in this Roland repository. Do not import generic v0.3 framing or its 8-entry/30-second completion cache into S7 without a separately reviewed design and tests.

## Measurement status

The generic Phase A sender and Android BLE-MIDI peer are in Draft PRs [#13](https://github.com/d5vnphr62h-lang/fm1-interop-specs/pull/13) and [#14](https://github.com/d5vnphr62h-lang/fm1-interop-specs/pull/14).

**PR #13 software status (26 Dec 2026):** exact HEAD `1b9caac8e11e0ae92bcc13aae79ee121ac358b63`; measurement-tool tests run [51871861566](https://github.com/d5vnphr62h-lang/fm1-interop-specs/actions/runs/51871861566) and Pages deployment run [51871857012](https://github.com/d5vnphr62h-lang/fm1-interop-specs/actions/runs/51871857012) both succeeded. Published page: https://d5vnphr62h-lang.github.io/fm1-interop-specs/. PR #13 remains open/Draft and unmerged. No physical USB/BLE or FM-1 validation has been performed.

**Android peer build milestone (26 Dec 2026):** interop PR #14 has a CI-built Android debug APK from exact HEAD `f5d770e3bff474a159881298e3e3278e58b7ad58`. PR CI run [51874703149](https://github.com/d5vnphr62h-lang/fm1-interop-specs/actions/runs/51874703149) and push run 51874698358 succeeded, including Android tests, debug APK assembly and artifact upload. Artifact `fm1-ble-midi-peer-debug-apk` (846,092 bytes; SHA-256 `562d18bebb08753e6206cc83df11cb457f5cc2090ee5bf961ee3f57a8fada64e`) expires 2027-01-09. PR #14 remains open/Draft and unmerged. The artifact is an installable test candidate, not evidence of physical Android BLE operation or FM-1/S7 compatibility.

**PR #14 integration-status clarification (26 Dec 2026):** the successful Android CI above validates the Android peer at its exact HEAD `f5d770e3bff474a159881298e3e3278e58b7ad58`; it does **not** validate that branch integrated with the latest PR #13 baseline. A fresh compare of PR #13 branch `consolidate/phase-a-measurement-metrics` (HEAD `1b9caac8e11e0ae92bcc13aae79ee121ac358b63`) against PR #14 branch `integration/android-ble-midi-peer-pr13-2026-12-25` (HEAD `f5d770e3bff474a159881298e3e3278e58b7ad58`) reports **45 commits ahead / 8 behind**, with merge base `2f3a9f619bf3d88991e8a9c989b9908ca0b2674a`. The branch therefore remains divergent from the current PR #13 branch. Green CI on PR #14 is Android-branch software evidence only, not combined-baseline integration evidence. No rebase, branch rewrite, retarget or merge is recorded here. PR #14 remains Draft/open/unmerged pending controlled integration validation and the separate physical BLE test.

**Roland S-760 × FM-1 project impact:** the APK provides a concrete Android BLE-MIDI peer candidate for transport-level experiments and potential BLE link testing. It does not implement or validate the Roland S7 SysEx v1 protocol, the 16 KiB sample-slot transfer, CRC/slot safety, flash writes, staging/commit/rollback, or sample-library workflow. Generic v0.3's 2032-byte assembled-message limit and XOR checksum remain unsuitable as a substitute for the S7 transfer contract. No Roland project integration or hardware test has been performed as part of this milestone.

These software checks establish neither S7 throughput nor sample-transfer reliability, physical FM-1 compatibility or firmware safety.

## Adoption gate

This note is documentation only. It does not change S7 source, firmware, sample assets, flash behavior, license or deployment. Any future shared transport proposal must be separate, pin exact versions/commits, define protocol demultiplexing, preserve S7's larger transfer and integrity contract, and pass Roland-specific tests and hardware acceptance. No merge or hardware validation is implied.

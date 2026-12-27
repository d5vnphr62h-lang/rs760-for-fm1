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


## Central validation hub cross-reference — Roland-specific disposition (27 Dec 2026)

The central validation work is maintained separately in [fm1-interop-specs PR #19](https://github.com/d5vnphr62h-lang/fm1-interop-specs/pull/19), exact central HEAD `d68847e1684b23eae6fbf2081cd9b39ef99a4360`. The central PR remains Draft/open/unmerged. Its catalogue, synthetic adapter fixtures and evidence register are references; they are not a runtime dependency and do not replace Roland-owned tests.

### Roland adapter lifecycle mapping

The central synthetic contract `ADAPTER-001` covers six reference cases: unambiguous selection, ambiguous selection, explicit no-port selection, Note Off using the Note On owner, same-ID reconnect, and no silent failover. These cases are synthetic reference fixtures only.

Roland's app-level scope is different:

| Behavior | Roland implementation/test status | Transfer disposition |
|---|---|---|
| Physical key Note On/Off ownership | The app captures note and channel at Note On; Note Off releases that captured note/channel even after route settings change. Project host tests cover normal release, short taps, forced release, suppressed held keys, retrigger ordering and backup-stop release. | **PROJECT-IMPLEMENTATION** evidence only; keep Roland tests authoritative. |
| Host MIDI port selection / ambiguity | The reviewed S-760 app calls the platform `midi_send` / `midi_get` APIs. It does not enumerate host MIDI ports or implement a Web MIDI selection state machine. | **NOT-APPLICABLE at this app layer**; do not import generic port-selection requirements into this app without a platform/API requirement. |
| Disconnect / reconnect / failover | The reviewed app has no app-level port identity state machine. Platform USB/TRS queue behavior is tested separately with mocks. | **NOT-TRANSFERABLE** from the synthetic lifecycle model; platform-specific behavior needs its own evidence. |
| USB-MIDI / BLE-MIDI transport | The application delegates transport to the selected base firmware. The reviewed app does not implement BLE-MIDI GATT. | Generic transport fixtures can inform test design, but do not prove Roland transport or hardware behavior. |
| Mapping profile | The central Roland mapping profile remains a proposal with an empty mapping list; no guessed CC or encoder mapping is asserted. | No mapping is promoted to hardware-verified. |

The central source review was performed against Roland `main` snapshot `04d502291ac5858332b512bccf198064a9c63f97`. It records the 27-key model, base note 53 (F3), octave shift and MIDI 0–127 clamp, Note On status `0x90 | channel`, velocity 100, and Note Off using the captured channel/note with velocity 0. Its source/test inventory includes `firmware/fm1/s760_fm1_app.c`, `firmware/common/s760_key_state.h`, `tests/s760_app_key_test.c` and `tests/s760_key_state_test.c`. This is a pinned source-review snapshot, not a claim that the current feature branches have identical contents.

### Current Roland project-CI checkpoint

Roland PR [#2 — S-760 PCM lifecycle, pitch overflow and host benchmark](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/2) is still Draft/open/unmerged. Its exact branch HEAD at this checkpoint is `1c95df40a05c12b3e900203c462ec139fbb11c80`.

- [Host C99 / deterministic benchmark / ASan / UBSan run 51955365185](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51955365185): SUCCESS on that exact HEAD.
- [PI32v2 AC791N compile, app/platform link, memory audit and helper-symbol rejection run 51955365197](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51955365197): SUCCESS on that exact HEAD.

These are Roland project-CI and target-toolchain build/link results, not central synthetic-test results. The PI32v2 result is not a physical execution test, installable firmware package, or proof of MIDI behavior on a connected FM-1. Physical USB/BLE, MIDI routing, audio and hardware timing remain separately gated.

### What is deliberately not copied into Roland

- No central Python validator, JSON schema, catalogue runner or synthetic reference implementation is imported into firmware.
- No generic v0.3 framing, 0–16-byte frame limit, 2032-byte assembled-message limit or XOR checksum is substituted for Roland S7 SysEx v1.
- No generic adapter lifecycle fixture is represented as a Roland production-adapter test.
- No central HOST-CI record is relabelled as Roland PROJECT-CI, HOST-INTEGRATION or PHYSICAL-TESTED evidence.
- No S7BC storage layout, flash address, writer, erase/program path or sample-playback behavior is changed by this interop cross-reference.

The central hub may index and cross-reference Roland tests, but Roland remains the owner of its application, platform integration, S7 protocol, storage contract and hardware acceptance. No runtime dependency, firmware change, merge, flash, licence change or deployment is introduced by this document.

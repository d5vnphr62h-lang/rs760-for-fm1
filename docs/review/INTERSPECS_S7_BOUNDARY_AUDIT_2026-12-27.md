# S-760 layout and Interspecs/S7 boundary audit — 2026-12-27

**Branch:** `fix/s760-fm1-layout-2026-12-26`
**Scope:** inspect the layout work, compare the Roland S7 SysEx v1 contract byte-for-byte with the standalone FM-1 Interspecs v0.3 proposal, and define the first safe firmware-side regression gate.
**Safety:** no merge, firmware flash, physical flash allocation, storage writer, or hardware action.

## 1. Layout branch provenance

The layout branch exists and compares cleanly against its intended base `work/s760-virtual-instrument-alpha-0.1` at `db9f0b0f7dd5d44324329ddf50cca220143973ca`: one commit ahead, zero behind. The layout delta is limited to the review note/screenshots, the FM-1 surface test, `web/app.js`, `web/index.html`, `web/styles.css`, and the two new modules `web/s760-stage-fit.js` and `web/s760-knobs.js`.

Do not compare this feature branch to `main` as though `main` were its intended base. That comparison is divergent because this branch is based on the separate alpha work branch; it is not evidence that the layout commit itself contains 198 new layout commits.

## 2. Layout implementation review

- Panel geometry is now 880 × 420; the previous 1200 × 675 fixed chassis assumption is removed from this branch.
- `web/s760-stage-fit.js` is a pure geometry module. It computes a centred fit in landscape and a 90-degree rotated fit in portrait.
- `web/app.js` uses that module and schedules refits on resize, orientation change, and visualViewport resize.
- `web/s760-knobs.js` maps eight physical-style encoders to existing DOM controls through pointer drag, wheel, and arrow-key input.
- `tests/s760_fm1_surface.test.mjs` tests geometry bounds/centering, portrait rotation, the 27-key 16-white/11-black keyboard, six pages, required controls, palette and encoder actions.

The existing layout review note records 29/29 passing `npm run test:web` tests and a manual Playwright/Chromium render across six viewport sizes, including interaction checks. The new exact-branch web CI independently confirms 29/29 `npm run test:web` tests. The CI also passes syntax checks, runtime graph integrity, seven CD-ROM graph tests and the PCM/key-state/sample-packer host tests. Run #290 is green on exact code commit `b391836b15a9b8403f7fbd2494e8786503e4c005`: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52097749045

The manual six-viewport Playwright render remains repository-recorded evidence, not independently reproduced by this audit. The two committed screenshots evidence only 844×390 landscape and 390×844 portrait. The web-host workflow does not itself run Playwright or establish iOS Safari/hardware behavior.

A separate `tests/browser/s760_responsive_layout.py` exists on `main`, but is not present on this feature branch. It belongs to the different main-branch layout baseline and is not used as evidence for this 880 × 420 branch. Do not mix its 1200 × 675 assumptions or selectors into this branch's assessment.

## 3. Interspecs v0.3 versus Roland S7 SysEx v1

The authoritative generic proposal read for this comparison is `d5vnphr62h-lang/fm1-interop-specs` `main:SPEC.md` (v0.3), with its main-branch integration-boundary document and v0.3 fixtures. The Roland contract is `docs/s760-s7-sysex-protocol.md` in this repository.

### Wire discriminator and frame shape

Generic Interspecs v0.3:

```text
F0 7D 03 type msg_id seq total payload[0..16] xor_chk F7
```

Roland S7 SysEx v1:

```text
F0 7D 53 37 01 command session[3] sequence[2] slot offset[3] raw_length[2] payload_7bit crc16[3] F7
```

The two protocols share the experimental/non-commercial manufacturer placeholder `0x7D`, but their next bytes are different: generic v0.3 selects on `03`; S7 v1 selects on `53 37`. They are not byte-compatible and must not be fed into the same version parser. A future shared SysEx receive endpoint must demultiplex on the protocol identifier before invoking either parser. S7 v1 is not an implementation of generic v0.3, and generic v0.3 is not a replacement for S7.

### Integrity, payload and transfer semantics

| Property | Interspecs v0.3 | Roland S7 v1 |
|---|---|---|
| Protocol selector | `F0 7D 03` | `F0 7D 53 37 01` |
| Message type | DATA / ACK / NACK | HELLO / BEGIN / DATA / COMMIT / ABORT / ACK / NAK |
| Per-frame payload | 0–16 seven-bit bytes | Up to 192 raw bytes, 7-bit packed |
| Frame integrity | 7-bit XOR with constant `0x2A` | CRC-16/CCITT-FALSE over S7 frame fields |
| Object integrity | No object-specific checksum in generic envelope | CRC32 for complete 16 KiB slot image and CRC32 for slot payload |
| Transfer scope | Generic assembled message, maximum target-dependent and at most 2032 bytes | One complete 16 KiB slot image, logical slot 0–7 |
| Sequence | 0-based frame index, total 1–127 | 14-bit monotonically increasing session sequence |
| Duplicate handling | Reassembly duplicate rules and 8-entry/30-second completion cache | Identical last DATA replay and one completed-COMMIT replay cache |
| ACK meaning | Only after application validation and commit | ACK after S7 transaction and platform callback report success |
| Timeout/retry | Reassembly/response/retry/backoff remain open pending measurement | S7 inactivity/transport recovery and physical adapter remain platform integration work |

The generic v0.3 XOR checksum is not equivalent to S7's CRC16/CRC32. The two protocols also have different state machines, payload encodings, response formats and commit scopes. Do not reuse fixtures across them as if they were common wire vectors.

### Existing Roland parser boundary

`firmware/common/s760_s7_sysex.c` checks the complete-message prefix `F0 7D 53 37` before decoding the S7 version, command, fields or CRC. A generic v0.3 frame beginning `F0 7D 03` is therefore ignored by this S7 handler. The handler is a complete-message S7 parser; there is no generic Interspecs v0.3 parser or shared dispatcher in this Roland branch.

The generic v0.3 fixture TV-01 is used as a negative namespace test. This first firmware-side step is deliberately host-only: it asserts that a generic v0.3 frame produces no S7 response and changes no S7 transaction state. The S7 protocol test runner and S7 workflow have been extended to run this regression, and the S7 workflow push filter includes this layout branch. The web-host workflow also includes this branch.

### Exact-head CI

The first S7 workflow run (#129) failed because the new test used a header include path not resolvable from the `tests/` directory. The include was corrected to a source-relative path. The corrected run #130 passes on exact commit `b391836b15a9b8403f7fbd2494e8786503e4c005`: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52097749036

Run #130 evidence:
- Strict C99 S7 state-machine tests: pass.
- New S7 namespace-isolation regression: pass.
- Python S7 protocol/uploader suite: 20/20 pass.
- AddressSanitizer and UndefinedBehaviorSanitizer: both S7 state-machine and namespace tests pass.

The web-host run #290 on the same exact commit also passes, including 29/29 web tests. The initial failed run is retained in history; the corrected exact-head runs are green.

## 4. Explicit non-adoption and open work

- Interspecs remains a standalone proposal and fixture repository; its README and integration register say it is not a shared library and does not authorize downstream adoption.
- Roland keeps ownership of S7 slot-image transfer, slot validation, storage quiescence and the S7-specific command/state machine.
- A shared transport endpoint, if ever required, needs an explicit protocol-dispatch contract and its own tests before any generic v0.3 implementation is considered.
- The S7 physical slot adapter, verified target flash map, storage writer, target build integration and hardware acceptance remain open. No physical flash address is approved by this note.
- The placeholder manufacturer ID `0x7D` remains non-commercial/experimental; this audit does not approve a production identity.

## 5. Evidence classification

- **CI-proven on exact commit `b391836b15a9b8403f7fbd2494e8786503e4c005`:** S7 strict C99, S7 namespace isolation, 20 Python S7 tests, ASan/UBSan, 29 web tests, syntax checks, graph tests and PCM/key-state host tests.
- **Repository-recorded manual evidence:** six-viewport Playwright/Chromium render and interaction checks; not independently reproduced here.
- **Not established:** iOS Safari, Android WebView, physical FM-1 controls/audio, real USB/BLE SysEx transport, target flash mapping or flash writes.

No merge to main, firmware flash, physical storage allocation, or user-data modification was performed.

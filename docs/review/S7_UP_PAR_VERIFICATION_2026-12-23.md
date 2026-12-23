# S7 uploader and C/Python parity verification - 2026-12-23

Base: PR #7 head `579a0cae72295664e81310f2a8eab8ab44285a38` (branch `work/s7-pr6-followup-2026-12-22`, stacked on PR #4-#6). This branch adds tests and this note only; no firmware or uploader code was changed.
Environment: Linux x86_64 cloud container, gcc 13.3.0 with `-fsanitize=address,undefined`, Python 3.13. Host only. No target build, no hardware, no flash.

## Commands
- `sh tests/run_s760_s7_tests.sh` - existing 5 C checks plus 20 Python protocol tests: PASS; plus two new scripts below: PASS.
- `python3 -I tests/s760_s7_validate_parity_fuzz.py` - differential fuzz, seed 760.
- `python3 -I tests/test_s760_s7_e2e_parity.py` - Python uploader driven against the real C handler.

## Results
| ID | Status | Evidence |
|---|---|---|
| UP-01 ACK slot check | FIXED at 579a0ca | `exchange()` compares `reply_slot != slot` for every reply, including HELLO (`0x7F`). End to end: HELLO is acknowledged with slot `0x7F` by the C handler. Existing test `test_uploader_rejects_ack_slot_and_offset_mismatches`. |
| UP-02 fatal NAK offsets | REPRODUCED, low | A non-retryable NAK is raised as `device NAK status=N, offset=H` without checking that header offset and payload offset agree or match the accepted offset. It still aborts the upload, so no unsafe path was found; only the diagnosis is weaker (a malformed NAK is not reported as malformed). |
| UP-03 command correlation | REPRODUCED, design limit | Replies are matched on session and sequence only. ACK/NAK payload is status + offset and has no command echo. ABORT reuses the sequence of the failed command (observed: COMMIT seq 88, ABORT seq 88). A stale same-sequence ACK is accepted as the ABORT ACK. The uploader ignores the ABORT result, so there is no safety effect today. |
| UP-03 side effect | OBSERVED | If every COMMIT ACK is lost the device has already written the slot, but the uploader reports "no ACK for sequence 88" and fails. Retries are answered with DUPLICATE only if an ACK gets through. After that failure the ABORT is not confirmed. Per the C code an ABORT after a completed COMMIT gets a session NAK. The reply was not inspected. |
| PAR-01..05 | NO DIVERGENCE FOUND | 6,502 slot images (1,208 accepted by C): single and multiple header-field mutations to boundary values with the payload CRC recomputed, plus bit flips in payload/padding and a junk image. C `record_valid()` and Python `validate_slot()` agreed on every case. |
| Packer -> uploader -> C | PASS | Slot images from `build_slot_image()` pass `load_bank()`, are uploaded over the C handler and are written byte-identical (2 slots). |
| Lost ACKs | PASS | First ACK of every command lost: upload completes and the slot is correct. |
| NOT_SILENT | PASS | Two temporary NAKs then success: 3 COMMIT sends. Persistent NOT_SILENT: fails after 4 attempts and nothing is written. |
| SP-01..04 on this branch | STILL OPEN here | `build_slot_image()` at 579a0ca accepts float and string key values, `True` as index, store_magic -1 and 2**40, and raises raw `TypeError`/`struct.error` for None or 1.0. Fixed only on the PR #10 branch (commit c1f6de6). The two branches both edit `tools/s760_sample_pack.py`; reconcile before merging. |

## Limits of this evidence
Fuzz covers the validator, not the whole frame parser. The device harness replaces flash and quiescence with stubs. Real power loss during COMMIT, the flash map and the quiescence gate with live audio are untested. Nothing here is target or hardware evidence.

## Suggested follow-ups (not done)
1. Check header and payload offsets on every NAK and report a mismatch as malformed.
2. Do not reuse the failed sequence for ABORT, or add a command echo to ACK/NAK in a future protocol version.
3. Add a way to read the committed state of a slot, so a lost final ACK does not look like a failed upload.
4. Apply the strict integer checks from c1f6de6 to this chain's packer.

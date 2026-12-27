# S7 SysEx v1 — FM-1 dispatch and session-lifetime contract

Date: 2026-12-27  
Base: S7 protocol PR #7 head 60b7e829bd32f3d2e2bb8f77f4e69c4128e49227  
Status: **integration contract / implementation gate; no platform hook or target adapter implemented**

## 1. Scope and protocol boundary

This document defines the next safe integration slice for the existing S7 SysEx v1 portable core. It does not change S7 framing, command codes, CRCs, sequence semantics, slot-image format, or storage semantics.

S7 SysEx v1 is a custom FM-1 logical-slot transfer protocol. It is not Roland-native S-760 SysEx and is not Interspecs v0.3. The platform dispatcher must identify S7 independently and must not reinterpret or translate frames between these protocols.

The initial integration remains USB-MIDI only. The inspected Dinghy TRS MIDI parser drops SysEx, and the normal application midi_get() API does not expose it.

## 2. Single-owner dispatch is mandatory

The pinned Dinghy implementation has a USB SysEx collector and private frame get/done/send functions. Its OTA service also consumes that same frame queue. An app-side second consumer is prohibited: it can steal updater frames and cannot put unrelated frames back.

The required seam is one dispatch callback in the existing OTA service path, after a complete frame is available and before the updater decoder consumes it.

The callback contract must be equivalent to:

- Input: one complete SysEx body, excluding F0/F7, and its bounded byte length.
- Output: CLAIMED or PASS_THROUGH.
- CLAIMED only when the first three body bytes are exactly 7D 53 37.
- PASS_THROUGH leaves frame ownership and bytes unchanged for the existing updater path.
- The dispatcher releases a claimed frame exactly once.
- The S7 handler runs only on the single platform owner context.
- The S7 handler's complete F0..F7 reply is sent through the platform's existing USB SysEx wire-send path.
- The callback is disabled while OTA/updater owns the transport. Updater ownership has priority.
- UBOOT, M-UPGRADE and other updater messages remain unchanged.

A malformed frame that begins with the exact S7 prefix is still claimed by S7 and rejected by the S7 parser. A frame with a different or incomplete prefix is passed through untouched. The app must never poll the private frame queue independently.

## 3. Bounded adaptation

Dinghy supplies the body without F0/F7. The adapter reconstructs the complete S7 message in a fixed local buffer.

Before reconstruction or dispatch:

1. Check that the body length is no greater than S760_S7_FRAME_MAX - 2.
2. Check that every body byte is 7-bit clean.
3. Add exactly one F0 and one F7.
4. Pass the exact reconstructed length to s760_s7_handle().
5. Use a fixed reply buffer sized to S760_S7_FRAME_MAX.
6. If the reply cannot be queued, record a transport-send failure; do not fabricate an ACK or COMMIT success.

Do not increase the S7 frame limit to match Dinghy's larger collector buffer.

## 4. Session inactivity and lifetime policy

The portable S7 core currently has no clock or timer dependency. Timing belongs in the platform adapter and must not be added to the audio ISR.

Proposed initial policy values for host/target review:

| Policy | Value | Meaning |
|---|---:|---|
| Inactivity timeout | 10,000 ms | Abort an active transaction after no valid matching-session S7 activity |
| Maximum transaction lifetime | 600,000 ms | Abort an active transaction even if activity continues |
| Clock | monotonic 32-bit milliseconds | Wrap-safe elapsed-time comparison |

The inactivity timestamp is refreshed only by a structurally valid S7 frame for the active session that reaches the S7 owner. Unrelated MIDI, updater traffic, malformed S7 frames, and traffic for another session must not keep an abandoned transaction alive.

Elapsed time must be computed with unsigned subtraction, e.g. (uint32_t)(now_ms - then_ms) >= limit_ms, so 32-bit clock wrap is handled. The maximum lifetime is measured from accepted BEGIN and is not extended by DATA or duplicate retries.

These values are policy defaults, not hardware-validated timings. The host uploader's current per-exchange timeout/retry behavior must remain independently bounded.

## 5. Timeout and disconnect cleanup

A timer callback or USB disconnect callback must not call s760_s7_abort() directly. Both must post an abort event to the same serialized owner executor that calls s760_s7_handle().

Owner-context processing:

1. Coalesce duplicate timeout/disconnect events for the same active transaction.
2. Re-check the active session and the reason against current state.
3. Call s760_s7_abort() once from the owner context.
4. Clear adapter-side session timestamps and pending state.
5. Keep flash untouched; timeout/disconnect cleanup is RAM-transaction cleanup only.
6. Permit a new BEGIN only after the owner has completed cleanup and the adapter is back in a known idle state.

If the owner-event queue is full, the adapter must not call abort from the callback as a fallback. It must latch a transport fault / admission-closed state, stop accepting new S7 BEGIN frames, and retry posting the cleanup event from a safe owner-side service point. This prevents a race with a concurrent handler or storage callback.

If USB disconnects during a transaction, cleanup is queued immediately; do not wait for the inactivity timeout.

If reply transmission fails after a valid DATA or COMMIT request, the transaction state is not rolled back. Host retries rely on the protocol's existing duplicate DATA and completed-COMMIT idempotency rules. The adapter must not report transfer success locally unless a valid device ACK was actually queued and the host received it.

## 6. Fail-closed storage boundary

This integration slice must leave storage_quiesce, storage_restore, and write_slot callbacks unset or explicitly unavailable. HELLO and safe pre-commit protocol handling can be tested, but COMMIT must never report successful storage completion without an approved writer and verified readback.

No flash address, physical slot map, Dinghy store identity, erase routine, or write primitive is introduced here. The historical candidate range remains unapproved.

## 7. Required test matrix before target integration

| Test | Expected result |
|---|---|
| Exact S7 prefix + valid HELLO | S7 claims frame; one ACK reply |
| Exact S7 prefix + truncated/malformed frame | S7 claims and rejects; no out-of-bounds access |
| Body length above S7 bound | Rejected before reconstruction |
| Any body byte above 0x7F | Rejected before S7 handler |
| Non-S7 SysEx body | Passed unchanged to updater |
| Updater special command | Reaches updater byte-for-byte unchanged |
| OTA/update session active | S7 hook suppressed; updater retains ownership |
| S7 reply queue full/send failure | No synthetic ACK; state remains protocol-defined |
| Valid BEGIN then idle timeout | Owner queues and processes one ABORT; staging discarded |
| Valid BEGIN then disconnect | Immediate owner-context ABORT; staging discarded |
| Repeated timeout/disconnect event | Idempotent cleanup; no double abort race |
| Abort-event queue full | Admission closed; no direct callback abort |
| Continuous DATA beyond maximum lifetime | Owner aborts at lifetime cap |
| Clock wraps during active session | Elapsed-time checks remain correct |
| COMMIT with storage callbacks absent | Fails closed; no success ACK |
| Existing updater regression suite | Unchanged behavior |

Host tests should exercise the portable adapter/dispatcher contract with fake queue ownership and a fake monotonic clock. Target validation must separately confirm the actual OTA-service hook placement against the exact pinned Dinghy revision.

## 8. Implementation gates

Before any firmware integration:

1. Pin the exact Dinghy source revision used by the target build and re-audit the OTA service call path.
2. Implement the dispatcher hook inside that service path; do not add a competing queue consumer.
3. Add host tests for dispatch ownership, malformed frames, timeout, disconnect, queue-full, and updater non-interference.
4. Compile the target with the hook disabled and enabled; verify no change to updater behavior.
5. Only after transport is proven, separately review storage identity, flash map, quiescence, readback and power-loss behavior.

No flash writer, firmware flash, physical flash write, merge, or license change is authorized by this contract.

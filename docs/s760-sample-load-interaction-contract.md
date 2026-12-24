# S-760 sample-load interaction contract

**Status:** Request-state module and main-loop adapter scaffold implemented; not wired to controls; not hardware-validated  
**Version:** 0.1  
**Scope:** Main-loop sample-slot selection and publication on FM-1  
**Project:** Roland S-760 × FM-1 only

## 1. Purpose

Define the interaction and state contract for loading one of the eight internal FM-1 sample slots into the inactive S-760 sample bank. This document deliberately does not assign a physical key, button, encoder, long-press, or MIDI message. Existing FM-1 controls retain their current behavior until a separate mapping decision is explicitly approved.

The existing loader remains a private main-loop helper. This contract is a design and test boundary, not authorization to expose it in the UI.

## 2. Current implementation boundary

The current loader:

1. Rejects calls when the platform flash layer is unavailable or the slot index is outside `0..NSLOT-1`.
2. Reads and validates the outer SLOT header.
3. Reserves the inactive bank and obtains its generation-tagged staging buffer.
4. Calls the pinned Dinghy `slot_load()` to re-check the record and validate its CRC.
5. Parses the S7PG payload into the inactive bank.
6. Enters a short IRQ-masked critical section, checks that the PCM queue is empty and all PCM voices (including release tails) are silent, then commits the bank pointer.
7. Restores IRQ state on every critical-section exit. On failure it cancels only the matching staging generation.

Flash reads, CRC validation and S7PG parsing must remain outside the critical section.

## 3. Proposed request contract

A future UI adapter may submit a request only from the normal main loop:

```c
typedef enum {
    S760_LOAD_IDLE = 0,
    S760_LOAD_PENDING,
    S760_LOAD_BUSY,
    S760_LOAD_SUCCEEDED,
    S760_LOAD_FAILED
} s760_load_status_t;

typedef struct {
    uint8_t requested_slot; /* 0..7 */
    uint8_t status;
    uint8_t error;
    uint32_t request_id;
} s760_load_request_t;
```

The request-state API is implemented in `firmware/common/s760_sample_load_request.[ch]` and included in host tests and the PI32v2 link probe. The FM-1 translation unit owns one request object and exposes private main-loop adapter functions in the Dinghy loader include. No UI action calls these functions yet. A request is copied into main-loop-owned state; the audio ISR never reads or mutates this request structure.

### Request acceptance

- Accept only slot indices 0 through 7.
- Accept at most one outstanding request.
- Reject a second request while one is pending or executing; do not silently replace it.
- A request does not imply immediate publication. The loader may wait for audio quiescence.
- The active bank remains available until a successful atomic publication.
- Never clear, overwrite or partially publish the active bank on load failure.

## 4. State transitions

| Current state | Event / condition | Next state | Required behavior |
|---|---|---|---|
| IDLE | Valid request | PENDING | Capture slot and request ID |
| IDLE | Invalid slot | FAILED | Report invalid-slot error; no flash access |
| PENDING | Main loop starts load | BUSY | Perform bounded validation and staging |
| BUSY | Header, flash, CRC or parser failure | FAILED | Cancel matching staging generation; retain active bank |
| BUSY | Queue non-empty or voices active | FAILED / retry policy TBD | Do not publish; never force-stop voices |
| BUSY | Quiescent and commit succeeds | SUCCEEDED | Publish new bank and generation |
| SUCCEEDED / FAILED | UI acknowledges result | IDLE | Clear result only; do not alter active bank |

**Open decision:** whether a busy engine causes a terminal BUSY result (caller may retry) or leaves the request pending for a bounded number of main-loop passes. The first implementation should prefer terminal BUSY with explicit retry by the caller; it must not spin, block, or wait inside a flash/IRQ critical section.

## 5. Error taxonomy

The future adapter should distinguish at least:

- `INVALID_SLOT`: slot index outside the platform slot range.
- `FLASH_UNAVAILABLE`: Dinghy storage layer not initialized.
- `HEADER_INVALID`: outer magic or payload length invalid.
- `FLASH_READ_FAILED`: slot read failed.
- `CRC_MISMATCH`: Dinghy slot loader rejected the record CRC.
- `BANK_UNAVAILABLE`: inactive bank could not be reserved.
- `PAYLOAD_TOO_LARGE`: payload exceeds staging capacity.
- `S7PG_INVALID`: S7PG parser rejected the payload.
- `AUDIO_BUSY`: queue not empty or voices/release tails active.
- `COMMIT_REJECTED`: generation/state or commit precondition failed.

Do not expose raw flash addresses or internal pointers in UI messages. Keep diagnostic codes available for logs/tests.

## 6. Ownership and concurrency invariants

1. Main loop is the only request producer and loader executor.
2. Audio ISR remains the sole PCM engine mutator and queue consumer.
3. The queue is SPSC: main loop producer, audio ISR consumer.
4. Sample descriptors and PCM bytes referenced by queued Note On commands or active voices must remain immutable and resident until all references retire.
5. Publication is permitted only with queue empty and all voices silent, including release tails.
6. Queue-empty and voice-silence checks plus pointer publication are one IRQ-masked critical section using the pinned Dinghy `irq_save()/irq_restore()` pair.
7. The helper is main-loop-only and may be called only with interrupts enabled. Never call from an ISR or an already IRQ-masked context.
8. No flash I/O, CRC, parser work, allocation, UI drawing, MIDI, waiting or retry loop inside the critical section.
9. Every critical-section exit restores IRQ state before staging cancellation or any other work.
10. A failed or stale generation cannot cancel or publish another request's staging bank.

## 7. UI behavior requirements (not a mapping)

When a future approved control mapping exists, the UI should:

- show the selected slot separately from the active sample slot;
- show PENDING/BUSY/SUCCESS/FAILED without implying that selection equals successful load;
- retain the previously active sample after a failed load;
- never trigger a load from a musical key Note On;
- never steal a 27-key musical note or change existing button/encoder semantics implicitly;
- require a deliberate, documented user action to request a load;
- avoid automatic repeated retries.

No physical control is assigned by this document.

## 8. Required tests before wiring

### Host contract tests

- slot indices 0 and 7 accepted; -1/8 rejected before flash access;
- duplicate request rejected while one request is outstanding;
- invalid header, read failure, CRC failure and parser failure retain the active bank;
- failed load cancels only its matching staging generation;
- stale generation cannot publish or cancel a newer staging generation;
- queue non-empty blocks publication;
- active voice and release-tail states block publication;
- successful publication changes the active bank only after all preconditions pass;
- IRQ save/restore is balanced on success and every failure path;
- critical section does not include flash reads, CRC or parsing;
- request state is main-loop-owned and never accessed by the audio ISR.

### Target evidence

- compile/link against the pinned Dinghy source and PI32v2 toolchain;
- inspect linker map and disassembly for the publication barrier;
- no-flash hardware test of UI state transitions before any physical flash write;
- verify actual audio quiescence behavior and callback timing on hardware.

## 9. Implementation checkpoint\n\nImplemented request lifecycle: IDLE → PENDING → BUSY → SUCCEEDED/FAILED → IDLE after acknowledgement. Duplicate submissions are rejected while a request is outstanding; slot bounds are checked before execution; completion outside BUSY is ignored. The executor adapter preserves the existing loader's fail-closed behavior and reports a generic load failure at this stage. Fine-grained loader error classification (flash unavailable, header, CRC, parser, audio busy and commit rejection) remains open.\n\nHost tests cover slot boundaries, duplicate requests, invalid request data, legal and illegal transitions, success, failure, acknowledgement and ignored out-of-state completion. The target build links the request-state module. These are contract tests and a non-flashing compile/link check, not hardware evidence.\n\n## 10. Explicit non-goals and approval gates

This contract does not implement a UI control mapping, does not call the loader from `app_main()`, does not write physical flash, does not flash firmware, and does not change licenses.

Before wiring the request adapter to controls, obtain explicit approval for:
- the exact control gesture and the control's existing function that would be affected;
- whether loading is immediate or requires a confirmation screen;
- busy behavior (terminal BUSY/retry versus bounded pending);
- visible slot numbering (zero-based internal index versus one-based user label).

## 11. Repository note

Added as a design-only checkpoint after the IRQ-safe loader publication barrier and target-build verification. No firmware behavior or control mapping changed.
\nThe request adapter is intentionally not called from `app_main()` and no physical control mapping has been introduced. The next code increment should add fine-grained error reporting and host tests that exercise the adapter together with the mocked Dinghy loader, before any UI wiring.\n
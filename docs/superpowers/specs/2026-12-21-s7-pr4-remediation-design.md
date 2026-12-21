# S7 PR #4 remediation design

Date: 2026-12-21
Base: `667ffa998facaa0d23cff0c24d29e27ee293ab4a`
Branch: `work/s7-pr4-remediation-2026-12-21`

## Intent
Close protocol-level defects without adding a target flash adapter or claiming hardware readiness.

## Approaches
1. Keep the boolean silence callback and add another check: rejected because the TOCTOU race remains.
2. Add synchronous storage-quiescence acquire/restore callbacks with explicit lifecycle states: selected because the platform can atomically gate Note On and the core can fail closed.
3. Add a target flash adapter: rejected for this phase because platform API, licensing, hardware safety, and toolchain validation remain open.

## Goals
- Bound BEGIN sequence so all 86 DATA frames and COMMIT fit in the 14-bit sequence space.
- Specify timeout rollback, uncertain quiesce, restore, and failed-restore behavior.
- Apply identical S7PG v1 raw 24.8 bounds and sentinel rules in packer, uploader, and C validator.
- Validate ACK slot, header offset, and payload offset.
- Bound ZIP/JSON ingestion.
- Reject noncanonical 7-bit high-map and CRC16 upper bits identically in C and Python.
- Define strict ABORT payload/offset/sequence behavior with lost-ACK recovery.

## S7PG v1 loop semantics
All five loop-position fields are unsigned 32-bit 24.8 values. Maximum legal coordinate is `frames << 8`, calculated only after proving `frames <= UINT32_MAX / 256`. Start point is in `[0, frames << 8]`. Sustain and release loops are disabled only by `(0,0)`; otherwise `0 < start < end <= frames << 8`. Half-zero pairs are invalid.

## ABORT semantics
ABORT requires an empty payload and zero offset. Its sequence must be within the inclusive interval from the transaction's BEGIN sequence through the current next-expected sequence. This permits abort after a lost BEGIN or most-recent DATA ACK without allowing a sequence outside the active transaction. ABORT cannot clear FAULTED; only a controlled platform reset after the platform independently restores a safe state may recover that latch.

## Storage lifecycle
The core tracks NORMAL, QUIESCE_REQUESTED, QUIESCED, STORAGE_ACTIVE, RESTORE, NORMAL. Quiesce returns 1 for acquired, 0 for timeout after cancelling the request and reopening Note On admission, or -1 for uncertain/error. Uncertain/error and all post-acquire paths enter RESTORE. Failed restore latches FAULTED and prevents future storage commits. Timeout is the only direct return to NORMAL, under the callback's rollback guarantee.

## Non-goals
No flash adapter, physical flash access, hardware writes, firmware flashing, merge, deployment, license change, or Dinghy GPL source inclusion. No PI32v2 target-build or hardware validation claim.

## Remaining platform responsibility
The real callback must atomically gate Note On, account for active voices and release tails, and safely restore audio/MIDI. The always-true `s760_voices_silent()` placeholder remains prohibited for physical integration.

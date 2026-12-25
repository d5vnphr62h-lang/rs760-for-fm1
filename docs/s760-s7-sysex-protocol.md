# S7 SysEx slot-transfer protocol — design and implementation contract

Date: 2026-12-21  
Protocol: S7 SysEx v1  
Status: protocol design checkpoint; platform adapter and hardware validation remain open.  
Scope: offline transfer of complete 16 KiB S-760/FM-1 slot images to eight logical sample slots; physical slot mapping remains provisional pending target validation.

## 1. Safety boundary

The wire protocol carries a **logical slot number 0..7**, never a flash address. The firmware platform adapter must map that number to exactly four 4 KiB sectors in a separately verified target range. The historical candidate `0x97000..0xB6FFF` is **not approved for implementation** and must not be treated as an allocated or validated flash region:

Candidate formula for investigation only: `slot_address = 0x97000 + slot_index * 0x4000`

No wire field can select settings (`0xFC000`), blobs (`0xF4000`), OTA staging (`0xE0000..0xE4FFF`), or the unallocated gap. The handler API intentionally exposes `write_slot(slot, ...)`, not `write(address, ...)`. The eventual adapter must independently range-check `slot < 8`, verify the real flash map and sector boundaries against target documentation/linker output, and perform readback verification. No physical flash address is approved by this protocol document.

BEGIN only stages a transaction in RAM; it does not request silence or storage access. Immediately before COMMIT, the core uses the storage-quiescence contract below. The existing unconditional `s760_voices_silent()` placeholder (always returns 1) remains explicitly unsuitable for physical integration. No flash call is permitted from the audio ISR.

## 2. Wire envelope

Each packet is one complete MIDI SysEx message:

\`F0 7D 53 37 | version | command | session[3] | sequence[2] | slot | offset[3] | raw_length[2] | payload_7bit | crc16[3] | F7\`

All bytes between F0 and F7 are 7-bit safe. Multi-byte integer fields are big-endian groups of 7-bit digits. \`payload_7bit\` uses groups of up to seven raw bytes: one high-bit map byte followed by the seven low-seven-bit bytes. CRC16 is CRC-16/CCITT-FALSE (poly \`0x1021\`, init \`0xFFFF\`, no reflection, xorout 0), calculated over \`version\` through the final encoded payload byte. The CRC itself is represented as three 7-bit digits; the five unused upper bits of that 21-bit field must be zero (decoded value must fit uint16). For a final payload group shorter than seven bytes, all unused high-map bits must also be zero. C and Python reject noncanonical encodings even when the decoded low-order value would otherwise match.

Constants:
- Manufacturer placeholder: \`0x7D\` (educational/non-commercial SysEx ID; not a production/commercial manufacturer identity).
- Protocol identifier: ASCII \`S7\` (\`0x53 0x37\`).
- Version: \`1\`.
- Session: non-zero 21-bit random identifier.
- Sequence: 14-bit monotonically increasing per session; no wrap is permitted. For the fixed 16 KiB image and 192-byte DATA maximum, exactly 86 DATA frames plus one COMMIT follow BEGIN. Therefore BEGIN sequence must be at most **16296** (= 16383 − 86 − 1). Values 16297 and 16383 are rejected.
- Slot: \`0..7\`; HELLO may use \`0x7F\`.
- Offset: 21-bit byte offset within one 16 KiB image.
- Maximum DATA payload: 192 raw bytes (maximum complete packet remains below 256 bytes).

## 3. Commands

| Command | Code | Payload / rules |
|---|---:|---|
| HELLO | \`0x01\` | Empty. Checks protocol framing/version and returns ACK. |
| BEGIN | \`0x02\` | Six raw bytes: image length \`uint16 LE\` (=16384), image CRC32 \`uint32 LE\`. Offset must be zero. Starts one slot transaction. |
| DATA | \`0x03\` | 1..192 raw image bytes. Offset must equal the next expected byte. |
| COMMIT | \`0x04\` | Empty; offset must be 16384. Validates image and asks the platform adapter to write/readback the selected slot. |
| ABORT | \`0x05\` | Empty. Discards the in-RAM staging transaction. |
| ACK | \`0x70\` | Four raw bytes: status \`uint8\`, accepted offset \`uint24\` big-endian. |
| NAK | \`0x71\` | Same payload shape; status explains rejection. |

ACK status \`0\` is success; \`1\` is an idempotent duplicate. Error statuses are defined in \`s760_s7_sysex.h\`.

## 4. Transaction and recovery semantics

1. Host validates the complete \`.s7bank\` archive before opening a MIDI port. It checks bank format/version, one-to-eight slots, exact 16 KiB image sizes, outer magic, payload length, payload CRC32, and erased (\`0xFF\`) padding.
2. HELLO establishes protocol presence. BEGIN is accepted when the slot is 0..7, the staging buffer is at least 16 KiB, and the declared image length is exactly 16 KiB. BEGIN only reserves RAM staging; it does not gate audio or access flash.
3. Firmware receives DATA strictly in increasing offset order into a 16 KiB RAM staging buffer. It does not erase flash while receiving. A repeated last DATA frame with the same sequence, offset, length, and bytes is ACKed as a duplicate. Conflicting duplicates, gaps, overlaps, stale sequence numbers, or out-of-range offsets are rejected.
4. A repeated identical BEGIN is ACKed while the same transaction remains active. A repeated COMMIT after a successful commit is ACKed from a one-entry completed-transaction cache, making lost ACK recovery safe.
5. COMMIT checks complete length, full-image CRC32, expected outer record magic, payload length, payload CRC32, and all-\`0xFF\` padding. It rechecks voice silence, then calls the slot-only platform callback.
6. The platform callback must erase/write only the selected four sectors and verify the full image by readback before reporting success. The handler does not accept or calculate a flash address from host input.
7. On disconnect/reset before COMMIT, no flash erase has occurred; the previous slot image remains intact. The incomplete RAM transaction is discarded on reset or by an inactivity timer that queues a serialized `s760_s7_abort()` request on the protocol owner context. Host restarts from BEGIN.
8. ABORT is accepted only for the active session and matching slot, with an empty payload, zero offset, and sequence between the original BEGIN sequence and current next-expected sequence, inclusive. This bounded range permits recovery if the BEGIN or most recent DATA ACK was lost. Wrong-slot ABORT returns `ERR_SLOT`; non-empty payload returns `ERR_LENGTH`; nonzero offset returns `ERR_OFFSET`; stale/future sequence returns `ERR_SEQUENCE`; and stale-session ABORT returns `ERR_SESSION`. Rejected ABORT frames do not change staging or the completed-transaction cache. A valid ABORT discards the RAM transaction and flash remains untouched. ABORT cannot clear the FAULTED latch. `s760_s7_init()` is boot-time initialization only, not a runtime recovery hook; it must never be called to clear FAULTED. Recovery requires a controlled platform reset after the platform has independently restored and verified a safe state.

**Power-loss limitation:** once COMMIT begins, a power failure during sector erase/program may invalidate the selected slot. The eight-slot map has no spare journal sector in this design, so v1 does not promise preservation of the old contents across power loss during COMMIT. A future dual-bank/journal design would be needed for that stronger guarantee. A host retry can restore the slot after reboot.

## 5. Slot image validation

The transferred image is the existing 16 KiB slot image produced by \`tools/s760_sample_pack.py\`. The packer checks the opened source ZIP's compressed file size before passing its handle to \`zipfile.ZipFile\`, limiting the archive to **512 MiB** before central-directory parsing. It additionally limits the central directory to 10,000 entries and aggregate uncompressed member size to 512 MiB; selected WAV inputs are individually bounded. These checks constrain archive parsing and extraction, but do not make arbitrary untrusted archives safe against every parser/runtime defect.
- bytes 0..3: little-endian \`SLOT_MAGIC ^ STORE_MAGIC\` (\`0x64797B00\` for current constants);
- bytes 4..7: payload length, little-endian, maximum 16,372;
- bytes 8..11: CRC32 of payload, little-endian;
- bytes 12..(12+length-1): payload (currently S7PG v1 draft);
- remaining bytes: \`0xFF\`.

S7PG v1 stores five unsigned 32-bit 24.8 positions at image offsets 32, 36, 40, 44, and 48: start point, sustain start/end, and release start/end. The maximum legal coordinate is `frames << 8`; validators first require `frames <= UINT32_MAX / 256` before shifting. Start point is in `[0, frames << 8]`. A sustain or release loop is disabled only by the exact `(0,0)` pair; otherwise it must satisfy `0 < start < end <= frames << 8`. Half-zero pairs are invalid. These rules are identical in the packer, uploader, and C record validator.

CRC32 uses the same reflected IEEE/zlib algorithm (\`zlib.crc32\`). The host and firmware independently validate it. S7PG playback compatibility is not implied by successful slot transfer.

## 6. Storage-quiescence contract

The portable core tracks `NORMAL → QUIESCE_REQUESTED → QUIESCED → STORAGE_ACTIVE → RESTORE → NORMAL`. The platform supplies two callbacks; the core never treats a silence observation as a lock.

- `storage_quiesce(user, timeout_ms)`: return 1 only after atomically blocking new Note On admission and confirming all active voices and release tails are silent. Return 0 only after cancelling the request and reopening Note On admission on timeout. Return -1 if the gate state is uncertain; the core routes this through RESTORE and never assumes NORMAL.
- `storage_restore(user)`: return 1 only after audio/MIDI admission is fully restored. On failure it must leave the platform in its safest gated/muted state; the core latches `FAULTED` and rejects later BEGIN/COMMIT operations.
- Every successful quiesce is followed by RESTORE whether the writer succeeds or fails. An uncertain quiesce result also invokes RESTORE. Failed restore is reported as `ERR_RESTORE`, not success or NORMAL. Timeout is the sole direct return to NORMAL because the callback contract requires rollback before returning; the complete RAM-staged image remains available for a later COMMIT retry.
- Storage write is synchronous; ABORT applies only before COMMIT enters QUIESCE_REQUESTED.
- The platform must serialize every call to `s760_s7_handle()` and `s760_s7_abort()` through one owner task or lock. MIDI receive, inactivity timers, disconnect handlers, and storage callbacks must enqueue abort requests rather than call the API concurrently or re-entrantly. The core ignores a re-entrant abort while storage state is `QUIESCE_REQUESTED`, `QUIESCED`, `STORAGE_ACTIVE`, or `RESTORE`; this guard is defense in depth and does not replace platform serialization.
- No physical adapter is implemented by this change.

## 7. Firmware integration contract

The portable core (\`firmware/common/s760_s7_sysex.c\`) owns framing, 7-bit decoding, CRCs, session/sequence validation, staging, record validation, and command state. It has no Dinghy dependency and no direct flash calls.

Current integration audit (25 Dec 2026): the checked-in `firmware/fm1/s760_fm1_app.c` polling loop calls `midi_get(&st, &d1, &d2)` and handles Note On/Note Off messages only. This interface exposes three-byte channel-message fields; the application contains no call to `s760_s7_handle()`, no SysEx byte-stream reassembly, and no serialized S7 owner context. The repository's platform verification record also states, based on the inspected upstream Dinghy `platform.c` / `dinghy.c`, that updater SysEx does not reach the application. Therefore the portable S7 core is **not connected to the FM-1 application MIDI receive path**, and simply adding a call beside `midi_get()` cannot provide a working S7 transport. The host protocol tests do not close this integration gap. Before implementation, the exact pinned platform source must establish a supported application-level SysEx ingress (or a deliberately reviewed platform change must add one without breaking updater ownership). No such API is currently verified in this repository.

The target wrapper must provide:
- an atomic quiescence implementation that blocks new Note On events, counts active voices and release tails, and safely cancels on timeout;
- a `write_slot()` adapter with a closed slot-index allow-list, verified target flash map (not the historical candidate above), sector boundary checks, no settings/blob access, safe IRQ/flash sequencing, and readback verification;
- MIDI SysEx receive routing outside the audio ISR;
- timeout policy that queues a serialized `s760_s7_abort()` request on inactivity timeout/link loss;
- explicit integration with backup-stop / voice mute before any storage write.

Do not wire the current \`s760_voices_silent()\` placeholder to this API. Do not copy or link Dinghy's GPL-3.0-only \`kit_backup.h\`.

## 8. Host uploader

\`tools/s760_s7_upload.py\` validates \`.s7bank\` before connecting, emits protocol frames, waits for ACK/NAK, retries unacknowledged packets, checks ACK slot, header offset, and payload accepted-offset fields for HELLO/BEGIN/DATA/COMMIT, and transfers slots in bank order. A COMMIT NAK is retryable only for \`ERR_NOT_SILENT\`; before retrying, the uploader also requires both NAK offset fields to equal the full accepted slot length (16,384 bytes). It uses optional \`mido\` + \`python-rtmidi\` for a duplex MIDI port. The uploader is not an iOS browser uploader; the iPhone/WebMIDI limitation remains.

## 9. Test gates

Host tests cover 7-bit packing, canonical unused high-map bits, canonical 16-bit CRC encoding, frame round trips, CRC rejection, malformed slot images, padding, sequential bounded transfer, duplicate DATA handling, invalid slot rejection, offset rejection, strict ABORT shape/sequence, non-silent rejection, corrupted image rejection, and no flash callback on rejected transactions.

Still required before hardware use:
- connect the firmware handler to the selected Dinghy/Felucca MIDI SysEx receive path;
- implement and independently audit the slot-only flash adapter;
- prove actual engine-silence accounting;
- test timeout, disconnect, reset, and power-loss recovery on a hardware test unit;
- verify real SysEx transport and MIDI packet limits on the chosen host/interface;
- assign a production-appropriate SysEx manufacturer ID before non-commercial placeholder \`0x7D\` is replaced for a distributable product;
- PI32v2 target build, RAM map, flash map and timing validation.

No firmware was flashed, no flash region was allocated, and no GPL helper was copied by this protocol implementation.

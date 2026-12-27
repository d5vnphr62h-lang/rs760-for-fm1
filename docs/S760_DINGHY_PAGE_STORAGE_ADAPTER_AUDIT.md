# S-760 FM-1 page-storage adapter audit

**Status:** Source audit complete; no page-storage adapter implemented. This is an integration gate, not hardware evidence. No flash writes, firmware flash, merge, or storage-map changes were performed.

## 1. Pinned Dinghy read path

The target probe pins Dinghy commit `14cda7a85d867d9fce7fdc1359b811866cad360e`.

In `firmware/src/platform.c`, the platform-local `st_read(off, dst, n)` helper:
- reads in chunks of at most 256 bytes using `fl_read_ram`;
- wraps each chunk read in `irq_save()` / `irq_restore()`;
- returns zero only when all chunks succeed, and a nonzero error on failure;
- is a static platform implementation detail, not a public storage callback exported by a separate header.

The Dinghy `area_load()` helper reads the 12-byte record header, checks magic and exact requested length, reads the payload, then validates the outer CRC32. `slot_load()` applies this to one of eight logical sample slots. The existing S-760 wrapper's `s760_load_sample_slot()` uses that path and only publishes a parsed S7PG slot after all checks pass.

A future wrapper around `st_read()` could translate its zero-success convention into the page-consumer contract (return exact byte count on success, negative on failure). However, the current static linkage means that wrapper must live inside the same platform translation unit/include context. It must not bypass `area_load()` for existing S7PG slot records.

## 2. Storage-map boundary

The pinned Dinghy `store.h` defines the FM-1 sample-slot region as:
- `SLOTS_AT = 0x97000`;
- `NSLOT = 8`;
- `SLOT_SECT = 4`;
- total slot region = 8 × 4 × 4096 = 131072 bytes (128 KiB), ending at `0xB7000` exclusive.

That region is already owned by Dinghy's eight logical slot records. It is not free space for a second, overlapping page store. The existing slot record format is `[magic][length][CRC32][payload]`; the S-760 fork uses its own `STORE_MAGIC` identity and validates the record before parsing S7PG.

The directory parser's `storage_offset` field is currently only decoded, range-checked for 32-bit overflow, and checked for overlap with other page extents. It does not define or enforce a physical base address, a permitted flash region, a bank identity, or a mapping to the existing slot records. The golden vector uses offsets 0 and 1024, which is not sufficient to establish target address semantics.

## 3. Missing integration contract

Before writing a target adapter, the project needs an owner-approved answer to all of the following:

1. Where are S7DR directory bytes stored, and how is the directory selected for a bank?
2. Where are page payload bytes stored? Are offsets relative to a bank payload base, a logical slot, or an absolute flash address?
3. How does the directory identify the exact bank/slot generation so stale metadata cannot address a replacement bank?
4. How are page extents constrained to the approved region and prevented from overlapping record headers, other slots, calibration, settings, OTA, or protected ranges?
5. What is the maximum total page-store size and the worst-case read latency under audio/UI/MIDI load?
6. Is the data written by an existing, validated host transfer path, or does a new storage format/writer need a separate design and approval?

No adapter should accept a raw `storage_offset` from untrusted directory data and pass it directly to `st_read()`. The directory parser's arithmetic validation is not a physical flash allow-list.

## 4. Relationship to the current packer and loader

The current `tools/s760_sample_pack.py` creates one complete 16 KiB S7BANK slot image per selected sample. It does not create S7DR directories or a separate page-payload region. The existing target loader consumes those logical slot images through Dinghy's `slot_load()` path and parses S7PG.

Consequently, the new page request queue, consumer, and cache are still a reference path only. They are not compatible with the current slot packer by implication, and must not be wired to the existing slot area until a formal on-flash layout and ownership contract is approved.

## 5. Safe next step

Keep the queue/consumer/cache host-tested and target-compiled as isolated components. The next design artifact should define an S7DR bank container and its physical storage mapping, with explicit region bounds and bank-generation semantics. Only after that contract is reviewed should a read-only target adapter be added. Any writer, flash erase/program operation, or change to Dinghy's existing slot ownership remains a separate approval gate.

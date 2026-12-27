# S-760 FM-1 page-storage adapter audit

**Status:** Source audit complete; no page-storage adapter implemented. Owner selected Option A as the preferred logical architecture. Cross-firmware audit has since rejected the apparent 0xB7000–0xE0000 gap as unsafe; no generally safe internal FM-1 allocation is established. This is an integration gate, not hardware evidence. No flash writes, firmware flash, merge, or storage-map changes were performed.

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


## 6. Owner decision worksheet: physical mapping alternatives

This section records alternatives for review only. **No option is selected or authorized by this document.** The S7BC host container's payload-relative offsets must not be interpreted as physical flash addresses.

| Option | Concept | Main benefit | Main cost / unresolved risk |
|---|---|---|---|
| A. Dedicated platform-managed bank area | Dinghy allocates a new, explicit storage object or region for S7BC banks; the adapter maps a validated bank-relative offset into that region. | Clean separation from existing S7PG slots; straightforward bank-level bounds and generation checks. | Requires platform ownership and a documented flash map change; available capacity, erase geometry, OTA/settings/calibration exclusions, and power-loss-safe replacement are unknown. |
| B. Existing logical slot records as page containers | Store selected page groups in existing Dinghy logical slot records, retaining each record's outer header and CRC. | Reuses the existing validated slot read/write abstraction. | Eight slots are already owned by the current sample-slot model; capacity and multi-page grouping are constrained; compatibility and slot allocation policy need explicit approval. |
| C. External host container with staged internal slot loading | Keep S7BC in the host/library and transfer a selected sample or page group into an existing internal slot before use. | Avoids allocating a new persistent target bank region. | Does not provide direct random-access paging from S7BC on target; requires a separately specified transfer/staging contract and may not meet the intended streaming/cache behavior. |
| D. Other platform-managed object | Use a distinct storage abstraction if Dinghy already has, or later adds, a suitable object store. | May avoid binding S-760 to raw flash layout. | No such public abstraction has been established by the current source audit; availability, capacity, lifecycle, and atomicity are unknown. |

### Decisions required before a target adapter

1. **Storage ownership:** Which option is approved, and which component owns allocation, erase, write, read, and recovery?
2. **Capacity:** What are the maximum directory, payload, and total bank sizes? Is the limit per bank or across active and inactive banks?
3. **Address model:** Confirm that S7DR offsets are bank-payload-relative. Define the single trusted translation from bank-relative offset to the approved platform object; never accept an absolute address from the container.
4. **Bank identity and generation:** Define how directory and payload are bound to the same bank generation, how stale metadata is rejected, and where the trusted generation token originates.
5. **Replacement and recovery:** Define active/inactive bank selection, commit point, interrupted erase/write behavior, rollback, and boot-time recovery. These are design requirements only; no writer is authorized here.
6. **Compatibility:** State whether existing S7PG slot records remain fully supported and whether any existing logical slot can be reassigned without data loss.
7. **Runtime constraints:** Set maximum read size, chunk size, latency budget, and behavior on read failure while audio, UI, and MIDI work are active.
8. **Transport:** Confirm whether the current host transfer protocol can deliver the approved representation or whether a separate protocol revision is required.

### Current recommendation boundary

The source evidence supports only a **host/package validator** at present. It does not establish free flash capacity, a safe target region, a bank replacement protocol, or a target-visible storage API. Therefore no target adapter, physical address constant, slot reassignment, writer, or flash operation should be implemented until the owner selects and approves the mapping and its lifecycle contract.


## 7. Option A decision and cross-firmware conclusion

The owner selected **Option A: a distinct platform-managed S7BC bank object**, separate from the existing eight Dinghy S7PG slots. This selects the logical architecture only; it does not allocate a physical range or authorize a Dinghy platform patch.

A follow-up cross-firmware audit found that the apparent gap 0xB7000–0xE0000 is occupied by Felucca user samples and preset banks, and adjacent/other regions overlap Felucca autosave, M-VAVE V15 update staging, FM6 voice-bank, stock VM/BTIF and other community firmware data. The FM-1 community flash-storage documentation explicitly warns that maps differ by firmware and that gaps cannot be presumed free. The earlier 164 KiB estimate and two-20-sector A/B bank sizing scenario are withdrawn.

**Current conclusion:** Option A is physically blocked until an exact supported firmware/bootloader baseline is chosen, a complete versioned flash ownership map is obtained, and a backup/migration/rollback contract is approved. No physical address, allow-list extension, slot/blob reassignment, writer, erase/program path or target adapter is authorized or implemented.

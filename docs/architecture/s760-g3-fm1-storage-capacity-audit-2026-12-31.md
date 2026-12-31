# S-760 G3 FM-1 storage-capacity and mapping audit — 31 Dec 2026

**Status:** source-level capacity audit and layout proposal only. No storage adapter, flash write, firmware image or physical test.
**Pinned Dinghy:** 0.6.1, commit `14cda7a85d867d9fce7fdc1359b811866cad360e`.
**Integration branch:** `integration/s760-g3-fm1-link-probe-2026-12-31`.

## 1. Pinned store capacity

The pinned Dinghy `firmware/src/store.h` defines:

- `NSLOT = 8`;
- `SLOT_SECT = 4` (16 KiB per slot);
- `SLOT_MAX = SLOT_SECT * 4096 - 12 = 16,372` payload bytes per slot;
- `NBLOB = 8`;
- `SECTOR_MAX = 4096 - 12 = 4,084` payload bytes per blob.

The current default slot payload capacity is therefore:

`8 × 16,372 = 130,976 bytes`.

This is the capacity of the eight configured Dinghy sample slots before any additional format metadata outside the per-slot 12-byte record. It is not a claim that every slot is free or owner-approved for G3.

The eight blob records provide up to `8 × 4,084 = 32,672` bytes of payload in aggregate, but their use for the G3 directory has not been approved or implemented.

## 2. G3 capacity is a format limit, not a physical capacity claim

G3 currently allows 512 pages, each with at most 512 PCM16 frames (1,024 bytes). Its parser-level maximum page payload is therefore 524,288 bytes, approximately four times the current eight-slot payload capacity.

For comparison:

| Capacity model | PCM page payload |
|---|---:|
| Current eight slot payloads | 130,976 B |
| G3 parser maximum | 524,288 B |

The current 512-page limit must not be interpreted as 512 pages physically available on the candidate FM-1 store.

## 3. Candidate layouts — not yet approved

### Option A — keep the current eight slots

A simple page-aligned layout is 15 full 1,024-byte pages per 16 KiB slot:

- 15 pages × 1,024 B = 15,360 B per slot;
- 8 slots × 15 pages = 120 pages;
- 122,880 B of page payload;
- 1,012 B of unused payload capacity per slot.

This avoids pages straddling slot boundaries and gives a straightforward logical-to-slot mapping. A directory for 64 samples and 120 pages is 5,432 bytes (24-byte header + 64 sample entries + 120 page entries), which would require two blob payloads of up to 4,084 bytes each if the blob area is approved for directory storage.

A more tightly packed logical stream could use the aggregate 130,976-byte slot payload capacity, but then a page may straddle a slot boundary. The adapter would need to split one page read across two physical slot payloads and validate the combined page CRC.

### Option B — expand the configured slot count

The pinned FM-1 store layout places `SLOTS_AT` before the blob area. There is address space between the current eight-slot allocation and the blob region, but `store.h` currently configures only eight slots and its flash allow-list follows that configuration.

A theoretical 23-slot allocation of 16 KiB records would occupy 376,832 bytes, leaving room before the blob region. Payload capacity would be `23 × 16,372 = 376,556 bytes`. A page-aligned layout of 15 pages per slot would provide 345 pages (353,280 bytes). This option requires an explicit store-layout and flash-allow-list change; the gap is not treated as free until ownership and compatibility are confirmed.

Neither option can hold the G3 parser's full 512-page maximum in the current FM-1 internal store layout.

## 4. Directory placement and RAM implications

If the directory is stored in two 4 KiB blob records under Option A, the logical directory must be reassembled before calling `s760_sample_directory_parse()`. The current parser accepts a complete contiguous byte range and publishes into a fixed-size directory object.

The current PI32v2 object is 16,392 bytes because the compile-time maximum is 512 pages. Making `S760_SAMPLE_DIRECTORY_MAX_PAGES` build-configurable would allow the FM-1 target to use a capacity-aligned limit (120 for Option A, or 345 for the page-aligned Option B layout), while host parser tests can retain the generic 512-page limit. For Option A, the directory object would fall to 5,416 bytes, saving 10,976 bytes of static RAM.

This target-specific limit must be applied consistently to the parser, descriptor construction and packer. It must not silently change the generic G3 format limit or invalidate existing host fixtures.

## 5. Storage read and integrity contract

Pinned Dinghy `st_read()` reads arbitrary flash offsets in chunks of at most 256 bytes. It masks interrupts around each `fl_read_ram()` chunk and restores them between chunks. A 1,024-byte G3 page read therefore involves at least four interrupt-masked flash-read operations when the bytes are contiguous.

The G3 consumer calls its storage adapter from the main loop, not from the audio ISR. It can make up to eight bounded attempts per call. Worst-case read latency, interrupt-mask duration, CRC work and total main-loop service time still need physical measurement.

Dinghy `slot_load()` validates the outer 12-byte record header and CRC, then reads the complete slot payload. It is not a random-page reader. A G3 adapter using direct `st_read()` must explicitly define how slot headers, payload boundaries and outer CRCs are validated. The G3 directory's per-page CRC validates the exact raw page payload but does not automatically validate the Dinghy outer slot record.

A candidate adapter could:
1. validate slot headers and lengths before publishing the directory;
2. validate outer slot CRCs in a bounded main-loop/startup pass, or explicitly document a per-page-only integrity policy;
3. map each S7DR logical offset into the approved slot payload area;
4. split reads at slot boundaries if the chosen packing allows pages to straddle them;
5. return the exact requested byte count or a failure to the G3 consumer.

The logical S7DR packer added in this branch deliberately emits offsets relative to `pages.pcm`. It does not choose `SLOTS_AT`, blob indices, or a physical flash address.

## 6. Decisions required before storage adapter implementation

The following cannot be inferred safely from the current source:

- whether all eight current sample slots may be dedicated to the G3 page store;
- whether two or more blob records may be reserved for the S7DR directory;
- whether `NSLOT` may be expanded beyond eight, and whether the intervening flash range is available to this firmware;
- whether outer Dinghy slot CRC must be validated on every boot, or whether the directory/page CRC contract is sufficient after a validated import;
- the maximum supported G3 page count for the production FM-1 target.

Until these are decided, keep the S7DR packer logical-only and do not implement a physical `st_read()` adapter or change `store.h`.

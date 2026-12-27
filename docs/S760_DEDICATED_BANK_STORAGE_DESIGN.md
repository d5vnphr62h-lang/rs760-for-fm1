# S-760 dedicated bank storage design — Option A

**Status:** Owner-selected preferred architecture; preliminary design only. The physical candidate window below is an observation from the pinned Dinghy source, not an allocation or permission to use it. No platform files, flash constants, writers, or firmware paths are changed by this document.

**Pinned platform:** `zvenson/dinghy` commit `14cda7a85d867d9fce7fdc1359b811866cad360e`.

## 1. Selected architecture

Use a distinct platform-managed S7BC bank storage object, separate from Dinghy's eight existing logical S7PG sample slots. S7DR page offsets remain relative to the S7BC payload blob. Only trusted platform code may translate a validated bank-relative extent into a physical read.

This is an architectural preference, not authorization to allocate the candidate flash range, modify Dinghy, or implement a writer.

## 2. Pinned FM-1 flash-map findings

The pinned Dinghy source defines the following FM-1 layout:

| Region | Range (end exclusive) | Size | Current meaning |
|---|---:|---:|---|
| Existing sample slots | `0x97000–0xB7000` | 128 KiB | 8 slots × 4 sectors; already owned |
| Unassigned gap in Dinghy's listed layout | `0xB7000–0xE0000` | 164 KiB (41 × 4 KiB) | Not assigned by `store.h`; not proven free across other FM-1 firmware |
| OTA staging | `0xE0000–0xE5000` | 20 KiB | Protected from application storage |
| Unlisted gap | `0xE5000–0xF4000` | 60 KiB | Not a candidate: outside Dinghy's app store allow-list and not established as free |
| Blob records | `0xF4000–0xFC000` | 32 KiB | 8 one-sector generic blob objects |
| Settings | `0xFC000–0xFD000` | 4 KiB | Existing settings sector |
| Stock resources / key data | `0xF4000–0xFE000` and `0xFF000+` | Protected | Must not be touched |

The map's FM-1 app data window is `[0x97000, 0xE0000)`. The current `store.h` allow-list exposes only the existing slots, blobs, settings and OTA region; it does not expose the `0xB7000–0xE0000` gap. Therefore the gap is **not currently usable through Dinghy's application flash API**.

The source comments also warn that other firmware in the FM-1 family uses data across `0x97000–0xFBFFF`. The gap is unallocated in this pinned Dinghy `store.h`, but no evidence yet proves that every compatible firmware, bootloader, or installed user image leaves it unused. Treat it as a candidate only pending platform-owner confirmation and cross-firmware audit.

## 3. Capacity implications

The candidate gap is 41 sectors = 167,936 bytes = 164 KiB total. That is not enough for the current host S7BC maximum payload of 512 KiB. The host validator limit is a package bound, not a target capacity claim.

For a two-bank power-loss-resilient design, a preliminary sizing scenario is:
- two bank slots of 20 sectors each (80 KiB per bank);
- one remaining sector for a metadata/journal role, subject to a reviewed commit/recovery design.

This is only arithmetic for discussion. It does not establish that the candidate region is free, that 80 KiB is the correct bank size, or that a one-sector journal is sufficient. The bank's usable payload is smaller than its slot size because it must include S7BC header, directory, and any target envelope/commit metadata. With S7DR v1, directory size is `24 + 32 × sample_count + 28 × page_count`; target capacity must be calculated from actual sample/page counts, not simply equated with the 80 KiB slot size.

The two-bank model is preferred over in-place replacement because the currently active bank can remain intact while the inactive bank is populated and verified. Activation must occur only after complete validation. Exact commit-marker layout, metadata redundancy, generation comparison and recovery scanning remain unresolved.

## 4. Read and write constraints from the pinned platform

- `st_read()` is static in `platform.c`; it reads in chunks up to 256 bytes and briefly masks interrupts per chunk.
- `fl_read_ram()` switches the flash interface to SPI and returns to XIP; a page adapter must stay in the platform translation-unit context or use a newly approved public API.
- The RAM flash driver enforces `FL_GUARD`; the current app allow-list does not include the candidate gap. Any future extension must be explicit, sector-aligned, bounded, and protected by compile-time assertions.
- `fl_erase4k()` masks interrupts for the erase operation. Dinghy documents approximately 50 ms per sector and warns that flash saves cause audio dropouts. A 20-sector erase can therefore cause around one second of cumulative interrupt-blocking time; this is unacceptable during active playback and must be treated as an offline/quiescent operation unless a different platform strategy is proven.
- `fl_write()` splits writes at 256-byte page boundaries. A bank writer would need explicit page-program handling, read-back verification, watchdog servicing, and failure handling.
- Existing `area_save()` erases the selected sectors, writes payload first, then writes its 12-byte header last. This is a useful fail-closed pattern but is not, by itself, a complete two-bank transaction or recovery specification.

## 5. Proposed logical object model

The target API should expose logical bank operations, not raw flash offsets:

1. Discover/inspect bank A and bank B using platform-owned descriptors.
2. Select the newest fully committed, fully validated bank generation at boot.
3. Return a read-only descriptor containing bank identity, trusted generation, payload capacity and a read callback.
4. Resolve each S7DR page using bank-relative offset + extent checks, then read the exact page into a bounded staging/cache slot.
5. Verify per-page CRC before publishing cache READY.
6. Reject requests with stale generation or any extent outside the selected bank's payload.
7. Keep the active bank pinned while voices/cache handles reference it.

The S7BC file must never carry an authority-bearing absolute flash address. The generation token must be assigned by platform-owned commit/activation logic, not trusted from the file.

## 6. Required platform and integration changes — not authorized yet

Before implementation:
- obtain platform-owner confirmation that the candidate 41-sector gap is unused on all supported FM-1 firmware variants and is safe relative to OTA, bootloader, settings, stock resources, calibration, BT pairing and key data;
- audit the complete flash map and all other firmware-family consumers, not just Dinghy's current `store.h`;
- approve exact bank slot sizes, metadata layout and usable payload capacity;
- define a power-loss-safe two-bank commit/recovery protocol;
- define generation width, wrap policy, stale-request rejection and boot-time bank selection;
- extend Dinghy's allow-list only after the above decisions, with static assertions proving no protected overlap;
- implement read-only target adapter first and prove exact bounded reads before separately approving any writer;
- benchmark reads and prove that flash access does not violate audio/MIDI/UI timing;
- measure target RAM use for directory metadata, cache, staging and existing sample-bank buffers.

No change to the external Dinghy repository is included or implied by this proposal.

## 7. Verification plan

| Stage | Required evidence | Current status |
|---|---|---|
| Source map audit | Pinned Dinghy map and allow-list reviewed | Partial: pinned source reviewed; cross-firmware free-space proof missing |
| Capacity model | Directory + payload + metadata fit per bank | Preliminary arithmetic only |
| Read-only adapter | Bounded offset translation, stale generation rejection, exact read/error behavior | Not implemented |
| Target build | PI32v2 compile/link includes adapter and S7BC validator | Not run |
| Runtime timing | Worst-case read latency with audio/MIDI/UI active | Not measured |
| Power-loss recovery | Fault-injection tests across every commit stage | Not designed/tested |
| Hardware validation | Real FM-1 read-only test on approved test data | Pending; no flash write or firmware flash authorized |

## 8. Current decision boundary

Option A is the selected design direction. The `0xB7000–0xE0000` window is a candidate for further investigation only, not an approved physical allocation. No flash address constant, allow-list change, platform patch, target adapter, erase/program operation, or firmware flash should follow until the remaining ownership and safety evidence is obtained and separately approved.

# S-760 dedicated bank storage design — Option A

**Status:** Owner-selected preferred architecture; feasibility audit found no currently defensible free internal FM-1 flash range for this design. Option A remains the logical architecture, but it is **not presently allocatable on the stock 1 MiB FM-1 flash without an explicit cross-firmware repartition and data-migration decision**. No platform files, flash constants, writers, or firmware paths are changed by this document.

**Pinned S-760/Dinghy platform:** `zvenson/dinghy` commit `14cda7a85d867d9fce7fdc1359b811866cad360e`.
**Cross-firmware evidence:** Felucca main source (`firmware/src/storage.c`, `eng_sample.c`, `upreset.c`); FM-1 Firmware Developers' Wiki, Flash Storage page; Felucca flash-storage implementation.

## 1. Selected architecture

Use a distinct platform-managed S7BC bank storage object, separate from Dinghy's eight existing logical S7PG sample slots. S7DR page offsets remain relative to the S7BC payload blob. Only trusted platform code may translate a validated bank-relative extent into a physical read.

This is an architectural preference, not authorization to allocate flash, modify Dinghy, modify another firmware, or implement a writer.

## 2. Cross-firmware flash-map audit

The FM-1 has 1 MiB SPI NOR. The pinned Dinghy `store.h` describes its own data layout, but that is not a universal ownership map. The pinned Dinghy API documentation itself warns that other FM-1 firmware keeps data throughout `0x97000..0xFBFFF`.

The earlier proposed candidate `[0xB7000, 0xE0000)` is **rejected**. It was merely absent from Dinghy's current object table; absence from one firmware's table does not mean free space.

Cross-firmware source findings:

| Range | Evidence-backed use / risk | Conclusion |
|---|---|---|
| `0x97000–0x9EFFF` | Dinghy slots begin at `0x97000`; Felucca project records occupy the first 8 sectors | Owned |
| `0x9F000` | Felucca user-preset FM6 patch copy A | Owned |
| `0xA0000–0xDBFFF` | Felucca user sample slots (3 × 80 KiB); community flash map also documents this range as sample storage | Owned |
| `0xDC000–0xDFFFF` | Felucca user preset banks; FM-1 family variants also use this area for panel calibration | Owned / incompatible layouts |
| `0xE0000–0xE4FFF` | OTA staging and update record | Protected |
| `0xE5000–0xE6FFF` | Felucca autosave A/B; `0xE6000` also used by M-VAVE V15 update staging | Owned / overlap hazard |
| `0xE7000` | Felucca FM6 voice bank; other firmware may use adjacent space | Owned / not free |
| `0xE8000–0xE9FFF` | Stock V15 VM/BTIF evidence on one device; fm1-base XDATA windows and third-party sample-bank use overlap this region | Protected / uncertain |
| `0xEA000–0xFBFFF` | Stock USR resources; Felucca-family FM6/user-preset copies and other firmware data; V16 has a different layout reaching this area | Protected / incompatible layouts |
| `0xFC000–0xFEFFF` | Dinghy/Felucca settings and globals; FM-1 stock/user-resource history differs by firmware | Owned / protected |
| `0xFF000–0xFFFFF` | Unit key/MAC reservation | Never use |

The community flash-storage audit also records materially different layouts in M-VAVE FM1 Open and V16. The same numeric range may be application data in one firmware and VM, Bluetooth, calibration, update staging, user resources or firmware data in another. Some update loaders can erase sectors beyond the app image they install. Therefore a range cannot be declared safe solely from a Dinghy or Felucca map.

### Consequence

There is no presently evidenced, generally safe, contiguous internal flash window for a dedicated S7BC bank on an arbitrary FM-1 installation. In particular, the former 164 KiB / 41-sector estimate for `0xB7000–0xE0000` is withdrawn and must not be used for capacity planning.

## 3. What Option A would require

Option A can proceed only as a **deliberate platform-wide repartition**, not as opportunistic use of a gap. It requires all of the following:

1. Declare the supported firmware baseline and compatible bootloader/update-loader versions.
2. Obtain authoritative, version-specific maps for every supported firmware variant and the target device's actual flash part/capacity.
3. Identify an area that the selected firmware can exclusively own after migration; prove that updater, bootloader, stock resources, calibration, Bluetooth and recovery paths will not erase or consume it.
4. Define a migration/backup path for any existing user samples, projects, presets, calibration or settings that overlap the selected area.
5. Define rollback behavior. A rollback to V15/V16 or another community firmware must not silently corrupt or erase the new bank object.
6. Have the platform owner explicitly approve the repartition and its compatibility boundary before any address or allow-list change.

Without these decisions, a target-side dedicated internal bank object cannot be safely implemented.

## 4. Capacity implications — not yet estimable

The earlier two-bank proposal (20 sectors per bank, one metadata sector) was based on the now-rejected candidate range and is withdrawn.

The host S7BC validator's 512 KiB payload bound is only a package-validation limit; it does not imply that target flash has that capacity. Once an exclusively owned range is approved, capacity must account for:
- two independently recoverable bank images;
- S7BC header and S7DR directory (`24 + 32 × sample_count + 28 × page_count`);
- commit metadata and redundant recovery records;
- sector erase granularity and any alignment/wear constraints;
- the requirement to keep the previous active generation intact until the replacement is fully verified.

A/B banks are still the preferred transactional model if sufficient exclusively owned capacity exists. No numerical target capacity is approved.

## 5. Platform access and real-time constraints

Pinned Dinghy findings remain relevant but do not solve the ownership problem:

- `st_read()` is static in Dinghy `platform.c`; it reads in chunks up to 256 bytes and briefly masks interrupts per chunk.
- `fl_read_ram()` switches the flash interface to SPI and returns to XIP; a page adapter must stay in the platform translation-unit context or use a newly approved public API.
- The RAM flash driver enforces `FL_GUARD`; current `store.h`/platform allow-lists do not grant access to the rejected candidate range.
- Dinghy's erase path masks interrupts. Its own platform documentation warns that flash saves can cause audio dropouts. Any future bank population must be an offline/quiescent operation or use a separately proven sliced-erase mechanism.
- `fl_write()` splits writes at 256-byte page boundaries. A future writer would need explicit page-program handling, read-back verification, watchdog servicing and failure handling.
- Existing `area_save()` writes payload before its record header. That is a useful fail-closed pattern but is not a complete bank transaction/recovery specification.

## 6. Proposed logical object model

If and only if a platform-wide exclusive region is approved, the target API should expose logical bank operations, not raw flash offsets:

1. Discover/inspect bank A and bank B using platform-owned descriptors.
2. Select the newest fully committed, fully validated bank generation at boot.
3. Return a read-only descriptor containing bank identity, trusted generation, payload capacity and a read callback.
4. Resolve each S7DR page using bank-relative offset + extent checks, then read the exact page into a bounded staging/cache slot.
5. Verify per-page CRC before publishing cache READY.
6. Reject requests with stale generation or any extent outside the selected bank's payload.
7. Keep the active bank pinned while voices/cache handles reference it.

The S7BC file must never carry an authority-bearing absolute flash address. The generation token must be assigned by platform-owned commit/activation logic, not trusted from the file.

## 7. Verification plan

| Stage | Required evidence | Current status |
|---|---|---|
| Dinghy map audit | Pinned Dinghy map and allow-list reviewed | Done for pinned commit |
| Cross-firmware map audit | Felucca, stock V15/V16, FM1 Open and community firmware uses compared | Partial; enough to reject former candidate, not enough to certify a universal free range |
| Exclusive-region proof | Platform-owner-approved map for exact supported firmware/bootloader baseline | Missing |
| Migration/rollback contract | Backup, migration and rollback preserve existing user data | Not designed |
| Capacity model | Two banks + metadata fit in approved exclusive region | Blocked on region approval |
| Read-only adapter | Bounded offset translation, stale generation rejection, exact read/error behavior | Not implemented |
| Target build | PI32v2 compile/link includes adapter and S7BC validator | Not run |
| Runtime timing | Worst-case read latency with audio/MIDI/UI active | Not measured |
| Power-loss recovery | Fault-injection tests across every commit stage | Not designed/tested |
| Hardware validation | Real FM-1 read-only test on approved test data | Pending; no flash write or firmware flash authorized |

## 8. Current decision boundary and next safe step

Option A remains the selected logical architecture. Its physical implementation is currently blocked: no safe internal flash allocation has been demonstrated. The `0xB7000–0xE0000` candidate and the associated 164 KiB / two-20-sector-bank arithmetic are explicitly withdrawn.

The next safe engineering step is to obtain a complete, versioned flash ownership map for the exact firmware/bootloader baseline intended for the S-760 FM-1 product, then define a backup/migration/rollback contract. Until that exists, keep S7BC host-only and do not add target address constants, widen flash allow-lists, repurpose existing slots/blobs, add a writer, erase/program flash, integrate playback, or flash firmware.

No change to the external Dinghy or Felucca repositories is included or implied by this proposal.


## 9. External source references used in the cross-firmware audit

These sources are supporting code/documentation evidence, not a substitute for an exact device dump and platform-owner approval:

- [FM-1 Firmware Developers' Wiki — Flash Storage](https://fm1-dev.github.io/wiki/Flash-Storage.html): stock map, V15/V16 differences, Felucca-family and other firmware uses, update-loader overlaps, and the warning not to infer free space from one firmware's map.
- [Felucca `firmware/src/storage.c`](https://github.com/hugelton/Felucca/blob/main/firmware/src/storage.c): explicit Felucca map for projects, user sample slots, user preset banks, FM6 patch copies, autosave, voice bank and settings.
- [Dinghy `docs/API.md`](https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/docs/API.md): eight existing 4-sector slots, eight one-sector blobs, app storage model and explicit warning that other FM-1 family firmwares use `0x97000..0xFBFFF`.
- [FM-1 Firmware Developers' Wiki — Recovery](https://fm1-dev.github.io/wiki/Recovery.html): full-flash backup requirement and V15/V16 data-layout incompatibility evidence.

The wiki is a community-maintained technical source, not an official M-VAVE flash-allocation guarantee. The Felucca and Dinghy repositories describe their own firmware implementations; their layouts must not be generalized to all FM-1 firmware.

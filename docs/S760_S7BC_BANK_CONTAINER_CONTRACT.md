# S7DR bank-container and storage-mapping contract

**Status:** Design proposal v0.1 plus host-only validator implementation. Not owner-approved for target storage and not target-integrated.

**Scope:** Define a portable, host-side container for S7DR v1 directory metadata and page payloads, and define the safety boundary between directory-relative offsets and physical FM-1 storage. This document does not allocate flash, redefine Dinghy slots, change S7DR v1 bytes, or authorize a writer.

## 1. Decision summary

Adopt a two-layer model:

1. **S7BC v1 (portable bank container):** a host/package representation containing one complete S7DR v1 directory followed by a contiguous page-payload blob. Every S7DR page `storage_offset` is relative to the first byte of that blob.
2. **Target storage mapping (not defined by S7BC):** a separately approved adapter maps a validated bank payload extent to a specific logical storage object and bounds-checks every read against that object's capacity.

This keeps S7DR offsets independent of the physical flash map. A parser-valid offset is never, by itself, a physical address.

The existing S7BANK v1 packer and its complete 16 KiB S7PG-per-slot images remain unchanged. S7BC is a separate proposed format and must not silently replace or reinterpret S7BANK v1.

## 2. Why a separate container is required

The current S7DR v1 page entry contains a 32-bit `storage_offset`, but the parser currently checks only arithmetic overflow and overlap between page extents. It does not declare a physical base, bank identity, region allow-list, or logical-slot mapping.

The current packer emits one S7PG record per selected sample, each inside a 16 KiB logical slot image. It does not emit S7DR or a separate page store.

The pinned Dinghy storage layout has eight logical sample slots of four 4 KiB sectors each (128 KiB total). Those slots are already owned by Dinghy's slot-record mechanism. They are not an unallocated contiguous page-store region. In addition, the S7DR parser permits up to 512 pages; the theoretical 512 × 1024-byte payload ceiling is 512 KiB before directory and record overhead, which cannot be assumed to fit in the existing 128 KiB slot area.

Therefore:
- S7BC is initially a host-side package format only.
- It does not imply that a packaged bank fits FM-1 storage.
- No S7BC offset may be passed to `st_read()` until a target mapping is explicitly approved and validated.
- No existing slot may be repurposed or overlapped by inference.

## 3. S7BC v1 byte layout (proposal)

All integers are unsigned little-endian. The fixed header is 32 bytes.

| Offset | Bytes | Field | Requirement |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `S7BC` |
| 4 | 2 | version | `1` |
| 6 | 2 | header_bytes | `32` |
| 8 | 4 | directory_bytes | Exact byte length of the embedded S7DR v1 directory |
| 12 | 4 | payload_bytes | Exact byte length of the page-payload blob |
| 16 | 4 | directory_crc32 | CRC32/ISO-HDLC over the complete embedded S7DR byte sequence |
| 20 | 4 | payload_crc32 | CRC32/ISO-HDLC over the complete payload blob |
| 24 | 4 | flags | Must be zero in v1 |
| 28 | 4 | reserved | Must be zero in v1 |

The file is exactly:

`header[32] || directory[directory_bytes] || page_payload[payload_bytes]`

No trailing bytes, alignment padding, compression, sparse extents, or external references are permitted in v1.

The directory starts at file offset 32. The page-payload blob starts at file offset `32 + directory_bytes`. The file length must equal `32 + directory_bytes + payload_bytes`, using checked arithmetic before any allocation or read.

The S7DR parser remains authoritative for directory structure, page identity, frame coverage, per-page lengths, and per-page CRC fields. S7BC adds outer package integrity and defines the coordinate system for `storage_offset`.

## 4. S7DR storage_offset semantics inside S7BC

For each page entry:

- `storage_offset` is a byte offset from the first byte of the S7BC page-payload blob.
- `payload_bytes` is the exact extent length and remains equal to `frame_count * 2` under S7DR v1.
- The extent must satisfy `storage_offset <= payload_bytes_total` and `payload_bytes <= payload_bytes_total - storage_offset`. Use subtraction-form bounds checks to avoid overflow.
- Page extents must not overlap. The S7DR parser already checks pairwise overlap; the S7BC validator must additionally check every extent is inside the declared payload blob.
- Per-page CRC32 is checked against the exact page bytes at that relative offset before cache publication.
- The container-level payload CRC32 is checked during package preflight. It is not a substitute for per-page CRC32.

A valid S7DR directory whose page extents lie outside the S7BC payload blob is an invalid S7BC package.

## 5. Validation order

A future host validator must apply checks in this order:

1. Read only the fixed 32-byte header.
2. Validate magic, version, header size, zero flags/reserved.
3. Validate declared directory and payload lengths against implementation limits and checked total-length arithmetic.
4. Require exact file length; reject truncation and trailing bytes.
5. Read the directory into bounded caller-owned storage; validate directory CRC32.
6. Parse the directory with the existing S7DR v1 parser.
7. Validate every page extent against the declared payload blob, including checked end arithmetic.
8. Validate the full payload CRC32.
9. Optionally validate each page CRC32 during preflight (recommended for complete offline package verification); target reads must always validate each page before READY publication.
10. Publish the parsed bank object only after all mandatory checks succeed.

No partially validated directory or page data may become visible to playback or the cache.

## 6. Target mapping contract — intentionally unresolved

S7BC does not define a physical flash address. A target adapter must receive a trusted mapping descriptor created by platform-owned code, not decoded from the S7BC file.

The mapping descriptor must identify:
- a logical storage object or approved region identity;
- a bank/slot generation token;
- the physical or platform-relative base, supplied only by trusted platform code;
- the maximum readable byte capacity;
- the active/inactive ownership state and any read-only policy.

For a requested page, the adapter must prove:
- the request generation equals the mapping generation;
- the page extent is inside the S7BC payload blob;
- the relative extent is inside the mapping capacity;
- base-plus-offset and end calculations do not overflow;
- the resolved extent does not overlap record headers or any protected/platform-owned region;
- the requested logical object remains pinned/owned for the duration of the read.

The adapter must not accept an absolute address from the directory. It must not bypass Dinghy's `area_load()` record-header, exact-length, and outer-CRC validation for existing slot records. Because the audited `st_read()` helper is static, any wrapper using it must be implemented in the same platform translation-unit/include context.

### Unresolved owner decisions

Before target adapter implementation, the owner must explicitly decide:

1. Whether a paged bank is stored as one new logical object, multiple existing logical slot records, or another approved platform-managed storage object.
2. Which logical slots, if any, may be dedicated to this format and how existing S7PG slot compatibility is preserved.
3. Maximum bank payload and directory sizes for the selected target mapping.
4. How active/inactive bank replacement is made safe, including power-loss behavior and generation changes.
5. Whether the existing host transfer protocol can carry the container or requires a separately reviewed transport extension.
6. Whether storage latency and sector-erasure constraints permit the proposed runtime loading strategy.

Until these decisions are approved, there is no target base address, no writable map, and no production storage callback.

## 7. Generation and bank replacement

The target mapping generation is not stored as an authority-bearing value in the untrusted container. The platform assigns a fresh nonzero generation when it activates a validated storage object.

Every queued request, cache reservation, and completion carries that generation. A request from a previous generation must be rejected before storage access. Generation reuse is prohibited until all old requests, completions, voices, and cache handles are proven quiescent.

A bank replacement must use the existing page-cache generation barrier or an equivalent reviewed barrier. It must not mutate directory metadata while any voice, request, completion, or cache handle can still reference it.

S7BC itself provides no atomic update or power-loss guarantee. Those properties belong to the eventual platform storage transaction and must be specified and tested separately.

## 8. Compatibility and migration

- S7PG v1 remains unchanged.
- S7DR v1 remains unchanged; only the interpretation of its offsets when embedded in S7BC v1 is defined here.
- S7BANK v1 remains the current legacy slot-image package.
- A future packer may add an explicit S7BC output mode, but must not change the default S7BANK output without a separate compatibility decision.
- A future importer must identify the package format by its own magic/version and reject ambiguous or mixed packages.
- No firmware reader, writer, or playback integration is authorized by this document.

## 9. Required tests before host-format acceptance

A future S7BC parser/validator needs fixtures for:
- valid single-page and multi-page containers;
- zero/maximum/over-limit directory and payload sizes;
- header magic/version/size/flags/reserved failures;
- truncated header, directory, and payload;
- trailing bytes and total-length overflow;
- directory CRC mismatch and payload CRC mismatch;
- malformed S7DR directory;
- page offset at payload end, page extent beyond payload end, and offset arithmetic overflow;
- overlapping page extents;
- per-page CRC mismatch;
- failed validation leaving the output object unchanged;
- deterministic round-trip pack/validate behavior.

Fuzzing should target header lengths, directory lengths, page offsets, extent sizes, and arithmetic boundaries under ASan/UBSan.

## 10. Verification and implementation boundary

Current evidence:
- S7DR v1 parser and tests are host code.
- Page cache, queue, and consumer are bounded reference components; they are not connected to live playback.
- The pinned Dinghy source audit establishes existing slot ownership and the static read path.
- PI32v2 run #287 on the latest documentation head passed the non-flashing application compile/link probe. This does not validate S7BC, a target storage adapter, target RAM fit, runtime latency, or hardware behavior.

### Host-only validator implementation

Implemented in:
- `firmware/common/s760_s7bc.h`
- `firmware/common/s760_s7bc.c`
- `tests/s760_s7bc_test.c`

The API validates an in-memory complete container using caller-owned directory scratch storage. It checks the fixed header, version, reserved fields, bounded directory/payload lengths, exact total file length, directory CRC32, S7DR parsing, payload CRC32, every page extent against the payload blob, and every page CRC32. The output view is published only after all checks pass. The payload remains caller-owned; the validator performs no allocation or I/O.

The strict C99 regression runner now compiles and executes the S7BC tests. CI run #550 passed:
- strict C99 regression suite;
- Dinghy entry-wrapper contract check;
- deterministic host benchmark;
- AddressSanitizer / UndefinedBehaviorSanitizer.

The first run (#549) exposed a strict-C99 `-Wtype-limits` portability warning in a redundant 64-bit size comparison. That guard was made conditional for 32-bit `size_t`; run #550 passed afterward.

**Boundary:** this is host-only validation. It does not prove a PI32v2 build of the S7BC component, target RAM fit, storage latency, or hardware behavior. The separate PI32v2 application probe #294 is still running and does not compile/link S7BC into the application. Target mapping remains a separate owner-approval gate.

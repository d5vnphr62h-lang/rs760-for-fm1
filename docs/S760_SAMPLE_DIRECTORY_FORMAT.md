# S-760 sample directory format — S7DR v1

**Status:** OWNER-APPROVED streaming directory/page format (G0, 2026-12-28).  
**Payload model:** raw signed PCM16 little-endian page bytes.  
**Scope:** binary directory and page-entry contract only; no storage backend or playback claim.

## 1. Purpose

S7DR v1 describes samples as sequences of bounded PCM16 pages. The directory is metadata; page payloads are stored separately in a logical byte-addressed payload space. The storage backend and physical base address are intentionally outside this format definition.

The v1 profile is mono, signed PCM16 little-endian, uncompressed. Each page contains 1–512 frames (2–1,024 payload bytes). Stereo or another codec requires a separately versioned profile.

All integers are little-endian. Parsers reject unknown versions, unsupported flags, nonzero reserved fields, integer overflow, inconsistent lengths, duplicate identifiers and invalid references. A parser must not publish partially validated output.

## 2. Directory header (24 bytes)

| Offset | Width | Field | v1 rule |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `S7DR` |
| 4 | 2 | version | 1 |
| 6 | 2 | header_bytes | 24 |
| 8 | 2 | sample_count | 1..64 |
| 10 | 2 | sample_entry_bytes | 32 |
| 12 | 4 | page_count | 1..512 |
| 16 | 4 | directory_bytes | Exact total size |
| 20 | 4 | records_crc32 | IEEE CRC-32 of bytes [24, directory_bytes) |

Exact directory size is `24 + 32 × sample_count + 28 × page_count`.

CRC uses reflected polynomial `0xEDB88320`, initial value `0xFFFFFFFF`, and final XOR `0xFFFFFFFF`. It covers all sample entries followed by all page entries, not the header.

## 3. Sample entry (32 bytes)

| Offset | Width | Field | v1 rule |
|---:|---:|---|---|
| 0 | 4 | sample_id | Nonzero, unique; entries sorted strictly ascending |
| 4 | 4 | first_page_index | Index into page-entry array |
| 8 | 4 | sample_page_count | Nonzero |
| 12 | 4 | total_frames | Nonzero |
| 16 | 4 | sample_rate_hz | 1..192000 |
| 20 | 4 | loop_start | Inclusive frame index |
| 24 | 4 | loop_end | Exclusive frame index |
| 28 | 1 | root_key | MIDI 0..127 |
| 29 | 1 | fine_tune_cents | Signed -100..+100 |
| 30 | 2 | flags | Bit 0 = loop enabled; all other bits zero |

If looping is disabled, both loop fields must be zero. If enabled, require `0 ≤ loop_start < loop_end ≤ total_frames`. Sample page ranges form a contiguous partition of the page-entry array and may not overlap.

## 4. Page entry (28 bytes)

| Offset | Width | Field | v1 rule |
|---:|---:|---|---|
| 0 | 4 | sample_id | Must match owning sample |
| 4 | 4 | page_index | Zero-based within sample |
| 8 | 4 | first_frame | First represented frame |
| 12 | 4 | storage_offset | Logical byte offset in page-payload address space |
| 16 | 2 | frame_count | 1..512 |
| 18 | 2 | reserved | Must be zero |
| 20 | 4 | payload_bytes | Exactly frame_count × 2 |
| 24 | 4 | payload_crc32 | IEEE CRC-32 of exact raw page payload |

Page entries are ordered by sample, then page_index. For each sample, page_index starts at zero and increases by one. first_frame starts at zero and each page begins exactly where the preceding page ends. The final page ends at total_frames. The storage extent end must be checked for 32-bit overflow. Storage extents may touch but must not overlap.

The page payload is exactly payload_bytes bytes of signed PCM16 LE. It has no S7PG header. Payload CRC is checked after an exact-length read and before the page is published READY.

## 5. Parser validation order

A conforming parser:
1. Validates pointer/length, magic, version, fixed sizes and exact directory_bytes.
2. Enforces implementation maxima before size arithmetic.
3. Validates records_crc32 before interpreting entries.
4. Validates sample IDs, metadata, flags and contiguous page-table partition.
5. Validates page ownership, sequential indices, complete frame coverage, page frame/byte limits, reserved fields and storage-range arithmetic.
6. Rejects overlapping storage extents.
7. Publishes the decoded output only after all checks pass.

The reference implementation is `firmware/common/s760_sample_directory.c/.h`. It is allocation-free and uses caller-owned bounded output storage. Its fixed directory object must be placed in explicitly owned static/pool RAM in a future runtime, not on a small task or interrupt stack. The current overlap validation is quadratic, bounded by 512 pages; target timing remains a separate gate.

## 6. Relationship to S7PG v1

S7PG v1 remains a separate self-describing sample-payload/import format. It is not the S7DR v1 page payload format. S7DR page payloads are raw PCM16 bytes; S7PG records have their own header and semantics. No parser may reinterpret one as the other.

## 7. Runtime boundary and non-goals

S7DR v1 does not define the storage device, physical flash address, cache policy, ISR behavior, prefetch schedule, page-miss audio policy, voice ownership, or PCM playback. These remain separate implementation gates.

No current PR #37 source is claimed to provide working paged playback. No physical sample data, storage mapping, target timing, hardware validation, firmware flash or merge is authorized by this format document.

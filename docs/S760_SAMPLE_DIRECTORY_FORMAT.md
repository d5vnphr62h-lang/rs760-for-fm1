# S-760 sample directory format — S7DR v1 (proposal)

**Status:** Proposed binary contract with a reference C parser and host tests. The parser is not integrated into sample loading or playback and is not hardware-validated. This document does not change S7PG v1, the current slot loader, or playback behavior.

## 1. Purpose and scope

S7DR describes a sample as a sequence of bounded PCM16 pages. It separates sample metadata from page payload storage so a sample may exceed one 16 KiB Dinghy slot. The directory is metadata only: it does not define the storage backend, cache policy, DMA behavior, or real-time scheduling.

The v1 profile is mono, signed PCM16 little-endian, uncompressed. Each page contains 1–512 frames (2–1024 payload bytes). A future stereo profile requires a new codec/profile definition; it must not be inferred from v1.

All integers are little-endian. Parsers must reject unknown versions, nonzero reserved fields, unknown flag bits, integer overflow, inconsistent lengths, duplicate identifiers, and out-of-range references. Parsers must not publish partially validated output.

## 2. Directory header (24 bytes)

| Offset | Width | Field | v1 rule |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `S7DR` |
| 4 | 2 | version | 1 |
| 6 | 2 | header_bytes | 24 |
| 8 | 2 | sample_count | 1..configured implementation limit |
| 10 | 2 | sample_entry_bytes | 32 |
| 12 | 4 | page_count | 1..configured implementation limit |
| 16 | 4 | directory_bytes | Exact total size: 24 + 32×sample_count + 28×page_count |
| 20 | 4 | records_crc32 | IEEE CRC-32 of all sample entries followed by all page entries |

The CRC uses reflected polynomial `0xEDB88320`, initial value `0xFFFFFFFF`, and final XOR `0xFFFFFFFF`. It covers bytes [24, directory_bytes); it does not cover the header.

## 3. Sample entry (32 bytes)

| Offset | Width | Field | v1 rule |
|---:|---:|---|---|
| 0 | 4 | sample_id | Nonzero, unique |
| 4 | 4 | first_page_index | Index into the page-entry array |
| 8 | 4 | sample_page_count | Nonzero |
| 12 | 4 | total_frames | Nonzero |
| 16 | 4 | sample_rate_hz | 1..192000 |
| 20 | 4 | loop_start | Frame index, inclusive |
| 24 | 4 | loop_end | Frame index, exclusive |
| 28 | 1 | root_key | MIDI 0..127 |
| 29 | 1 | fine_tune_cents | Signed -100..+100 |
| 30 | 2 | flags | Bit 0 = loop enabled; all other bits zero |

If loop is disabled, loop_start and loop_end must both be zero. If enabled, require 0 ≤ loop_start < loop_end ≤ total_frames. Page ranges for sample entries must be in bounds and must not overlap. Samples are sorted by strictly increasing sample_id.

## 4. Page entry (28 bytes)

| Offset | Width | Field | v1 rule |
|---:|---:|---|---|
| 0 | 4 | sample_id | Must match owning sample |
| 4 | 4 | page_index | Zero-based within the sample |
| 8 | 4 | first_frame | First frame represented by this page |
| 12 | 4 | storage_offset | Byte offset in the external page-payload address space |
| 16 | 2 | frame_count | 1..512 |
| 18 | 2 | reserved | Must be zero |
| 20 | 4 | payload_bytes | Exactly frame_count × 2 |
| 24 | 4 | payload_crc32 | IEEE CRC-32 of the page payload |

The page-entry table is ordered by sample entry, then page_index. For each sample, page_index starts at zero and increases by one. first_frame starts at zero and each page begins exactly where the preceding page ends. The final page must end at total_frames. storage_offset + payload_bytes must be checked for overflow. Storage ranges must not overlap unless a later format version explicitly permits deduplication.

The page payload is exactly payload_bytes bytes of signed PCM16 LE. The payload CRC is checked after reading the complete page and before making it visible to a voice.

## 5. Directory validation

A conforming parser must, in order:

1. Validate pointer/length, magic, version, fixed sizes, and exact directory_bytes.
2. Enforce implementation limits before multiplication or allocation.
3. Validate records_crc32 before interpreting entry contents.
4. Validate sample IDs, flags, sample metadata, and page ranges.
5. Validate page ownership, sequential indices, contiguous frame coverage, page frame/byte limits, reserved fields, and storage-range arithmetic.
6. Confirm every page entry belongs to exactly one sample and every sample's page sequence covers exactly total_frames.
7. Publish the parsed directory only after all checks pass.

The parser must be allocation-free when used by firmware. The reference implementation is in `firmware/common/s760_sample_directory.c/.h`; it accepts caller-provided bounded output storage, uses fixed maxima of 64 samples and 512 pages, and performs no allocation or storage I/O. It validates in multiple passes and publishes to the output only after all checks succeed, avoiding a full-directory temporary on the target stack. The output structure is approximately 16 KiB and must therefore be placed in explicitly owned static/pool storage by a future runtime, not on a small task or interrupt stack.

## 6. Runtime contract (not part of the binary format)

The future runtime must keep directory metadata immutable while voices reference it. Page-cache slots need explicit states (EMPTY, LOADING, READY), generation tokens to reject stale completions, and a pin count or equivalent ownership mechanism. A page referenced by an active or releasing voice must not be evicted. Cache publication occurs only after exact-length and CRC validation.

Prefetch must be driven by voice playback position and measured worst-case storage latency. Underrun behavior must be deterministic and bounded; it must not block the audio callback or perform storage I/O in interrupt context. The precise cache size, scheduling priority, and underrun policy remain implementation decisions pending target measurements.

A bank/directory replacement may be committed only at a proven safe boundary where no queue item, active voice, or releasing voice retains pointers into the old generation. The existing two-bank sample manager does not yet satisfy this paged-directory runtime contract.

## 7. Relationship to existing formats

- **Dinghy slot record:** remains the outer storage record with its own length and CRC.
- **S7PG v1:** remains the current single-slot sample payload format. It is not silently reinterpreted as S7DR.
- **S7DR v1:** proposed directory metadata for multi-page samples. Its directory and page payloads need a storage layout and backend integration before playback can use them.

No sample audio is included in this repository. No existing sample packer output is declared S7DR-compatible by this proposal.

## 8. Required tests before implementation acceptance

- Golden byte vectors for header, sample entry, page entry, and CRC (host Python/C parity test added).
- Valid one-page and multi-page samples, including a short final page.
- Exact boundary cases at 1 and 512 frames per page.
- Rejection tests for bad magic/version/sizes/CRC, unknown flags, reserved bits, duplicate IDs, overlapping sample page ranges, gaps/overlaps in frame coverage, wrong sample ownership, invalid loops, wrong payload length, CRC mismatch, and 32-bit storage arithmetic overflow (additional exhaustive/fuzz cases remain).
- Fuzz/property tests proving failed parses do not modify the published output.
- Host C/Python parity tests on the same golden vectors.
- PI32v2 toolchain compile probe for the parser is added; full runtime integration and measured memory/timing evidence are still required before claiming PI32v2 playback integration.

## 9. Explicit non-goals

This proposal does not claim S-760 performance compatibility, stereo SMT, multi-partial routing, compressed formats, sample editing, licensed SysEx, iOS transfer support, target cache implementation, or hardware validation. Those remain separate work items.

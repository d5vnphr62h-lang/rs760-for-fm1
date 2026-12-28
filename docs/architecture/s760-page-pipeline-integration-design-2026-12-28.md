# S-760 page pipeline integration design — 2026-12-28

**Status:** Review design proposal — not implementation approval  
**Target line:** PR #37 / `docs/s760-page-request-pipeline-contract-2026-12-28`  
**Reviewed source snapshots:**
- Current PR #37 source head: `2384775f6ec37b4d5777f2da1e0e2f432ff34567`
- Pinned page-pipeline source used by the existing host workflow: `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`

## 1. Decision summary

Do not copy the four missing page-pipeline modules into PR #37 as-is. The current and pinned source trees expose different page representations, different application ownership, and different PCM integration boundaries.

**Recommended design direction:** keep the existing S7DR v1 directory/page-table contract as the canonical *streaming page* model, where each directory page entry describes a bounded raw PCM16 page of at most 512 frames (1,024 PCM bytes). Treat the current S7PG v1 parser as a separate self-describing sample-payload/import format unless and until the owner explicitly approves a versioned change that makes S7PG the on-storage page format.

This avoids silently mixing two incompatible meanings of `payload_bytes` and avoids growing every cache slot to the S7PG parser's 16,372-byte maximum. It does **not** solve the main architectural gap by itself: the current PCM engine consumes one contiguous `s760_pcm_sample_t` buffer, whereas the streaming cache holds separate pages. A paged PCM source/resolver contract is therefore required before enabling playback.

No product source, build workflow, firmware, PR metadata or hardware was changed while preparing this design.

## 2. Source facts and incompatibilities

### 2.1 Current PR #37

At current PR #37 HEAD:
- `firmware/common/s760_sample_page.h/.c` defines S7PG v1 parsing.
- S7PG v1 has a 44-byte header; the parser accepts payloads up to 16,372 bytes.
- The parser returns a `s760_pcm_sample_t` whose PCM pointer aliases the input payload. The caller must keep that buffer alive and immutable while voices use it.
- `s760_pcm_sample_t` and the current PCM renderer use a contiguous PCM pointer; the renderer has no page resolver or cache-miss contract.
- `firmware/fm1/s760_fm1_app.c` deliberately leaves `app_audio()` silent and does not include the former PCM queue, sample-bank or page-load integration.

### 2.2 Pinned a5cd page-pipeline source

The pinned source contains:
- `s760_sample_directory.c/.h`: S7DR v1 directory parser, with up to 64 samples and 512 page entries.
- `s760_page_request_queue.c/.h`: single-producer ISR to single-consumer main-loop request queue, 16 entries (15 usable), bounded drain of 8.
- `s760_sample_page_cache.c/.h`: 8 cache slots, each with a 1,024-byte PCM payload buffer; READY publication, generation/token checks and pin counts.
- `s760_sample_page_request_consumer.c/.h`: bounded main-loop consumer, synchronous storage callback, exact-length checks and cache publication.
- S7DR v1 page entries require `payload_bytes == frame_count * 2`, with `frame_count <= 512`. Thus the stored page payload is raw PCM16 bytes, not a 44-byte S7PG header plus PCM.

### 2.3 The format mismatch is semantic, not just capacity

The S7DR v1 page table describes raw PCM16 page bytes and CRC. The current S7PG v1 parser expects a self-describing S7PG record with a 44-byte header followed by PCM16 bytes. Passing an S7DR page payload to the S7PG parser cannot work; treating the S7PG record length as an S7DR `payload_bytes` also violates the current S7DR v1 invariant.

The old cache's 1,024-byte payload capacity is appropriate for the old S7DR v1 raw page (512 PCM16 frames). It is not sufficient for the full S7PG v1 record accepted by the current parser. Do not resolve this by silently increasing cache capacity: eight 16,372-byte slots alone would consume 130,976 bytes before metadata, directory, engine and stack.

**Required owner decision before implementation:** retain S7DR v1 raw PCM pages as the streaming-storage contract (recommended), or introduce a new, explicitly versioned directory/page contract for S7PG records. Do not reinterpret S7DR v1 in place.

## 3. Recommended component architecture

Keep the interrupt boundary strict:

```text
Audio ISR / PCM render
  ├─ read only READY, pinned cache pages
  ├─ enqueue page-miss metadata (SPSC producer)
  └─ render available frames; never call storage

Main loop
  ├─ drain bounded page-request queue
  ├─ validate generation + S7DR sample/page metadata
  ├─ reserve cache slot
  ├─ read exact raw PCM page through storage callback
  ├─ verify CRC and publish READY
  └─ retry/report bounded failures

Cache
  ├─ EMPTY -> LOADING -> READY
  ├─ pin/unpin protects payload lifetime
  └─ only unpinned READY pages may be evicted
```

### 3.1 S7DR directory layer

Reintroduce the S7DR v1 parser and its tests selectively, after confirming the exact current storage record and directory-location contract.

Responsibilities:
- Validate header, version, byte lengths and directory CRC.
- Validate sample IDs, page ownership, sequential page indices and complete frame coverage.
- Validate storage-offset arithmetic and non-overlapping extents.
- Publish parsed directory state only after every validation succeeds.
- Keep directory storage caller-owned/static; no heap allocation and no large temporary stack object.

The current old parser uses a nested scan for storage-range overlap. Its worst-case work is bounded by the 512-page maximum but is quadratic in page count. Measure its target cost before putting directory validation on a boot-critical path; parsing should happen in the main loop or an explicit load phase, never in the audio ISR.

### 3.2 Request queue

Retain the existing SPSC topology:
- Producer: audio ISR only.
- Consumer: main loop only.
- Queue carries `generation`, `sample_id` and local `page_index`; never pointers.
- 16 ring entries, 15 usable; maximum 8 requests drained per main-loop pass.
- Queue overflow is observable and must not corrupt existing entries.

Add a clear retry policy. A voice must not enqueue the same absent page every audio sample. Proposed behaviour:
1. Track a pending page key per voice (generation/sample/page).
2. On a miss, enqueue once.
3. On subsequent render blocks, inspect cache state for that key.
4. If the key is neither LOADING nor READY after a bounded retry interval, enqueue again.
5. Count overflow, misses, retries and late pages separately.

The cache needs a bounded lookup-by-key operation so the ISR can distinguish EMPTY/missing, LOADING and READY without scanning unbounded storage. The lookup must be safe under the target's ISR/main-loop ownership model.

### 3.3 Cache

Retain the 8 × 1,024-byte payload budget only for the S7DR v1 raw PCM page contract. This is 8,192 bytes of PCM payload storage; total cache RAM is larger because each slot also contains state, keys, tokens, CRC/length and pin metadata.

Required invariants:
- Only main loop may reserve, complete, fail, evict or activate a generation.
- Only audio ISR may acquire/release voice pins, subject to a reviewed atomic/critical-section contract.
- A slot is not READY until exact length and CRC have passed and payload bytes are fully copied.
- A slot cannot be evicted while pinned or LOADING.
- A stale generation/token cannot publish READY after a media/library change.
- No pointer into a slot may outlive its pin handle.

Review the existing cache's target interrupt masking before reuse. Its comments say main-loop transitions use a target lock and ISR pin/unpin do not; this must be validated against the actual FM-1 HAL and compiler memory-order semantics. A compiler-only barrier is not by itself a complete cross-context atomicity proof.

### 3.4 Storage consumer

Keep storage I/O in the main loop behind a narrow callback:
- Read the exact raw page extent from the S7DR page entry's storage offset.
- Require the callback to return exactly the requested byte count.
- On short read or I/O error, fail the LOADING reservation; never publish partial data.
- CRC must cover exactly the byte sequence defined by the selected format version.
- Bound each processing pass to at most 8 requests; record storage time and maximum batch duration.
- Confirm the actual FM-1 storage API's maximum read size, alignment, blocking time and interrupt behaviour before choosing the callback implementation.

The consumer must not assume that a generic storage callback is safe to call from an ISR.

## 4. Paged PCM source contract

This is the largest missing integration and must be designed before code is enabled.

### 4.1 Why the existing PCM API is insufficient

The current PCM voice stores a pointer to a contiguous `s760_pcm_sample_t`. A page cache does not provide a contiguous full-sample allocation. Pinning one page and passing its PCM pointer as a complete sample would make the voice stop or read beyond the page at the first page boundary.

### 4.2 Proposed descriptor and resolver responsibilities

Add a separate paged-source abstraction; do not silently change the meaning of the existing contiguous `s760_pcm_sample_t` API.

A paged sample descriptor should contain only immutable metadata:
- library/media generation;
- sample ID;
- total frame count and sample rate;
- root key and fine tune;
- loop metadata only when loop semantics are supported and validated;
- page count / page geometry.

A resolver used by the audio renderer should:
- map absolute frame index to page index and in-page offset;
- locate a matching READY cache slot for the active generation and sample ID;
- acquire a pin before returning a pointer;
- request a missing page through the SPSC queue;
- return an explicit MISS/LOADING/READY result, not a fabricated pointer.

The audio renderer must not call storage, allocate, parse a directory or calculate CRC.

### 4.3 Voice/cache lifetime

Each voice needs explicit ownership of its current page pin and must release that pin when moving to another page or when the voice ends. The final pin is released only after the release tail is complete and no interpolation/read path can touch the page.

At a page boundary:
- prefetch the next page before it is required;
- never read past the current page's valid frame count;
- define a deterministic interpolation rule when the adjacent frame is not yet READY;
- never retain a stale cache pointer after unpin/eviction.

A voice may need two page pins briefly when interpolation spans a boundary. This affects the worst-case pinned-slot budget: four voices can potentially require more than four pinned pages. The exact maximum must be derived from interpolation and prefetch policy, not guessed.

### 4.4 Cache-miss audio behaviour

Proposed deterministic behaviour:
- If the current frame's page is missing, output silence for that voice's contribution for that render frame/block while phase continues to advance.
- Request the missing page once using the pending-key/retry policy.
- Do not stall the audio ISR waiting for storage.
- Do not reuse stale audio from a previous page or generation.
- Count underrun frames/blocks and late-page events.
- At a page boundary, use a separately tested interpolation fallback if the next page is not READY; the fallback must not dereference absent data.

Whether phase should advance through a prolonged miss or hold/restart at the next page is an owner-level audible-behaviour decision. The default recommendation is phase advance plus silence, because it preserves real-time scheduling and prevents the ISR from blocking. Add a maximum consecutive miss threshold and voice diagnostic state.

## 5. Generation and media-switch policy

Use one monotonically changing library/media generation for a mounted sample directory, not a new generation for every patch selection.

- Patch changes do not invalidate page-cache generation; already sounding voices retain their sample descriptors and pins through release tails.
- A new media/library generation may activate only after all old-generation LOADING reservations are resolved and all old-generation voice pins are released.
- If the platform requires media replacement while voices are active, define a controlled stop/release policy before allowing generation activation.
- Generation wrap must skip zero and must not collide with an outstanding load token or live voice reference.
- A stale request must be discarded before storage I/O; a stale completion must never publish READY.

The existing cache API's `activate_generation()` busy behaviour is a useful starting invariant, but current PR #37 does not yet have the voice/page pin integration that would make it safe to use.

## 6. RAM and real-time budget gate

No cache-size or directory-capacity change is approved by this design.

Before implementation:
1. Obtain exact `sizeof` values from the actual PI32v2 compiler for directory, cache, queue, consumer workspace, paged voice state and PCM engine.
2. Produce a linker map with static/BSS/data/stack accounting.
3. Include worst-case main-loop stack and the consumer's request batch.
4. Measure ISR worst-case cycles for cache lookup, pin/unpin, frame resolution, interpolation and queue push.
5. Measure main-loop storage read duration and page-publication duration.
6. Establish a page-prefetch lead-time requirement from sample rate, pitch range, render quantum and storage worst-case latency.
7. Confirm target integer helper/link constraints and absence of unexpected runtime helpers.

The old directory object can hold 512 page entries and is therefore a material RAM consumer. Do not infer that a 512-page directory is free merely because the source compiles on a host.

## 7. Implementation sequence after owner approval

The sequence is intentionally staged so each contract is testable before audio is enabled.

| Gate | Scope | Required evidence | Explicit non-goal |
|---|---|---|---|
| G0 | Decide canonical storage format and directory location | Owner-approved S7DR v1 raw-page or new versioned S7PG contract | No code |
| G1 | Port/reconcile directory parser and format vectors | Host parser tests, malformed/overflow/overlap fixtures, exact CRC vectors | No storage I/O |
| G2 | Integrate request queue + cache + consumer | Host tests for queue overflow, duplicate/coalesced requests, short read, CRC fail, stale generation, eviction/pin | No PCM playback |
| G3 | Add paged PCM resolver/voice ownership | Host tests for page mapping, boundary interpolation, miss/retry, pin lifetime, release-tail lifetime | No physical playback |
| G4 | PI32v2 target integration | Exact-SHA target link, linker map, RAM report, helper audit, ISR WCET and main-loop I/O timing | No flash |
| G5 | Controlled hardware validation | Separate pre-flash/rollback approval, then explicit owner-approved hardware test | No automatic merge |

No gate authorizes merging PR #37 or flashing the FM-1. Those remain separate owner decisions.

## 8. Proposed acceptance tests

Add project-owned tests and central catalogue entries before implementation:

- Format: S7DR page geometry, byte lengths, CRC, directory bounds, overlap and complete frame coverage.
- Queue: SPSC order, full/empty transitions, 15 usable entries, overflow count and bounded drain of 8.
- Consumer: exact read, short read, I/O failure, CRC failure, stale generation, invalid sample/page and duplicate coalescing.
- Cache: EMPTY/LOADING/READY publication, token mismatch, generation switch, pin/unpin balance, pinned eviction rejection and refcount overflow.
- Paged PCM: frame-to-page mapping, final partial page, pitch crossing, interpolation across page boundary, missing next page, queue overflow, retry and release-tail pin lifetime.
- Target: linker/RAM budget, no ISR storage calls, WCET and exact-SHA PI32v2 link.

Proposed central IDs:
- `S760-FORMAT-001`
- `S760-PAGE-QUEUE-001`
- `S760-PAGE-CACHE-001`
- `S760-PAGE-IO-001`
- `S760-PAGED-PCM-001`
- `S760-PAGE-TARGET-001`

All are design proposals, not existing passing tests.

## 9. Open owner decisions

1. Confirm S7DR v1 raw PCM pages as the streaming-storage contract, keeping S7PG v1 separate; or explicitly authorize a new versioned S7PG-backed directory contract.
2. Confirm page-miss audio behaviour: phase advance plus silence (recommended), or hold/restart semantics.
3. Confirm whether media replacement is prohibited while voices/release tails are active (recommended initial policy).
4. Confirm the maximum acceptable RAM budget and page-cache footprint after target `sizeof`/linker evidence.
5. Confirm whether the initial paged PCM path may ship with looping disabled until S-760 loop semantics are independently specified.

Until these decisions are approved, no production implementation should be written.

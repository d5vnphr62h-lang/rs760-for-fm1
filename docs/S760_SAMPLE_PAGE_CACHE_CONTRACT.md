# S-760 sample page-cache contract (proposal)

**Status:** Contract plus a bounded host reference state-machine implementation and host tests. The cache is not connected to playback and is not target-runtime or hardware validated. The PI32v2 workflow compiles the HAL-backed cache object as a separate probe object and independently links the S-760 application entry; the cache object is not yet linked into that application. This document extends the proposed S7DR v1 directory format; it does not change S7PG v1, the current slot loader, or existing playback behavior.

## 1. Purpose and boundary

The cache bridges the S7DR directory (immutable sample/page metadata) and a future paged PCM playback engine. It defines ownership, asynchronous loading, validation, publication, voice pinning, eviction, generation replacement, and bounded underrun behavior.

The cache is not a storage driver. Storage reads, decompression (not defined by S7DR v1), CRC calculation, and page publication belong to a main-loop or worker context. The audio callback/ISR must never perform storage I/O, wait for a read, allocate memory, or calculate a page CRC.

S7DR v1 pages are mono PCM16 LE, 1–512 frames, and at most 1024 payload bytes. Cache payload capacity must therefore be at least 1024 bytes per slot for the v1 profile. Cache slot count is deliberately not fixed here: it requires measured RAM budget, simultaneous voice demand, and worst-case storage-latency evidence on the target.

## 2. Required slot state machine

Each slot owns its payload buffer and the following metadata:

- state: EMPTY, LOADING, or READY;
- directory generation;
- sample ID and page index;
- expected payload length and CRC32;
- load token (monotonically changing, with zero reserved as invalid);
- pin/reference count;
- actual validated payload length.

Allowed transitions:

| Current state | Event | Next state | Required behavior |
|---|---|---|---|
| EMPTY | Main loop reserves slot | LOADING | Record page key, generation, expected length/CRC, and a fresh token before starting I/O. |
| LOADING | Matching load completes and length + CRC pass | READY | Copy/own the complete payload, then publish READY as the final operation. |
| LOADING | Read error, wrong length, or CRC failure | EMPTY | Do not expose partial or corrupt payload; report a bounded load failure. |
| LOADING | Completion with stale token/generation | unchanged | Discard completion; it must not alter a reused slot. |
| READY, pin count 0 | Eviction | EMPTY | Invalidate metadata before reusing payload storage. |
| READY, pin count > 0 | Eviction attempt | READY | Reject eviction. |
| READY | Voice pins page | READY | Increment pin count and return a stable ownership handle. |
| READY | Voice releases page | READY | Decrement only when handle token and generation match. |

LOADING slots are never eviction candidates. READY slots with a nonzero pin count are never eviction candidates. A failed or stale completion must never publish READY.

## 3. Page identity and generation

A page key is the tuple (directory_generation, sample_id, page_index). A cache hit is valid only when all three fields match.

Every committed directory/bank receives a nonzero generation token. A load request captures that generation and the slot's load token. Completion is accepted only if both still match. This prevents a delayed storage completion from an old directory from populating a slot now intended for a newer directory.

Directory metadata is immutable for the lifetime of every voice, queued event, prefetch request, or cache operation that references it. A directory replacement must not mutate metadata in place.

Generation wraparound must not create an ABA match. Before reusing a generation value, the owner must prove that no outstanding request, completion, queued event, voice, or cache slot can still carry that value. A wider generation counter is preferred where target cost permits.

## 4. Pinning and voice ownership

A voice pins a page before reading its samples and retains the pin while its playback cursor can address that page. Releasing voices retain pins until their final sample access is complete.

A pin operation must return an ownership handle containing enough information to reject stale releases (at minimum slot identity plus slot/load token and generation). A voice must release exactly the handles it acquired. Pin count overflow and underflow are hard errors; they must not wrap.

A page transition is ordered as follows:

1. Request/prefetch the next page in the main loop.
2. Wait for the page to become READY.
3. Acquire its pin/handle.
4. Switch the voice's page pointer at a safe audio boundary.
5. Release the previous page handle only after the voice can no longer read it.

The audio callback must not spin waiting for READY. If the next page is not ready, apply the underrun policy in section 7.

## 5. Loading, validation, and publication

The main loop owns slot allocation and load-state mutation. A storage completion must be associated with the exact reservation token and generation captured when the read began.

Before READY publication, the loader must verify:

- completion token and directory generation still match;
- the read succeeded;
- actual byte length equals the directory's payload_bytes;
- byte length is within the slot's fixed capacity and is exactly frame_count * 2;
- CRC32 equals the page entry's payload_crc32;
- the page metadata still belongs to the captured immutable directory generation.

The payload and metadata must be fully written before READY is made observable. On a single-core target this still requires a documented publication boundary/order relative to the audio consumer. If storage completion and audio consumption can execute concurrently or on different cores, use target-supported atomics/critical sections with bounded duration; do not assume ordinary C fields are race-free.

CRC failure, short read, long read, or storage error leaves the slot unavailable. A retry uses a fresh load token. No partial payload may be exposed.

## 6. Eviction and prefetch

Eviction candidates are only READY slots with pin count zero. LOADING and pinned READY slots are ineligible.

The replacement policy (LRU, next-use distance, or another deterministic policy) is intentionally undecided. Selection must be bounded and must not scan unbounded metadata in the audio callback. Cache sizing and prefetch depth must be selected from measured concurrent voice demand and storage latency, not guessed from host tests.

Prefetch is scheduled from voice position and page boundaries. It must account for the time required to finish the current page and the measured worst-case storage read + validation + publication latency. Duplicate requests for an already LOADING or READY matching key should coalesce rather than consume another slot.

## 7. Underrun behavior — provisional proposal

**Proposed default, not owner-approved:** if a voice reaches a page boundary and its next page is not READY, output zero-valued samples for the unavailable portion of that callback quantum while advancing the voice's playback phase/cursor by the corresponding frame count. Do not block, busy-wait, repeat stale samples, or perform I/O in the audio callback.

This policy is deterministic and bounded, but it can create an audible dropout and may interact with loop boundaries and envelopes. Before implementation acceptance, tests must define behavior for:
- missing first page at note-on;
- missing middle page;
- loop wrap when loop-start page is not READY;
- note-off/release while a page is missing;
- voice stealing while a page is pinned;
- late completion after the voice has ended.

A different policy requires an explicit design decision and equivalent bounded-time tests.

## 8. Directory/bank replacement barrier

A new directory generation may become active only after a controlled commit barrier proves that no old-generation references remain in:
- active and releasing voices;
- note/event queues and deferred commands;
- prefetch/load requests and in-flight storage completions;
- cache pin handles or other retained pointers.

The current host reference model takes the conservative route: it rejects generation activation while any old-generation LOADING slot or pinned READY slot remains, then invalidates unpinned old-generation READY slots. Old-generation LOADING slots must first be failed/cancelled or completed. A bank swap must not invalidate memory still referenced by an audio callback.

The current two-bank sample manager and S7PG slot loader are not claimed to implement this barrier. They remain unchanged by this proposal.

## 9. Real-time and memory constraints

The audio callback may perform only bounded in-memory operations: inspect state, use a pinned READY payload, advance cursors, and apply the selected underrun behavior. It must not allocate, free, read storage, wait on a lock, calculate CRC, or traverse unbounded queues.

Before choosing cache slot count, measure and document:
- per-slot payload + metadata RAM;
- directory RAM and ownership;
- stack high-water marks;
- maximum simultaneous active/releasing voices and distinct pinned pages;
- storage worst-case latency under contention;
- prefetch lead time and cache-miss frequency;
- audio callback worst-case execution time at the target sample rate and quantum;
- behavior under LCD/MIDI/UI stress.

If the cache cannot guarantee a page is resident before use, underrun remains a supported bounded condition rather than a reason to block the callback.

## 10. PI32v2 concurrency boundary discovered (adapter still pending)

The pinned Dinghy platform contract says `app_audio()` runs in the audio interrupt, while `app_main()` owns the polling loop. Its rules require sharing through volatile variables with one writer each and explicitly warn that a struct is not an atomic publication unit. The pinned HAL exposes `fm1_irq_off()` and `fm1_irq_on()` in `firmware/hal/fm1_irq.h`.

The reference implementation now has a compile-time FM-1 path (`S760_PAGE_CACHE_FM1_TARGET`) that uses the pinned HAL's `fm1_irq_off()` / `fm1_irq_on()` around bounded main-loop metadata transitions. The target compile probe builds this path with the pinned PI32v2 compiler. `fm1_irq_on()` unconditionally enables interrupts, so callers of main-loop APIs must enter with interrupts enabled and must not be nested inside another IRQ-disabled critical section.

The required ownership split is:

- `init` must run before audio interrupts are enabled and before any ISR can call `pin` or `unpin`.
- Main loop only: `reserve`, `complete`, `fail`, `evict`, and `activate_generation`. These calls are non-reentrant and must enter with interrupts enabled; do not call them from a nested/previously masked critical section because `fm1_irq_on()` unconditionally enables interrupts.
- Audio ISR only: `pin` and `unpin`. The ISR is the sole writer of pin accounting.
- `complete` requires its source payload to remain stable for the whole call and not overlap the destination cache-slot payload.
- Main-loop eviction and generation activation mask interrupts around pin-count checks and metadata invalidation. The slot metadata is cleared without touching the 1024-byte payload while interrupts are masked.
- Payload copy and CRC validation occur while the slot remains LOADING and outside the critical section. READY is published only after a compiler-visible barrier and a short interrupt-masked final state transition.
- The ISR observes the volatile READY state, executes a compiler barrier, then uses the payload. Main-loop invalidation cannot race an ISR pin/unpin because it masks interrupts.
- Critical sections are bounded to scans of eight slots and small metadata updates; they contain no storage I/O, CRC calculation, or payload copy.

This is still not a target-runtime validation. The host test build uses no-op critical-section macros and remains single-threaded. The PI32v2 compile probe verifies the HAL-backed code path compiles, but it does not demonstrate audio-interrupt timing, actual concurrent execution, or hardware behavior. Relevant pinned platform references: [Dinghy RULES.md](https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/docs/RULES.md), [Dinghy API.md](https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/docs/API.md), and [fm1_irq.h](https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/hal/fm1_irq.h).

## 11. Current reference implementation boundary

`firmware/common/s760_sample_page_cache.c/.h` implements a fixed eight-slot, 1024-byte-per-slot host reference model. It covers reservation/coalescing, token-checked completion, exact-length and CRC validation, pin/unpin handles, explicit eviction, and a conservative generation barrier. It intentionally does not choose an eviction policy or perform storage I/O. The FM-1 compile path masks interrupts for main-loop metadata transitions; API call contexts are constrained as stated in section 10.

This code is not yet a production cache: state ownership is single-threaded in the model, and the READY publication comment requires a platform-specific bounded synchronization mechanism before concurrent audio consumption. Do not call it ISR-safe or wire it into voices until the concurrency contract is implemented and target-reviewed.\n\nA separate bounded helper, `s760_sample_prefetch_plan()`, now computes an ordered, duplicate-free list of page indices touched by a fixed lookahead horizon (maximum 4096 frames). It follows the sample engine's end-exclusive loop-wrap rule and stops at the end of non-looping samples. It performs no storage I/O, cache mutation, scheduling, or voice integration. Host tests cover page boundaries, loop wrap, short-loop deduplication, capacity failure, and argument bounds. This is a page-selection primitive only; it does not yet prove that storage completes before playback reaches a page.

## 12. Required verification before implementation acceptance

### Host model/tests
- Exhaustive state-transition tests for EMPTY/LOADING/READY.
- READY publication only after exact length and CRC validation.
- Stale load token and stale generation completion rejection.
- No eviction of LOADING or pinned READY slots.
- Pin/unpin handle validation; reject double release, underflow, overflow, and stale handles.
- Duplicate request coalescing.
- Failed reads and CRC errors leave no visible payload.
- Generation replacement blocked while old-generation references remain.
- Late completion after voice end or generation switch cannot resurrect stale data.
- Deterministic underrun tests for the cases in section 7.
- Property/fuzz tests for token, generation, slot, and reference-count boundaries.

### Target evidence
- PI32v2 compile and link with pinned toolchain.
- RAM map proving cache + directory fit with stack and other runtime allocations.
- Target timing under worst-case concurrent voice/UI/MIDI/storage load.
- Hardware playback validation including page transitions, loops, note-off, voice stealing, and induced storage delays.

A host model is necessary but does not establish target concurrency safety or real-time performance.

## 13. Explicit non-goals

This proposal does not implement a cache, storage backend, DMA path, page scheduler, voice integration, stereo SMT, multi-partial routing, compression, sample-pack conversion, licensed SysEx, iOS transfer, or hardware validation. It does not authorize changing existing S7PG playback semantics.


## Bounded ISR-to-main-loop page request queue

The page request queue is a separate single-producer/single-consumer primitive:

- Producer: audio ISR only.
- Consumer: main loop only.
- Queue capacity: 16 entries allocated, 15 usable (one slot distinguishes full from empty).
- Entry: generation, sample ID, page index; no payload pointers.
- Main-loop drain is capped at 8 entries per call.
- On full queue, the producer returns failure and increments an overflow counter. Existing queued requests remain intact; no blocking, allocation, storage access, or cache mutation occurs in the ISR.
- Initialize before enabling audio interrupts.

The queue deliberately does not deduplicate requests. The main-loop consumer must use the page cache's keyed reserve/coalescing operation to collapse duplicate requests and must discard stale-generation requests before storage I/O. Queue overflow is a measurable prefetch-admission miss; it must not be hidden as successful loading. Playback underrun policy and any silence/hold behavior remain a separate integration layer.

The new queue is host-tested for FIFO ordering, bounded drain, capacity/overflow, wraparound/reuse, and invalid arguments. It is also compiled as a standalone PI32v2 object by the non-flashing target probe. It is not yet wired into the live audio callback or storage service.


## Main-loop page request consumer — reference implementation

`s760_sample_page_request_consumer.c/.h` now provides the next bounded layer between the ISR queue, immutable S7DR directory metadata, the page cache, and a storage-read callback.

- Drains at most eight queue entries per call.
- Rejects requests whose generation differs from the cache's active generation before any storage access.
- Resolves sample ID and per-sample page index through the validated directory; checks the resulting global page index and page identity.
- Calls `s760_page_cache_reserve()`; duplicate LOADING/READY keys coalesce and do not trigger another read.
- Reads only newly reserved pages into a caller-owned fixed 1024-byte workspace; the staging buffer is not placed on the main-loop stack. Storage access is never performed by the ISR.
- Calls `complete()` for exact-length/CRC validation and READY publication; read failures call `fail()`.
- Reports per-call counters for stale and invalid requests, coalescing, reservations, successful loads, storage errors, and cache errors.

The storage callback is synchronous in this reference implementation and must return the exact requested byte count after filling that many stable bytes; negative values signal I/O failure and short reads are rejected. The caller owns one statically or otherwise safely allocated workspace per consumer instance; the workspace size must be included in the target RAM budget. The consumer also assumes the directory was previously accepted by the S7DR parser and defensively checks the published sample/page count limits. This is a deliberately narrow adapter contract, not yet a production storage scheduler: worst-case read latency, asynchronous I/O, cancellation, retry policy, eviction selection, and contention are not solved here. A request that coalesces with an existing LOADING entry is not treated as loaded; the original owner remains responsible for completion.

Host tests cover successful load, duplicate coalescing, stale-generation rejection, invalid sample/page references, storage failure, and CRC failure. The host workflow runs the consumer under ASan/UBSan; the PI32v2 probe compiles it as a separate object. It is not linked into the application or connected to live playback. No physical flash read/write or firmware flash has been performed.


**Target storage integration gate:** The pinned Dinghy storage path and current FM-1 slot ownership have now been audited in [`S760_DINGHY_PAGE_STORAGE_ADAPTER_AUDIT.md`](S760_DINGHY_PAGE_STORAGE_ADAPTER_AUDIT.md). The S7DR `storage_offset` field has no approved physical-base/region contract, and the current S7PG slot packer does not produce an S7DR page store. Do not connect this consumer to `st_read()` or the existing slot region until that mapping is approved.

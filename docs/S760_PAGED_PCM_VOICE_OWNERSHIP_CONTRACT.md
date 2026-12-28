# S-760 paged PCM voice ownership contract

**Status:** DESIGN PROPOSAL — not implementation approval.  
**Scope:** Roland S-760 × FM-1 paged PCM playback, page-cache pin ownership, frame resolution and voice lifecycle.  
**Format baseline:** Owner-approved G0 decision: S7DR v1 directory entries describe raw mono PCM16 page payloads, at most 512 frames / 1,024 bytes per page. S7PG v1 remains a separate self-describing import/sample-payload format.  
**Related project documents:**
- [S-760 page pipeline integration design](architecture/s760-page-pipeline-integration-design-2026-12-28.md)
- [S-760 page request pipeline integration contract](S760_PAGE_REQUEST_PIPELINE_INTEGRATION_CONTRACT.md)
- [S-760 G0 owner decision](architecture/s760-page-pipeline-g0-owner-decision-2026-12-28.md)
- [S-760 G1 source reconciliation audit](architecture/s760-page-pipeline-g1-parser-reconciliation-audit-2026-12-28.md)

This document specifies the missing G3 boundary. It does not authorize implementation, alter existing cache APIs, approve page-miss sound, approve looping, select physical storage, or establish RAM/timing budgets.

## 1. Problem statement and non-negotiable boundary

The current contiguous PCM voice API accepts a sample descriptor containing a pointer to a contiguous PCM16 buffer. An S7DR sample is instead represented by multiple independently cached pages. A page pointer cannot be passed to the existing contiguous renderer as if it represented the complete sample: frame access would become invalid at the first page boundary.

The paged renderer must therefore use a separate page-source interface. It must not reinterpret or weaken the existing contiguous `s760_pcm_sample_t` contract.

Real-time boundary:

- Audio ISR may resolve metadata, inspect cache state, acquire/release page pins, enqueue bounded page-miss requests and read bytes from already READY, pinned pages.
- Audio ISR must not read storage, parse S7DR, calculate page CRC, allocate memory, block, wait for the main loop, or perform unbounded searches.
- Main loop owns directory publication, cache reservation/completion/failure, storage reads and eviction.
- Cache payload memory is readable by a voice only while that voice owns a valid pin handle for the page.

## 2. Immutable sample descriptor

A paged sample descriptor is immutable for the lifetime of every voice referencing it. It should contain or resolve to:

- library/media generation;
- sample ID;
- total frame count;
- sample rate;
- root key and tuning metadata supported by the selected format;
- page count and page geometry;
- loop metadata only if the selected implementation explicitly supports it.

The descriptor must not contain a raw cache payload pointer. It must not depend on a mutable directory entry being rewritten in place.

Patch/Performance changes do not by themselves change the library generation. A sounding voice retains its descriptor and page pins through its release tail. A library/media replacement is a separate generation transition (Section 8).

**Initial loop scope:** looping remains disabled unless and until the owner separately approves loop semantics and the required tests. The renderer must not infer loop support merely because source metadata contains loop fields.

## 3. Page identity and handle

The logical page key is:

`(generation, sample_id, page_index)`

The cache's physical slot index is an implementation detail and is not a stable page identity.

A successful acquisition returns an opaque handle containing enough information to reject stale or mismatched release attempts. At minimum the handle must bind:

- cache slot index;
- load token;
- generation;
- sample ID;
- page index.

A handle is a single ownership token. Copying it does not create another pin. If multiple independent owners need the same page, each must acquire its own pin and receive its own releasable handle.

### 3.1 Required atomic operation: lookup-and-pin

The existing conceptual `pin(slot_index)` operation is insufficient for a renderer that knows only a logical page key. A separate lookup followed by pin is unsafe: the main loop could evict and reuse the slot between those operations.

The required semantic operation is:

`acquire_page(key, out_handle, out_view) -> READY | LOADING | MISSING | STALE | ERROR`

It must perform key lookup, READY validation and pin-count increment as one atomic operation relative to main-loop cache mutation. It must not return a view unless the pin has been acquired successfully.

Bounded implementation requirement:
- Search is bounded by the fixed cache slot count (currently eight in the prior design).
- Main-loop reserve/complete/fail/evict/generation transitions must exclude the ISR during the critical mutation window using the target-approved IRQ lock.
- ISR acquisition must not call a blocking lock. The exact target memory-order and interrupt-exclusion proof is a G4 target gate.
- The result must distinguish a matching LOADING page from a page that is not present; callers must not treat both as a permanent error.

No implementation of this operation is asserted to exist today.

### 3.2 Pinned page view

A successful acquire returns a read-only page view with:
- pointer to the page payload;
- valid frame count;
- page index and logical first-frame index, or equivalent validated metadata;
- the associated handle.

The view is valid only while its exact handle remains pinned. The caller must not cache the pointer after releasing the handle. The renderer must validate in-page frame offsets against the view's valid frame count before reading.

The API should not expose mutable cache slot internals as the public renderer interface. A handle-validated accessor or an acquire result that carries the view is preferred over direct access to `cache->slots[slot].payload`.

## 4. Frame resolution and interpolation

For a non-looping sample with page size (P) frames, absolute frame (f) maps to:

- page index: `f / P`;
- in-page frame: `f % P`.

The final page may contain fewer than (P) frames. The directory's `first_frame` and `frame_count` remain authoritative; do not assume every page except the last is full unless the validated S7DR contract guarantees it for that sample.

The resolver must check:
- `f < total_frames`;
- page identity matches the active descriptor generation and sample ID;
- resolved in-page frame is below the page's actual `frame_count`;
- byte offset calculation is checked and remains within the payload view.

### 4.1 Linear interpolation across a page boundary

For linear interpolation at fractional position (x), the renderer may need samples at `floor(x)` and `floor(x)+1`. If those frames belong to different pages, both pages must be READY and pinned before dereferencing either page's data.

Required order:
1. Resolve and acquire the page containing the first frame.
2. Resolve and acquire the page containing the second frame if it is different.
3. Read both samples only after all required acquisitions succeeded.
4. Release any temporary page pin after the interpolation operation if it is not retained as the voice's current page.
5. On a missing adjacent page, follow the explicit miss policy; never read beyond the first page's payload.

If the second frame is the final sample boundary, the renderer must use a documented end-of-sample rule (for example, clamp to the final valid frame) rather than calculate an out-of-range page. The precise interpolation/end rule must be covered by tests before implementation.

A voice may therefore need two simultaneous page pins at a boundary. Prefetch policy can increase that number further and must be budgeted separately.

## 5. Voice ownership lifecycle

Each active voice owns zero or more page handles. The voice object is the authoritative owner; a global cache pin count alone does not identify which voice must release a pin.

### 5.1 Start

- Resolve the selected immutable sample descriptor.
- Acquire the page required for the initial frame.
- If READY, retain its handle as the voice's current-page pin.
- If LOADING or MISSING, do not fabricate a sample pointer. Enter the defined pending/underrun state and request the page at most once under the pending-request policy.
- If acquisition reports STALE or descriptor generation mismatch, reject the start.

### 5.2 Page transition

When a voice advances into another page:
- Acquire the new page before releasing the old page if any current render or interpolation operation may still read the old page.
- Switch the voice's current-page handle/view only after the new page is acquired.
- Release the old handle exactly once after the last possible read from it.
- Never retain a payload pointer after its handle is released.

If the new page is not READY, keep no invalid view. The voice follows the approved miss policy; it must not continue reading the old page as though it contained the new frame.

### 5.3 Release tail and voice end

A voice that enters its release envelope may continue reading sample data until the release tail is complete. Its page pins must remain valid for every page it may read during that tail.

At final voice retirement:
- stop all future reads from the voice;
- release every owned handle exactly once;
- clear the voice's handle state;
- only then mark the voice slot reusable.

Do not release pins at Note Off if the release envelope still reads PCM.

### 5.4 Voice stealing

Voice stealing must retire the victim's page ownership before the voice slot is reused. The sequence must be deterministic and must not expose a reused voice object with stale handles.

If the new voice starts on the same page as the victim, it still requires a distinct acquisition/pin unless an explicit ownership-transfer primitive is designed and proven. Do not copy the victim's handle into the new voice.

### 5.5 Exactly-once release and defensive checks

Every successful acquire creates exactly one obligation to release. Every release must validate the full handle identity (slot, token, generation, sample ID and page index) before decrementing the pin count.

- Double release must be rejected and must not decrement a different page's pin count.
- A stale handle must not unpin a slot that has since been reused.
- Pin-count overflow must fail acquisition without changing ownership.
- Voice reset/steal paths must share one retirement routine so no path silently leaks or double-releases a handle.
- Debug/test builds should expose per-voice held-handle counts and cache pin totals for invariant checks.

## 6. Page-miss request policy

A cache miss is not permission to enqueue the same request every sample or render quantum.

Each voice (or a bounded shared request tracker) needs a pending key state:
- generation;
- sample ID;
- page index;
- request state (not requested / queued-or-loading / retry eligible);
- bounded retry or suppression information.

Required behaviour:
1. On first MISSING result, enqueue one SPSC request if the queue accepts it.
2. On LOADING, do not enqueue a duplicate request.
3. On queue overflow, record the overflow and retain enough bounded state to retry later; do not spin in the ISR.
4. On READY, clear pending state and acquire the page.
5. On failed load, retry only under a defined bounded policy.
6. On generation change or voice retirement, invalidate that voice's pending request state.
7. Queue and cache counters must distinguish misses, coalesced requests, queue overflow, cache-full failures, storage failures, retries and late completions.

The exact retry interval, suppression table capacity and recovery policy remain open design choices. The existing consumer's cache-full request loss and immediate retry on a new request are characterized behaviours, not an acceptable final streaming policy by default.

## 7. Underrun behaviour

No final audible policy is owner-approved in this document.

A candidate real-time-safe policy is:
- output silence for the affected voice contribution while the required page is unavailable;
- continue phase/cursor advancement;
- count missing frames/blocks;
- request the page once under Section 6;
- never block the ISR and never reuse samples from a different page or generation.

This remains a **DESIGN PROPOSAL**, not an accepted product behaviour. Alternatives such as holding phase, restarting at the next page, or retiring a voice after a bounded miss duration require an explicit owner decision and listening/behavioural tests.

For interpolation where the current page is READY but the next page is missing, the renderer must not read beyond the current page. The fallback (silence, clamp, or another explicitly specified edge rule) must be selected and tested. Do not silently clamp across an unavailable page unless that behaviour is approved.

## 8. Generation changes and late completion

A library/media generation identifies one immutable mounted directory and its page payload address space.

- Patch and Performance changes do not create a new media generation.
- A new generation must not become active while old-generation voices can still read pinned pages.
- Cache generation activation must reject while old-generation pins or LOADING reservations remain, unless a separately approved stop/release barrier has retired them.
- Old queued requests must be discarded before storage access.
- A completion for an obsolete generation/token must fail publication and must not make a page READY.
- Voice descriptors, pending requests, page handles and cache keys must all agree on generation.

A generation transition requires a barrier:
1. Stop creating new voices against the old generation.
2. Retire or complete release tails for all old-generation voices.
3. Release every old-generation page handle.
4. Resolve/cancel all old-generation LOADING reservations according to the consumer contract.
5. Drain or invalidate old-generation queued requests.
6. Activate the new generation.
7. Publish the new immutable directory/descriptor set and reopen voice creation.

The exact publication order between directory and cache generation must be made atomic from the ISR's perspective. No voice may observe a new directory with an old cache generation, or vice versa.

## 9. Resource budget and maximum pin count

Do not infer the maximum number of pinned pages from the number of voices alone.

The required budget must account for:
- maximum simultaneous voices;
- one current page per voice;
- a second page during cross-boundary interpolation;
- any explicit prefetch pins;
- release-tail voices;
- temporary acquisitions during voice transitions;
- cache slots occupied by LOADING pages.

Before G4, calculate and prove:
- worst-case number of simultaneously pinned pages;
- whether the eight-slot cache can satisfy that bound while preserving useful unpinned capacity for page loading;
- behaviour when all evictable slots are pinned or LOADING;
- per-voice handle storage and alignment;
- total cache, directory, queue, descriptor, voice and workspace RAM under the exact PI32v2 compiler.

Do not increase the cache size or reduce the number of voices as an implicit fix. Any such change requires a separately reviewed budget and owner decision.

## 10. Required host test matrix

All tests below are proposed. They are not claims of existing test coverage or passing CI.

| ID | Scenario | Required assertion |
|---|---|---|
| S760-PAGED-VOICE-001 | Acquire by logical key | READY page is found and pinned in one atomic operation |
| S760-PAGED-VOICE-002 | Key absent / page LOADING | Correct MISSING versus LOADING result; no invalid view |
| S760-PAGED-VOICE-003 | Eviction race | Main-loop eviction cannot reuse a slot between lookup and pin |
| S760-PAGED-VOICE-004 | Handle validation | Wrong token/generation/sample/page cannot release a live pin |
| S760-PAGED-VOICE-005 | Double release | Second release is rejected; pin count remains correct |
| S760-PAGED-VOICE-006 | Page view lifetime | Payload access is valid while pinned and forbidden after release |
| S760-PAGED-VOICE-007 | First/middle/final page mapping | Absolute frame maps to correct page and in-page offset |
| S760-PAGED-VOICE-008 | Partial final page | Last valid frame succeeds; first invalid frame is rejected |
| S760-PAGED-VOICE-009 | Cross-page interpolation | Both pages are pinned before either boundary sample is read |
| S760-PAGED-VOICE-010 | Missing adjacent page | No out-of-bounds read; approved fallback is applied |
| S760-PAGED-VOICE-011 | Page transition | New page acquired before old page release when old data may still be read |
| S760-PAGED-VOICE-012 | Release tail | Pins remain held until the final PCM read in the release tail |
| S760-PAGED-VOICE-013 | Voice stealing | Victim handles released exactly once before voice slot reuse |
| S760-PAGED-VOICE-014 | Late completion after retirement | Completion cannot revive a retired voice or publish stale page data |
| S760-PAGED-VOICE-015 | Queue overflow | ISR does not spin; bounded retry state remains coherent |
| S760-PAGED-VOICE-016 | Generation switch | Old voices/handles block activation; stale queued work is discarded |
| S760-PAGED-VOICE-017 | Cache fully pinned | Acquire/load fails deterministically without evicting a pinned page |
| S760-PAGED-VOICE-018 | Loop disabled baseline | No loop metadata causes an implicit wrap or extra page read |

Tests should use deterministic fake pages and explicit pin accounting. Add sanitizer runs for host memory safety. Target-only concurrency, ISR WCET, interrupt masking and memory-order claims require separate PI32v2 evidence and cannot be established by host tests alone.

## 11. Implementation gates

| Gate | Scope | Exit evidence | Not authorized by passing |
|---|---|---|---|
| G0 | Canonical format | Owner-approved S7DR v1 raw PCM16 page contract — complete | Physical storage or playback |
| G1 | Directory parser | Exact-SHA parser tests and format vectors | Storage I/O or playback |
| G2 | Queue/cache/consumer | Reconciled APIs, pin/eviction tests, bounded retry/backpressure | PCM renderer |
| G3 | Paged resolver and voice ownership | Test matrix above, exact-SHA host evidence, review of all lifecycle paths | Physical storage mapping or hardware playback |
| G4 | PI32v2 integration | Target link/map/RAM, ISR WCET, main-loop budget, atomicity and memory-order evidence | Firmware flash |
| G5 | Hardware validation | Separate pre-flash/rollback approval and explicit test authorization | Automatic merge |

## 12. Open owner decisions

The following must remain open until explicitly decided:
1. Audible page-miss behaviour and interpolation fallback.
2. Whether and when looping is supported.
3. Maximum allowed miss duration before voice retirement or recovery.
4. Whether media replacement is allowed while voices are active, or requires a full stop/release barrier.
5. Final voice count, cache capacity and prefetch policy after target RAM/WCET measurements.
6. Exact target atomicity mechanism for ISR lookup-and-pin and handle release.

**Current conclusion:** the page-cache modules alone do not provide safe paged PCM playback. A G3 implementation must first provide atomic key-based lookup-and-pin, a handle-bound read-only page view, and exactly-once per-voice handle ownership across interpolation, page transitions, release tails, voice stealing and generation changes. No such implementation or hardware proof is claimed here.

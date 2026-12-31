# S-760 G3 paged PCM engine — implementation record

**Status:** Initial isolated implementation; strict C99 and ASan/UBSan host tests pass on exact candidate SHA `170ede01f5913aead26024da97a30ffd9af4fd65`. PI32v2 object compilation/size probe is pending. Not accepted for live audio integration.
**Branch:** `feat/s760-g3-paged-pcm-engine-2026-12-31`
**Baseline:** PR #37 head `a815695d92539a6e2e0fa222f50807f31c18e743`
**Architecture:** A — separate paged PCM engine. The existing `s760_pcm_sample_t`, `s760_pcm_voice_t`, and `s760_pcm_render()` are not modified.

## 1. Scope implemented

New files:
- `firmware/common/s760_paged_pcm.h`
- `firmware/common/s760_paged_pcm.c`
- `tests/s760_paged_pcm_test.c`
- `.github/workflows/s760-g3-paged-pcm.yml`

The new engine has a separate voice table and a separate page-source path. It reuses only the existing public pitch-step calculation and reproduces the contiguous renderer's fixed-point interpolation, envelope, velocity, pan and Q15 saturation arithmetic.

A paged descriptor is copied from a validated S7DR directory entry and binds generation, sample ID, page-table range, total frames, sample rate, root key and fine tune. The directory must remain immutable for the descriptor/voice lifetime.

## 2. Page acquisition and lifetime

- The ISR-side lookup scans the fixed eight-slot cache and matches generation, sample ID and page index.
- A READY match is pinned before the handle is returned. LOADING and MISSING are distinct results.
- The handle binds the cache handle/token to sample ID and page index.
- Frame reads revalidate slot state, token, generation, key and in-page bounds before reading little-endian PCM16.
- The renderer never retains a raw payload pointer.
- Cross-page interpolation acquires both page pins before reading either frame. After both reads, the old page is released and the new page pin becomes the voice's current pin.
- Every voice retirement path funnels through one retirement helper. It releases the current pin on natural end, release-tail completion, phase overflow, invalid source state and voice steal.
- The existing contiguous engine source and tests are not changed.

The lookup-and-pin sequence is bounded by eight cache slots. It relies on the existing single-core contract: main-loop cache mutations mask interrupts, while the audio ISR is the only pin/unpin caller. This is not yet a hardware proof. Target atomicity and interrupt interleaving remain G4 gates.

## 3. Initial playback semantics

- Loop metadata is ignored; G3 v1 is non-looping.
- The last valid frame clamps the interpolation neighbour to itself.
- If either frame needed for interpolation is unavailable, that output frame is silence and phase continues.
- Release-envelope time also advances during a page miss.
- A page request is queued through the existing bounded SPSC queue.
- A per-voice latch prevents enqueueing the same missing page on every output sample. Queue-full attempts are retried at most once per render call.

**Known limitation requiring a policy decision:** once a request has been accepted by the queue, the voice keeps it latched until the page becomes READY. If the main-loop storage read fails and the cache reservation is cleared, this voice does not autonomously re-request that page. A later voice activation can request it again. A bounded retry/backoff policy needs an explicit completion/failure signal or a separately approved policy; this implementation does not invent retry constants.

## 4. Host test coverage

The initial G3 test executable covers:
- cross-page interpolation with both pages pinned before the reads;
- partial final-page bounds through frame lookup and retirement;
- missing adjacent page produces silence and phase advance;
- one latched request rather than repeated per-sample queue traffic;
- release-tail pin retention through the final render sample;
- voice stealing releases the victim pin before slot reuse;
- contiguous/paged output parity for a fully resident fixture.

The workflow runs strict C99 and ASan/UBSan against the exact candidate checkout. Passing these tests will establish host behavior only.

## 5. Explicitly not claimed

This implementation does not establish:
- target ISR atomicity, interrupt priority/nesting or memory-order correctness;
- PI32v2 object/linker RAM fit for the new engine and voice structures;
- ISR WCET or main-loop request/storage budgets;
- physical storage mapping, storage read latency or real page publication;
- production app integration or audible FM-1 playback.

No existing contiguous PCM source, app audio callback, storage map, firmware image or flash operation is changed.

## 6. Next review gates

1. Correct and pass exact-head strict C99, ASan and UBSan tests.
2. Review every page-pin path and compare pin counts against voice ownership.
3. Add exact-head PI32v2 compile and size evidence for the new translation unit; keep it separate from hardware runtime proof.
4. Decide the bounded retry/failure recovery contract.
5. Calculate worst-case G3 voice/page pin RAM and the eight-slot cache interaction before any live integration.
6. Only after those gates, prepare a separate production-app integration proposal.

## 7. Exact-head host evidence — 31 Dec 2026

Candidate SHA: `170ede01f5913aead26024da97a30ffd9af4fd65`.

- [G3 paged PCM host workflow run #4](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52871812298) — success.
- Strict C99 build and G3 test executable — success.
- AddressSanitizer and UndefinedBehaviorSanitizer build and execution — success.

The test suite includes cross-page interpolation, missing-page silence and request latching, release-tail pin retention, voice-steal cleanup and contiguous-renderer output parity. This is host-only evidence; target compile and hardware behaviour remain separate gates.

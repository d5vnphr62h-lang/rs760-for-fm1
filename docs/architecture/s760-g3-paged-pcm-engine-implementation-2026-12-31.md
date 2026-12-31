# S-760 G3 paged PCM engine — implementation record

**Status:** Initial isolated implementation; exact-head strict C99, ASan/UBSan, G1/G2 regressions and PI32v2 object compile/size probe pass on candidate SHA `ade1e61ddfd8b90e157edb488c35912794b354fb`. Not accepted for live audio integration. Not accepted for live audio integration.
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

**Initial implementation limitation (superseded by section 12):** the first version kept an accepted request latched until READY and did not recover from a cleared reservation after storage failure. The later reverse failure-notification channel and four-render cooldown in section 12 supersede that initial behaviour. The main-loop consumer's bounded storage retry table remains authoritative for storage I/O failures.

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

## 7. Exact-head regression and PI32v2 evidence — 31 Dec 2026

**Exact candidate HEAD:** `ade1e61ddfd8b90e157edb488c35912794b354fb`.

**Host CI-PROVEN on this exact HEAD:**
- [G3 paged PCM exact-head host run #17](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52872394192) — success.
- Strict C99 G3 suite — success.
- Existing G1/G2 strict C99 regression suite — success.
- Existing G1/G2 ASan/UBSan regression suite — success.
- G3 ASan/UBSan suite — success.

The G3 tests additionally cover the one-frame partial final page, final-frame interpolation clamp, immediate natural-end retirement, phase-overflow retirement and release-envelope progression during a page miss.

**PI32v2 BUILD-OBSERVED on the same exact HEAD:**
- [G3 PI32v2 object compile and size run #13](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52872394173) — success.
- Pinned compiler: PI32v2 LLVM 23.1.7-2; archive SHA-256 `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257`.
- Pinned Dinghy HAL: `14cda7a85d867d9fce7fdc1359b811866cad360e`.
- G3 paged PCM, cache, queue and directory translation units compiled. The existing `s760_pcm_pitch_step()` remains an external link dependency; the existing `s760_pcm.c` translation unit was not compiled or linked by this isolated probe.
- Object undefined-symbol checks found no 64-bit divide/modulo or atomic runtime helper references.
- Target ABI sizes:
  - `s760_paged_pcm_engine_t`: 448 bytes;
  - `s760_paged_pcm_voice_t`: 100 bytes;
  - `s760_paged_pcm_sample_t`: 28 bytes;
  - `s760_paged_pcm_page_handle_t`: 24 bytes.

The 448-byte engine includes four voice records, source references and statistics. It is an ABI type-size measurement, not an application linker map or total RAM proof. The render function's stack usage and the full linked application remain unmeasured.

## 8. Cache pin bound

The four-voice boundary fixture verifies that all four voices migrate to page 1 and retain one current-page pin each, then release those pins on retirement. It does not instrument the transient peak while a voice acquires both interpolation frames. The renderer processes voices serially: at most four persistent current-page handles plus two temporary handles for the voice currently being processed can be live at once. A dedicated test should exercise the case where that voice's old current page differs from both interpolation pages, and should verify the six-handle source-level bound and exact cleanup. See the G4 measurement plan.

## 9. Remaining G3/G4 decisions and gates

1. **Request failure recovery:** the initial latched-request limitation has been superseded by the reverse failure notification and voice-local four-render cooldown in section 12. Storage I/O retry remains main-loop-owned with bounded 1/2/4 consumer-call backoff.
2. **Cache-full policy:** the consumer scans at most eight slots for an unpinned READY page and retries reservation once. If all slots are pinned or LOADING, it publishes a failure notification; the voice-local cooldown/retry path is covered by the sustained pressure test in section 13.
3. **Target integration:** the isolated G3 object compiles, but it has not been linked into the actual FM-1 application. The readiness gate, static object ownership, ISR call path and directory publication remain unconnected.
4. **Prefetch horizon:** the current renderer requests the adjacent page only when linear interpolation first needs a frame from it (at most one source frame before crossing). This is functionally bounded but is not a credible real-time prefetch horizon until worst-case storage latency and main-loop service time are measured. A configurable lookahead policy is still required.
5. **Target runtime:** ISR lookup/pin atomicity, interrupt ordering, voice render WCET, storage latency and main-loop budget remain unverified.
6. **Application RAM:** the 448-byte G3 engine type must be combined with all actual G2 instances, stacks, audio buffers and other firmware globals in a real linker map.

No production app source was modified. No physical storage adapter, flash mapping, audible playback, firmware flash or PR merge was performed.

## 10. Latest exact-head update

On candidate SHA `ade1e61ddfd8b90e157edb488c35912794b354fb`, both exact-head workflows completed successfully:
- G3 + G1/G2 host and sanitizer regression run #17: success.
- PI32v2 G3 object compile and ABI size run #13: success.

The host suite now also checks that a final partial-page sample retires immediately after its final output frame, that cross-page interpolation retains both pages until both reads complete, and that release-envelope time continues to elapse during page misses. The existing G1/G2 production source files remain unchanged from the PR #37 baseline.

## 11. Owner decisions required before real-time tuning

The first G3 implementation deliberately does not invent the following policies:

- **Prefetch lead:** current demand is one source frame ahead at the interpolation boundary. A real-time lead should be derived from measured worst-case storage-read plus main-loop service latency, with margin.
- **Storage failure retry:** the initial behaviour is superseded by section 12. The consumer's fixed retry table handles storage I/O failure; the reverse failure ring and voice-local cooldown allow bounded voice retry after cache-full notification.
- **Cache-full recovery:** implemented as a main-loop-only round-robin scan of at most eight slots, evicting only unpinned READY pages and retrying reserve once. If all slots are pinned or LOADING, it publishes a failure notification. The 100-cycle all-pinned test is recorded in section 13.

These are deliberately not silently implemented because they affect playback continuity, storage load and page residency. Hardware timing evidence is needed to select the prefetch horizon; retry and eviction semantics need an owner-approved policy.


## 12. Bounded voice retry after cache-full — 31 Dec 2026

The owner-approved G3 follow-up implements a per-voice retry cooldown without adding a second storage retry scheduler.

- A matching reverse failure notification releases that voice's request latch and sets a four-render-call cooldown.
- The cooldown is decremented once per render call, outside the per-output-frame loop. A voice cannot enqueue the same failed page on every render.
- Failure-ring overflow applies the same cooldown to outstanding non-terminal voice requests before the bounded retry path resumes.
- The cooldown is voice-local. A different voice requesting a different page can continue to enqueue and render independently.
- Page changes reset the prior page's cooldown; terminal storage failures remain voice-scoped through the existing FAILED marker.
- The existing main-loop storage retry table remains authoritative for storage I/O failures (maximum three retries with 1/2/4 consumer-call backoff). No duplicate retry table was added.

The G3 host test now checks the full cooldown interval, request recovery after a page becomes available, and independent progress for a second voice. The exact-head CI result for the implementation is recorded by the Actions runs linked from the branch. This does not close G4: ISR timing, application integration, storage latency, and real hardware playback remain unproven.


## 13. Sustained cache pressure and multi-voice page migration — 31 Dec 2026

Candidate test commit: `a1617fe69fb4364ecb61c0784f0d73fd258cbc69`.

The G3 host suite now adds two bounded ownership/stress cases:

- **All eight cache slots pinned:** eight unrelated READY pages are pinned. One voice repeatedly requests a ninth page over 100 cache-full cycles. The test verifies one request per four-render cooldown interval, no duplicate queue traffic between retries, and preservation/release of all eight pins.
- **Four simultaneous page-boundary transitions:** all four voices interpolate across the same page boundary in one render call. The test verifies that each voice migrates its current pin to the new page and that all pins are released exactly once when the voices retire.

Exact-head host workflow:
- [G3 strict C99 + G1/G2 regression + ASan/UBSan run #52973325943](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52973325943) — success on the candidate SHA above.

Exact-head PI32v2 object compile/size workflow:
- [Run #52973325855](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52973325855) — success on the candidate SHA above.

Latest documentation-head verification on `054fb05a7622ba8f121cf80cafbcf3f5829a6084`:
- [G3 exact-head host tests](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52973398879) — success.
- [G3 PI32v2 object compile and size probe](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52973398980) — success.

The follow-on G4 measurement plan is recorded in `docs/architecture/s760-g4-realtime-measurement-plan-2026-12-31.md`. G4 remains open; host and isolated object evidence do not establish physical ISR timing, application RAM fit, or audio continuity.

These tests strengthen host evidence for retry bounding and voice/cache pin ownership. The six-handle transient peak is now measured by the additional test in section 14. Target ISR interleaving and G4 hardware timing/integration gates remain open.


## 14. Six-handle transient pin trace and bounded render divider — 31 Dec 2026

### Six-handle pin ownership

Added `test_stale_current_page_plus_two_interpolation_pages_peaks_at_six_pins()`.
It builds a 512-page directory with one frame per page and non-overlapping
storage extents, uses the candidate Dinghy output rate of 44.1 kHz, and
configures the maximum validated pitch ratio (192 kHz source, +60 semitones,
+100 cents). Four voices first render sequentially from page 0 to page 1.
Their next phase skips across many one-frame pages while all four retain page 1.
The next render makes the first voice temporarily acquire two later pages while
its old page-1 pin and the other three voices' page-1 pins are still live.

A test-only hook samples aggregate cache pin counts after every render-side
pin/unpin. The test asserts a peak of exactly six handles, verifies migration
to the new current page, and confirms all cache pin counts return to zero on
retirement. The hook is compiled only in host tests; the production PI32v2
object is built without it.

### Bounded per-sample scaling divide

The original render scaling helper performed a 64-iteration restoring divide
for every active voice and output frame. The render numerator is strictly
below 2^38: the interpolated sample magnitude is at most 32768, velocity at
most 127, and envelope at most 65535. Added a C99 compile-time assertion for
that bound and a dedicated 38-iteration `div_u38_u32()` helper. The general
64-bit divider remains for release-duration calculation outside the per-sample
scaler. Endpoint tests cover -32768 and +32767 at full velocity/envelope.

PI32v2 disassembly on the exact candidate confirms the new render helper
initializes its loop counter to 37 and decrements through -1 (38 iterations).
With four voices and 256 output frames, this reduces the worst-case restoring
iterations from 65,536 to 38,912 per block. This is a static operation-count
improvement, not a measured cycle/WCET result.

Exact-head verification on `1bac9e46263b5a88f7c3f3a02d1a796341415b22`:
- [Strict C99, G1/G2 regression, ASan/UBSan](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52995575947) — success.
- [PI32v2 compile, ABI size, disassembly and stack-usage artifact](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52995575955) — success.
- Artifact SHA-256: `de72e8953b3211ab358b6ee2160bffd46bba1ac709732b40b2c735918c3b8586`.

The PI32v2 object reports a 160-byte static frame for
`s760_paged_pcm_render`, 52 bytes for `get_frame_page`, 28 bytes for
`read_frame`, 24 bytes for `div_u38_u32`, 16 bytes for
`request_missing_page`, and 16 bytes for
`s760_page_request_queue_push_isr`. These per-function figures are not a
complete ISR stack measurement and do not include the platform interrupt
entry/exit context or an integrated application caller.

G4 remains open for integrated firmware linking, full RAM and stack budgeting,
physical WCET, storage latency, and sustained playback. No firmware was flashed
and no PR was merged.

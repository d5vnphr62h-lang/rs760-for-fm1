# S-760 G3 PCM-engine adapter and retirement boundary

**Status:** DESIGN PROPOSAL — source-audit findings plus proposed interface boundary; not implementation approval.  
**Reviewed branch:** `docs/s760-page-request-pipeline-contract-2026-12-28`  
**Reviewed source revision:** `14eeb22abc975fdece749ee246e8bd2f35c33c88`  
**Source files inspected:**
- `firmware/common/s760_pcm.h` — blob `eb15ba123a04566b519036f33dd836ecc4d303fd`
- `firmware/common/s760_pcm.c` — fetched from the same branch snapshot
- `firmware/common/s760_sample_page.h` — blob `02bd054f7b053fdd7a37ddcd85b47acf9188e324`
- `firmware/common/s760_sample_page.c` — blob `112f859f8d60eaabf65b05d56a51b5e1198d4f88`
- `firmware/fm1/s760_fm1_app.c` — blob `33f9f5f97803d7b74d4226526169ae185306f89e`

**Related contract:** [S-760 paged PCM voice ownership contract](../S760_PAGED_PCM_VOICE_OWNERSHIP_CONTRACT.md)

## 1. Purpose

The G3 voice-ownership contract describes what paged playback must guarantee. This document checks those requirements against the current contiguous PCM engine and identifies the minimum adapter/lifecycle seam required before implementation.

This is not a request to modify the existing PCM engine. It is a design constraint for a future G3 branch. No source, tests, build files, firmware or PR metadata are changed by this proposal.

## 2. Current source facts

### 2.1 The existing engine is contiguous-source only

`s760_pcm_sample_t` contains:
- `const int16_t *pcm`;
- `frames`;
- sample rate, loop metadata, root key and fine tune.

Each `s760_pcm_voice_t` stores a pointer to one `s760_pcm_sample_t`. In `s760_pcm_render()`, the engine reads `s->pcm[index]` and `s->pcm[next]` directly. There is no page resolver, cache handle, page-miss state or paged source abstraction.

The current sample parser `s760_sample_page_parse()` returns a contiguous PCM pointer aliasing the supplied S7PG payload. Its documented caller obligation is to keep that aligned payload buffer alive and immutable while voices use it. It is not a parser for S7DR raw page payloads.

### 2.2 Existing voice handles do not solve page ownership

The current owned-note API returns a generation-tagged voice handle for Note Off. That handle protects MIDI ownership against voice-slot reuse. It does not own cache pages and cannot release page pins.

The distinction must remain explicit:
- **Voice handle:** identifies one activation of a PCM engine voice slot.
- **Page handle:** identifies one acquired cache page pin.
- A voice may own multiple page handles during interpolation or transition.
- Releasing a voice handle is not equivalent to releasing its page handles.

### 2.3 Retirement paths currently have no cleanup hook

The source has several voice retirement paths:
1. Voice stealing: `note_on_internal()` chooses an occupied slot, then clears it with `memset()` before initializing the new activation.
2. Natural sample end: `s760_pcm_render()` sets `active = 0` when the current frame reaches the sample length.
3. Release-tail completion: `s760_pcm_render()` sets `active = 0` when the envelope reaches zero.
4. Phase overflow: `s760_pcm_render()` sets `active = 0` when phase addition would overflow.

None of these paths currently invokes a source-specific retirement callback. Adding page handles to voice state without changing all these paths would leak pins. Releasing pins only from Note Off would also be incorrect because a release tail continues rendering PCM after Note Off.

### 2.4 Current application does not yet instantiate this engine

The FM-1 app source describes itself as a UI/MIDI-control slice and says `app_audio()` is silent. Its app state has bounded placeholder Patch/Partial/Sample structures, but this is not a connected Performance → Patch → Partial → Sample resolver or a live paged PCM path.

Consequently, a G3 adapter must not be presented as an integration patch to a currently active S-760 audio path. It is a new, separately validated audio integration stage.

## 3. Required architectural choice

Do not convert `s760_pcm_sample_t.pcm` into a page-cache pointer or reinterpret the existing pointer as a page. Keep the current contiguous API intact for existing users and tests.

Two approaches are possible:

**A. Separate paged engine/source path (preferred for isolation).**  
Introduce a distinct paged sample descriptor and renderer/source interface. Keep `s760_pcm_sample_t` and `s760_pcm_render()` unchanged. Share only well-reviewed arithmetic helpers (pitch step, interpolation arithmetic, pan/gain) after parity tests.

**B. Generalize the existing engine behind a source-ops interface.**  
Add a source kind and source operations to the engine, while retaining the contiguous source as one implementation. This has a larger regression surface: every render, end-of-sample, loop, release, voice-steal and test path must remain correct for both source kinds.

No owner decision between A and B is recorded here. A is the conservative proposal because it keeps the known contiguous engine contract stable while G3 semantics are proven independently.

## 4. Minimum source operations

A paged source interface must be bounded and allocation-free in the audio path. Exact C declarations are intentionally deferred until the ownership and concurrency semantics are approved.

Required operations and semantics:

| Operation | Context | Contract |
|---|---|---|
| `acquire_frame_page` | Audio ISR | Atomic lookup-by-key + pin; returns READY with handle/view, LOADING, MISSING, STALE or ERROR |
| `read_pinned_frame` | Audio ISR | Reads one validated in-page PCM16 frame only through a currently valid page handle/view |
| `request_page` | Audio ISR | Bounded SPSC enqueue; no storage I/O, retry loop or blocking |
| `release_page` | Audio ISR | Validates full page handle and releases exactly one pin |
| `retire_voice` | Audio ISR | Releases every page handle owned by the retiring voice exactly once and clears source-local state |
| `publish_page` | Main loop | Existing consumer/cache responsibility; not callable from renderer |
| `evict_page` | Main loop | Existing cache responsibility; only unpinned READY pages |

The source interface must not return a raw payload pointer without a pin handle. It must not expose cache slot internals to the PCM renderer.

## 5. Voice lifecycle integration requirements

### 5.1 Voice activation

A voice activation must not become visible as active until its source state is initialized. If the first page is missing, the implementation must represent a pending/underrun voice without a fabricated PCM pointer.

The engine must define whether Note On succeeds with a pending source or returns a distinct pending result. This must not be confused with invalid MIDI input or permanent source failure.

### 5.2 Voice steal

Before a victim voice slot is overwritten:
1. Stop all future rendering through the victim.
2. Invoke the source retirement operation for the victim's page handles.
3. Clear source-local state.
4. Only then initialize and publish the replacement activation.

A replacement activation must never inherit the victim's page handle or page view. If the replacement uses the same logical page, it acquires a distinct pin unless an explicit transfer operation is designed and proven.

### 5.3 Natural end and release-tail completion

Every path that sets a voice inactive must converge on one retirement primitive. That primitive must:
- be safe to call at most once per activation;
- release all held page handles;
- invalidate source-local views and pending request state;
- preserve diagnostic counters;
- mark the voice slot reusable only after ownership cleanup.

The release-tail path must retain page pins until after the final PCM read used to produce the last nonzero release sample. Note Off is not the retirement event.

### 5.4 Phase overflow and error retirement

Phase overflow, invalid source state and any future fatal renderer condition must use the same retirement primitive. Do not add a direct `active = 0` assignment in a new code path without demonstrating that source cleanup occurs.

### 5.5 Handle identity

The existing voice generation handle must continue to protect stale MIDI Note Off operations. Page handles must independently validate slot, token, generation, sample ID and page index. The two generations have different purposes and must not be conflated.

## 6. Interpolation and phase semantics

The contiguous renderer currently reads `index` and `index + 1` (or applies its current end/loop rule) and linearly interpolates using the low 32 bits of phase. A paged renderer must preserve the arithmetic contract where applicable, but it must resolve each required frame independently.

At a page boundary:
- both page pins must be held before reading samples from both pages;
- the second frame may be in the next page;
- the last sample of a non-looping sample must follow an explicit end rule;
- an unavailable adjacent page must use an owner-approved fallback and must never cause an out-of-bounds read.

The existing contiguous renderer's loop wrap must not be copied into S7DR paged playback until loop semantics are approved. The current G0 decision leaves looping as a separate open decision.

## 7. Host test structure before any target integration

G3 host tests should be split into independently testable layers:

1. **Page cache/source adapter tests:** atomic key acquisition, READY/LOADING/MISSING distinctions, stale handles, pin count overflow, eviction exclusion, payload-view lifetime.
2. **Frame resolver tests:** first/middle/final page mapping, partial final page, checked frame/byte bounds.
3. **Renderer tests:** same fixed-point pitch/interpolation vectors as the contiguous renderer where semantics match; cross-page interpolation; unavailable adjacent page; sample end.
4. **Lifecycle tests:** voice steal, natural end, release completion, phase overflow, explicit retirement and double-retirement protection; every path must leave page pin counts balanced.
5. **Request tests:** one request per pending key, queue-full behaviour, retry eligibility, generation invalidation and late completion.
6. **Parity tests:** contiguous-source output remains unchanged for existing vectors; paged-source output matches a contiguous reference fixture when all pages are READY and the same interpolation/end rules apply.

A key invariant for every lifecycle test is:

`acquired_page_pins == released_page_pins + currently_owned_page_pins`

At final voice retirement, the voice-owned term must be zero. At engine teardown, all terms must balance to zero.

Host tests cannot prove target ISR atomicity, interrupt-mask correctness, WCET or memory-order behaviour. Those remain G4 target gates.

## 8. Proposed G3 acceptance criteria

G3 must not be called complete until all of the following hold on an exact candidate SHA:

- A paged descriptor is immutable for the full lifetime of all referencing voices.
- Key-based lookup-and-pin is atomic relative to main-loop cache transitions.
- No page view can be used after its handle is released.
- Cross-page interpolation holds all required pins before dereferencing.
- Voice steal releases victim pins before slot reuse.
- Natural end, release-tail completion and phase overflow all retire source ownership.
- Every page handle is released exactly once; stale and duplicate release attempts are rejected.
- Pending requests are bounded and do not enqueue every render sample.
- Existing contiguous PCM tests remain green without changed expected outputs.
- New host tests pass strict C99, ASan and UBSan.
- The exact tested source SHA and test commands are recorded.

## 9. Explicitly unresolved

This proposal does not choose:
- audible page-miss behaviour or interpolation fallback;
- loop semantics;
- retry/backoff constants or pending-key table capacity;
- source architecture A versus B;
- final voice count, cache size or prefetch depth;
- exact PI32v2 atomicity/IRQ wrapper mechanism;
- target RAM and ISR/main-loop timing budgets.

**Conclusion:** the first G3 coding task is not simply to add a page pointer to a voice. It is to introduce a paged source contract and a single, mandatory voice-retirement path that releases page ownership on voice steal, natural end, release completion and error retirement. The current contiguous PCM engine has no such source cleanup hook, so direct page-handle integration into its existing voice struct would be unsafe.

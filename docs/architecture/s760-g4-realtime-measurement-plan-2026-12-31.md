# S-760 G4 real-time measurement and verification plan — 31 Dec 2026

Status: preparation only. G3 exact-head host and PI32v2 object workflows pass on
`054fb05a7622ba8f121cf80cafbcf3f5829a6084`. G4 is **not closed**. No target
runtime measurements, physical storage measurements, application link, or FM-1
playback evidence is claimed.

## 1. Scope and evidence classes

G4 must separate four kinds of evidence:

1. **Source-level boundedness** — loops and queue/cache operations have finite,
   reviewable upper bounds.
2. **Target object evidence** — PI32v2 compiler output, ABI sizes, disassembly,
   undefined symbols, and (when enabled) compiler stack-usage reports.
3. **Integrated firmware evidence** — final linker map, static RAM, stack
   reservation/high-water mark, ISR call graph, interrupt configuration, and
   actual audio callback integration.
4. **Physical FM-1 evidence** — measured render/ISR execution time under load,
   interrupt behaviour, storage latency, page service latency, underruns, and
   sustained audio continuity.

Evidence in one class does not substitute for another. In particular, host
sanitizers and isolated object compilation do not establish ISR WCET or total
application RAM fit.

## 2. Source-level render-path bounds

The current implementation is in `firmware/common/s760_paged_pcm.c`.

### Once per render call

- `retry_queue_full_once_per_render()`: scans at most four voice records.
- `consume_page_failure_notifications()`: checks one overflow flag, then
  drains at most 16 reverse failure entries. Each entry is compared against at
  most four voices: no more than 64 voice comparisons, plus fixed loop/control
  overhead.
- The output buffer is zeroed for exactly `2 * frames` 32-bit samples before
  voice mixing.

### Per output frame

- At most four voice records are visited.
- Each active voice resolves the current frame and interpolation neighbour.
- A cache acquisition scans at most eight slots; interpolation can require two
  acquisitions when the two source frames straddle a page boundary.
- A successful page pin/unpin is metadata-only. No storage I/O, CRC, page copy,
  or payload fill occurs in the render function.
- Each active voice performs interpolation, envelope/velocity scaling, pan
  scaling, accumulation, and phase advancement.
- The current `div_i64_u32()` helper contains a fixed 64-iteration restoring
  division loop. It is called by the per-voice, per-output-frame scaling path.
  This is a material WCET review item: do not assume the compiler has removed
  or cheaply strength-reduced it. Inspect the exact target disassembly and
  measure it on the device before approving the render budget.

The render call rejects a frame count above `S760_PCM_MAX_RENDER_FRAMES`
(256 frames). The actual production callback block size is not present in this
branch and must be matched before calculating the full callback budget.

### PI32v2 object disassembly and stack-usage evidence

The pinned PI32v2 workflow now compiles the G3 translation units with
`-fstack-usage`, retains object disassembly, and uploads the evidence. Run
[52995060327](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52995060327)
compiled successfully against exact source SHA
`3c18c23fc9605fb401fce5df126c3edbc74c7f6e`. Its artifact contains the
`.su` reports and PI32v2 disassembly.

Selected compiler-reported static frames:

| Function | Stack frame |
|---|---:|
| `s760_paged_pcm_render` | 160 bytes |
| `get_frame_page` | 52 bytes |
| `read_frame` | 28 bytes |
| `div_u38_u32` | 24 bytes |
| `request_missing_page` | 16 bytes |
| `s760_page_request_queue_push_isr` | 16 bytes |
| `s760_page_cache_pin` / `unpin` | 4 bytes each |
| `s760_page_request_consumer_process` | 272 bytes |
| `process_one_request` | 100 bytes |

These are per-function static frame reports, not a complete interrupt-stack
measurement. A conservative sum for the known render miss/enqueue call path is
160 + 52 + 16 + 16 = 244 bytes, before the FM-1 interrupt entry/saved context
and any external caller frame. The main-loop consumer path must be budgeted
separately, including the storage callback and final firmware integration.

The baseline disassembly on commit
`3c18c23fc9605fb401fce5df126c3edbc74c7f6e` confirmed that the original
`div_u64_u32` helper executed a 64-iteration restoring-division loop once per
active voice per output frame. The target object had no undefined
`__divdi3`, `__moddi3`, `__atomic`, or `__sync` helper symbols; the
software loop itself was the cost.

A bounded replacement is implemented in the source: `div_u38_u32`
executes 38 restoring iterations. The render numerator is bounded by
`32768 * 127 * 65535`, strictly less than (2^{38}), because the interpolated
value is between two signed 16-bit samples, velocity is at most 127, and the
Q16 envelope is at most 65535. A C99 compile-time assertion checks the numeric
bound. Endpoint tests cover -32768 and +32767 at full velocity and envelope.

The pinned PI32v2 object disassembly on exact source SHA
`1bac9e46263b5a88f7c3f3a02d1a796341415b22` confirms the helper initializes
its loop counter to 37 and decrements through -1: exactly 38 iterations. The
render object calls this helper from two mutually exclusive sign branches, so
one 38-iteration divide executes for each active voice per output frame. The
same exact-head run passed PI32v2 compile/ABI/stack-usage checks:
[run 52995575955](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52995575955).
The matching strict C99 + G1/G2 regression + ASan/UBSan run passed:
[run 52995575947](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52995575947).

Four active voices over a 256-frame block therefore require at most 1,024
divides / 38,912 restoring-loop iterations, down from 65,536 iterations in
the baseline object (40.6% fewer loop iterations). At 128 frames the bound is
512 divides / 19,456 iterations. These are operation counts, not cycle
estimates. WCET still requires physical timing.



## 3. Cache pin ownership: bound and missing coverage

The cache has eight resident-page slots, and each slot can carry multiple
pins. Therefore, the total pin count is not capped by the number of slots.
Each active voice owns at most one persistent current-page handle. The render
loop processes voices serially; the two temporary interpolation handles are
local to the currently processed voice and are released or transferred before
the next voice is processed. The source-level maximum is consequently four
persistent handles plus two temporary handles, or **six live handles at once**.
The number of distinct page keys needed at that instant is also at most six.
This is a source-level bound, not a measured runtime trace.

The S7DR parser rejects sample rates above 192,000 Hz, and the pitch-step
routine rejects note/root-key differences outside ±60 semitones (a nominal
multiplier of 32); the allowed +100-cent fine tune raises that to about 34.
At the candidate Dinghy rate of 44,100 Hz, the maximum source-frame step is
about 148 frames per output frame (about 136 at 48,000 Hz). **This does not
exclude the stale-current-page state:** S7DR page entries may contain as few as one frame (the 512-frame
figure is a maximum, not a minimum). A high pitch step can skip several short
pages, leaving a voice's current-page pin older than both pages needed for the
next interpolation pair. The six-handle state is therefore reachable in a
valid directory, including at the candidate 44.1 kHz rate. The new host test constructs this exact
three-page transition from sequential playback and instruments cache pin
events; exact-head CI must confirm the observed peak is six and that all pins
are released on retirement. The actual
FM-1 output rate is not integrated into this G3 branch. The separate candidate
platform branch `work/s760-fm1-platform-p0-p1-patch` at
`1c95df40a05c12b3e900203c462ec139fbb11c80` pins Dinghy 0.6.1 and defines
`S760_AUDIO_OUTPUT_RATE_HZ` as 44,100 Hz with a compile-time check against
`FS`. Its timing plan specifies 256 stereo frames per ALNK0 DMA half-buffer,
a 5.805 ms block period, and a 139,320 TIMER4-tick hard deadline. However,
that branch's `app_audio()` remains silent and uses the existing contiguous
PCM runtime, not this paged PCM engine. These are candidate platform settings,
not integrated G3 runtime evidence.

The existing four-voice boundary test starts with no current-page handles,
then loads page 0 and page 1. It verifies that all four voices migrate to page
1 and that four persistent pins remain there, then are released on retirement.
The new six-handle test seeds four persistent page-0 pins, then makes one voice
obtain two distinct interpolation pages while its old page-0 pin remains live.
It samples the pin count after each acquire/release and checks the peak and
final cleanup.

A relevant edge case is now covered by a host test: the currently processed
voice holds an old current-page pin plus two temporary interpolation-page
pins, while the other three voices each retain one current-page pin. The test
records the six-handle peak and verifies that all pins are released on voice
retirement. Physical target observation remains part of G4.

Host test added:
- `test_stale_current_page_plus_two_interpolation_pages_peaks_at_six_pins()` seeds four voices on page 1 using sequential playback and the maximum
  validated pitch ratio (192 kHz source, 44.1 kHz output, +60 semitones,
  +100 cents) across a directory of one-frame pages;
- it loads the two later pages needed by the next interpolation pair;
- a test-only hook samples aggregate cache pin counts after every render-side
  pin and unpin;
- the observed peak must be six, the old/intermediate pages must be unpinned,
  the new current page must hold four pins, and retirement must return every
  slot's pin count to zero.

This closes the host-side six-handle ownership case once exact-head strict and
ASan/UBSan runs pass. Physical target observation, real callback configuration,
and ISR timing remain open.

## 4. Queue and consumer budget

The forward page-request ring has 16 entries with one reserved slot, hence 15
usable requests. The reverse failure ring has 16 entries with one reserved
slot, hence 15 usable notifications. Both are SPSC channels with the audio ISR
as producer for forward requests and consumer for reverse failures.

The main-loop consumer:
- drains at most eight forward requests per call;
- has a fixed retry table of eight entries;
- services due retries before new requests, within a total budget of eight
  processing attempts per call;
- applies storage retry delays of 1, 2, then 4 consumer calls, with at most
  three retries after the initial failure;
- scans at most eight cache slots for a READY, unpinned eviction candidate,
  then retries reservation once;
- performs storage reads and CRC validation in the main loop, not in the ISR.

G4 must measure the worst-case main-loop service time for a full batch of eight,
including a maximum-length page read, CRC, cache copy, eviction scan, and due
retry work. The eight-attempt bound is a count bound, not a time bound.

## 5. RAM and stack accounting

The isolated PI32v2 ABI probe previously measured:
- `s760_paged_pcm_engine_t`: 448 bytes;
- `s760_paged_pcm_voice_t`: 100 bytes;
- `s760_paged_pcm_sample_t`: 28 bytes;
- `s760_paged_pcm_page_handle_t`: 24 bytes.

These are ABI type-size observations from the G3 object probe, not the total
memory footprint. The eight page-cache payload arrays alone reserve
8 × 1024 = 8192 bytes, before cache metadata. The request queue, consumer
workspace (including its 1024-byte staging payload), directory, output buffers,
existing PCM engine, globals, heap/allocator reservations, and task/ISR stacks
must also be included.

Required target artifacts:
- final application linker map and section totals;
- compiler stack-usage output for render, its callees, and the consumer;
- explicit static allocation inventory for cache, queue, directory, engine,
  workspace, and audio buffers;
- measured or conservatively justified stack high-water margin;
- confirmation that no dynamic allocation occurs in the audio path.

The expanded PI32v2 size probe on exact source SHA
`704eb6f6b5151a55eb4d1c32c1549fc331c1e350` now measures the complete
G3-owned static object types:

| Object type | PI32v2 size |
|---|---:|
| `s760_sample_directory_t` | 16,392 bytes |
| `s760_page_cache_t` | 8,488 bytes |
| `s760_page_request_consumer_workspace_t` | 1,156 bytes |
| `s760_page_request_queue_t` | 396 bytes |
| `s760_paged_pcm_engine_t` | 448 bytes |
| `s760_page_request_consumer_stats_t` | 44 bytes |
| **Subtotal** | **26,924 bytes** |

The 12-byte `s760_paged_pcm_source_t` is embedded in the engine and must not
be added again. The subtotal is approximately 26.3 KiB for one instance of
each listed object. It excludes the platform-owned audio output/DMA buffers,
any second or legacy PCM engine, other firmware globals, heap reservations,
stack, and any duplicate directory or sample metadata. This is a more useful
G3 static allocation baseline, but it is still not an application linker map.

Exact-head PI32v2 size/stack/disassembly workflow:
[run 52995787572](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52995787572)
— success on source SHA `704eb6f6b5151a55eb4d1c32c1549fc331c1e350`.
The artifact SHA-256 is
`038e195c2e7a1eb31a2044c64db6f8d1f0ef8c1ec1bf885d22b6d9f133491e5e`.

Do not add isolated object sizes as though they were a complete RAM total.

## 6. Measurement plan on the FM-1

Instrument a diagnostic build only; keep measurement overhead out of the
production timing result or quantify its cost.

Record at minimum:
- render-call duration and maximum duration;
- per-block duration at the actual configured block size;
- per-voice active count and maximum;
- cache lookup scans, successful pins, failed acquisitions, and peak pin count;
- page misses, queue-full events, reverse failure-ring overflow;
- page request enqueue-to-ready latency;
- storage read latency (min/median/p95/p99/max) and CRC/copy duration;
- audio underrun/dropout counters and any callback deadline misses.

Exercise these scenarios:
1. one voice, resident page;
2. four voices, resident pages;
3. four voices crossing page boundaries together;
4. cache pressure with all eight slots pinned;
5. repeated cache-full notifications and retry cooldown;
6. storage read failure and 1/2/4 consumer-call retry backoff;
7. maximum-length page read plus CRC and cache publication;
8. worst-case main-loop contention while the audio callback continues;
9. repeated sustained playback long enough to expose thermal/load drift.

Use a hardware timer/cycle counter whose read overhead is measured. Capture raw
samples and report the maximum and distribution, not just an average. Verify
the target clock, audio sample rate, callback block size, interrupt priority,
and whether nested interrupts are possible on the tested firmware build.

## 7. Acceptance gates

G4 should remain open until all of the following are satisfied:

- [ ] The actual audio callback and interrupt context are identified in the
      integrated firmware.
- [ ] Target disassembly confirms the render hot path and all runtime helpers.
- [ ] Stack usage is measured or conservatively bounded for the full call path.
- [ ] Final linker map demonstrates RAM fit with an explicit safety margin.
- [x] Host pin-ownership test covers the retained-old-page plus two-temporary-
      page state and records a six-handle peak; target observation remains open.
- [ ] ISR/render maximum duration is below the available callback deadline with
      an owner-approved safety margin.
- [ ] Main-loop page service worst-case time and request latency meet the
      selected prefetch horizon.
- [ ] Storage failures, queue overflow, cache-full pressure, and recovery are
      measured without leaked pins or unbounded retry traffic.
- [ ] Sustained physical playback shows no underruns or audible discontinuity
      across the accepted test matrix.

## 8. Current disposition

G3 host and isolated PI32v2 object CI are green on branch HEAD
`704eb6f6b5151a55eb4d1c32c1549fc331c1e350`. The PI32v2 run produced
per-function stack-usage reports, target disassembly confirming the
38-iteration render divider, and expanded ABI sizes including the directory.
G4 remains open for full application linking, physical WCET, storage latency,
and sustained playback. A follow-up test now
uses the candidate 44.1 kHz rate; exact-head CI for that revision is pending. G4 remains open:
physical WCET, integrated callback configuration, full linker RAM map, stack
high-water margin, storage latency, and sustained playback have not been
measured. No production application integration,
firmware flash, merge, or physical FM-1 measurement has been performed.

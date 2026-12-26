# S-760 audio ISR timing plan (PI32v2 / FM-1)

Status: **measurement design only — not hardware-validated**  
Baseline: pinned Dinghy 0.6.1 source commit `14cda7a85d867d9fce7fdc1359b811866cad360e`  
PR scope: PR #2; no live audio activation, firmware package, flash operation, or merge.

## Findings from the pinned platform

The target has a usable free-running timing source already:

- `firmware/hal/fm1_time.h` defines TIMER4 at `0x10800`.
- TIMER4 is a 32-bit counter clocked from the 24 MHz crystal, with a period of `0xFFFFFFFF`.
- `fm1_ticks()` reads the raw counter. Use unsigned subtraction, `(uint32_t)(end - start)`, across wrap.
- TIMER4 wraps after approximately 178.96 seconds. A single measured interval is only about 5.8 ms, so wrap-safe subtraction is sufficient.
- `fm1_time_init()` starts TIMER4 during C startup. The platform uses it for elapsed-time accounting; do not reconfigure or reset it for audio profiling.
- `fm1_micros()` divides by 24 and loses sub-microsecond precision. Profiling should use raw ticks.

This provides a credible measurement mechanism in source. It does **not** provide a measurement result until code is run on a physical FM-1.

## Deadline calculation

Dinghy configures ALNK0 for 44,100 Hz and 256 stereo frames per DMA half-buffer.

```text
block period = 256 / 44100 = 5.80498866 ms
TIMER4 ticks = 5.80498866 ms × 24,000 ticks/ms
             = 139,319.73 ticks
hard block deadline ≈ 139,320 ticks
```

The measured interval must cover the complete ALNK0 half-buffer path, not only the PCM mixing function. That path includes:

1. ALNK0 ISR entry and pending/auxiliary acknowledgement.
2. Free-half selection and output-buffer zeroing.
3. USB-audio render-start work, when enabled.
4. `app_audio()` and the S-760 runtime/PCM render.
5. Master-gain multiply and clipping for all 512 interleaved samples.
6. USB-audio tap work for eight 32-frame groups, when enabled.
7. Q15-to-24-bit shift and DMA-half acknowledgement.
8. The effect of higher-priority TIMER5 preemption during the interval.

TIMER5 runs at 10 kHz and has higher priority than ALNK0 in this pinned platform. Measuring elapsed TIMER4 ticks around the whole half-buffer path naturally includes time spent preempted by TIMER5. A measurement around `app_audio()` alone would not represent the complete deadline.

## Instrumentation design

For a dedicated profiling build only:

- Read `fm1_ticks()` immediately before the ALNK0 half-buffer work begins and immediately after its final buffer/DMA acknowledgement.
- Calculate elapsed ticks using unsigned 32-bit subtraction.
- Maintain aligned 32-bit counters: block count, maximum elapsed ticks, last elapsed ticks, and over-deadline count.
- Update the maximum only when the new elapsed value is larger. Do not log, draw to the LCD, allocate memory, or call USB from the ISR.
- Keep counters readable from the main loop using aligned 32-bit snapshots. Do not inspect multiword mutable state from the main loop.
- Measure an empty/instrumented baseline to quantify timer-read and bookkeeping overhead; record raw and overhead-adjusted values.
- Keep profiling disabled in ordinary builds unless explicitly enabled by a compile-time flag.

The most representative instrumentation point is in the pinned platform's `fm1_alnk0_irq()`, enclosing the entire half-buffer branch. The current tracked pre-IRQ patch only initializes the runtime; it should not be expanded to change normal platform behavior until a profiling patch is separately reviewed.

## Test matrix required before connecting PCM to app_audio()

Run on the actual FM-1 with a dedicated diagnostic build:

| Case | Workload |
|---|---|
| A | Empty callback / instrumentation baseline |
| B | One active voice, steady sample region |
| C | Four active voices, steady sample region |
| D | Four voices with release tails |
| E | Four voices crossing sample-end boundaries |
| F | Four voices with loop boundaries, once loop semantics are enabled |
| G | Maximum supported command traffic, including 16 commands per block |
| H | USB audio enabled and disabled, if both configurations are supported |

For each case, collect at least 60 seconds of continuous blocks and record sample count, maximum, 99th percentile, and deadline misses. Repeat under simultaneous MIDI/input activity. Do not treat the host benchmark as a substitute.

## Acceptance criteria proposed for hardware profiling

- **Hard fail:** any measured full-path interval at or above 139,320 ticks.
- **Engineering target:** maximum no greater than 80% of the block budget (approximately 111,456 ticks / 4.65 ms), leaving headroom for unmeasured variation and future changes.
- No dropped/late DMA half-buffer, audible glitch, watchdog event, or queue-lifecycle failure.
- Re-run after any change to PCM render, voice management, platform post-processing, USB-audio configuration, compiler, or optimization flags.

The 80% target is a proposed engineering margin, not a result or a vendor-specified guarantee.

## Current evidence boundary

Already available: successful host tests/sanitizers, PI32v2 compilation and object/link audits, bounded command-dispatch logic, and target disassembly. The target PCM renderer supports up to four voices and 256 frames per render call.

Not available: physical PI32v2 cycle measurements, measured full-path worst-case execution time, DMA deadline confirmation, audible playback, and hardware stress results. The app callback remains intentionally silent. Do not connect the PCM renderer to `app_audio()`, enable sample playback, or enable flash staging on the strength of static disassembly or host timings alone.


## Dedicated profiling-build implementation — 26 Dec 2026

The PI32v2 compile-smoke workflow now generates a **CI-only profiling variant** of the exact pinned Dinghy platform source. It does not modify or vendor the upstream source and does not create an installable firmware package.

Instrumentation contract:

- TIMER4 is read at ALNK0 C-handler entry, before pending-state read and auxiliary acknowledgement.
- The end timestamp is read after the complete half-buffer path and after the in-audio flag is cleared; the measured interval therefore includes buffer zeroing, callback, optional USB-audio work, master gain/clipping, Q15-to-24-bit conversion and DMA-half acknowledgement.
- Unsigned 32-bit subtraction handles TIMER4 wrap.
- ISR-only writes update aligned 32-bit counters: block count, last duration, maximum duration, count above 80% (111,456 ticks), and deadline misses (>=139,320 ticks).
- A 32-bit sequence counter provides a retrying coherent snapshot to the main loop. No LCD, logging, allocation, USB call or formatting occurs inside the ISR.
- The diagnostic screen refreshes at 4 Hz from the main loop and labels the build **PCM MUTED**. The app_audio callback remains silent.

Evidence boundary: this profiling variant can validate compilation, linking, counter access and the no-playback diagnostic UI. Since app_audio remains silent and no physical FM-1 execution has occurred, its timing values will be an **empty-callback/full-platform baseline**, not a PCM-render worst-case measurement. The C ISR boundary also excludes the assembly wrapper's entry/exit instructions. The profiling build must not be flashed until separately reviewed and explicitly authorized.


### Raw timing and calibration boundary

The current diagnostic screen displays **raw TIMER4 ticks**. It does not subtract timer-read or instrumentation overhead. The 80% counter and deadline-miss counter are therefore based on raw values. Timer-read overhead calibration and any adjusted timing figure remain a separate measurement task; no adjusted value or hardware result is claimed by this commit.

# PCM P1 — voice ownership, pitch bounds and benchmark contract

Status: ownership API and voice-steal telemetry are implemented on `work/s760-fm1-platform-p0-p1-patch`. Host CI run 50833575103 passed strict C99 and address/undefined-behavior sanitizers on its checked-out commit (91fb249); that run predates the subsequent checkpoint and current unvalidated changes. The legacy note-number API remains available for compatibility.

## 1. Voice ownership API

The current P0 API identifies a voice only by note number. That is insufficient for a multitimbral Performance: a Note Off on one MIDI channel can release voices on another channel.

P1 API contract:

```c
typedef uint32_t s760_voice_handle_t;
#define S760_VOICE_HANDLE_INVALID UINT32_C(0)

s760_voice_handle_t s760_pcm_note_on_owned(
    s760_pcm_engine_t *engine,
    const s760_pcm_sample_t *sample,
    uint8_t channel,
    uint8_t note,
    uint8_t velocity,
    int8_t pan);

int s760_pcm_note_off_channel(
    s760_pcm_engine_t *engine,
    uint8_t channel,
    uint8_t note);

int s760_pcm_note_off_handle(
    s760_pcm_engine_t *engine,
    s760_voice_handle_t handle);

int s760_pcm_all_notes_off_channel(
    s760_pcm_engine_t *engine,
    uint8_t channel);
```

- Channel is the normalized MIDI channel value 0..15.
- One channel/note Note Off releases exactly one unreleased matching voice, oldest Note On first (FIFO).
- A handle releases exactly the voice activation that produced it; invalid, stale, already released, or stolen handles have no effect and return failure.
- Handles encode a two-bit voice slot and a 30-bit nonzero per-slot generation. The public `S760_PCM_MAX_VOICES` configuration is therefore compile-time constrained to 1..4; larger values would not fit the handle slot field. The generation changes on every slot activation. Slot reuse does not make a prior handle valid again until the theoretical 30-bit generation cycle repeats for that same slot; applications must not retain handles indefinitely across billions of activations.
- Generation rollover skips zero. A handle value of zero is always invalid. The finite generation field means absolute stale-handle uniqueness cannot be guaranteed across 2^30 activations of one slot; callers should retire handles when their note lifecycle ends.
- All Notes Off is explicitly channel-scoped in the API above. The legacy all-engine panic operation remains available as `s760_pcm_all_notes_off()`.
- `engine->voice_steals` increments whenever Note On replaces an already-active voice, including a voice already in release. It is reset by `s760_pcm_init()`.
- MIDI Note Off cannot distinguish overlapping activations of the same note on the same channel beyond the chosen FIFO rule. The event router should retain handles when it needs exact ownership (for example, two Parts sharing a MIDI channel).

## 2. Voice age ordering

Voice age comparison must remain correct when the uint32 counter wraps:

```c
static int age_before(uint32_t a, uint32_t b)
{
    return ((a - b) & UINT32_C(0x80000000)) != 0u;
}
```

Precondition: compared live voice ages are never separated by 2^31 or more activations. The unsigned modular comparator avoids implementation-defined conversion of an out-of-range uint32_t to int32_t. The allocator must use this comparator consistently for releasing-voice preference and active-voice stealing. `voice_steals` records every replacement of an occupied slot.

## 3. Pitch correctness

- The advertised transposition range is -60..+60 semitones, inclusive.
- Both endpoints must return valid nonzero phase steps when rates and tuning are valid.
- Values outside the range must reject.
- The implementation accepts both inclusive endpoints (five octaves) and rejects values outside the range before shifting; host tests cover both boundaries.
- Fine tune target: maximum absolute error <= 0.5 cent over integer cents -100..+100, measured against a high-precision reference. The current exhaustive host test reports a worst observed error of 0.152162 cent at -100 cents.
- Rate scaling must not reject a representable final phase step merely because the intermediate `ratio * source_rate` product would overflow uint64_t. Use quotient/remainder decomposition and explicit overflow checks on the final sum.
- Avoid floating-point and transcendental operations in the audio render callback. A fixed-point lookup/interpolation or equivalently bounded integer method is acceptable.
- The test must report the worst cent error and its input cents value, not only pass/fail.

## 4. Required functional test matrix

| Area | Case | Expected result |
|---|---|---|
| Pitch | -60, -48, 0, +48, +60 semitones | Valid nonzero step |
| Pitch | -61, +61 semitones | Rejected |
| Fine tune | Every integer cent from -100 through +100 | Max error <= 0.5 cent |
| Sample | NULL descriptor/data, zero frames/rate | Rejected |
| Loop | start=end; start>end; end>frames | Rejected |
| Loop | start=0; end=frames; one-frame loop | Deterministic valid behavior |
| Ownership | Same note on channels 1 and 2; Note Off channel 1 | Only channel 1 voice releases |
| Ownership | All Notes Off channel 1 | All channel 1 voices release; other channels remain active (positive multi-voice test) |
| Ownership | Different notes on same channel | Only requested note releases |
| Ownership | Duplicate same-channel/same-note Note Ons | FIFO one-at-a-time release |
| Handle | Invalid, stale, released, stolen handle | No unrelated voice changes |
| Handle | Slot reused after release/steal | Old handle remains invalid |
| Age | Counter wraps UINT32_MAX to zero | Oldest selection remains correct |
| Release | Note Off during release | No release restart/extension (handle API rejects repeated release; envelope step remains unchanged) |
| Release | Four-millisecond envelope at 1 kHz | Retires after exactly four release samples; repeated handle Note Off does not alter the step |
| Release | One-shot sample ends during release | Natural sample termination retires the voice without leaving a silent active slot |
| Boundary | NULL engine, channel 16, zero output rate, genuinely unrepresentable pitch step | Rejected without invalid voice mutation |
| Pitch | UINT32_MAX source/output rates with +/-60 semitones | Correct nonzero quotient despite overflowing naive intermediate product |
| Age | UINT32 wrap comparator | Uses unsigned modular comparison; no out-of-range signed conversion |
| Allocator | All slots active | Deterministic steal policy |
| Render | Valid engine, 0, 1, 255, 256 frames | Valid; zero-frame call does not advance voice state |
| Render | NULL engine, any frame count | Error; output buffer untouched |
| Render | 257 frames or NULL output | Error, output untouched |
| Saturation | Multiple full-scale voices | Saturated Q15 output |

## 5. Benchmark contract

Use deterministic resident PCM fixtures and render exactly 256 stereo frames per measured block. Benchmark voice counts 0, 1, 2, 4 and 8. The current handle format intentionally caps the configured engine at four voices, so the 8-voice case must report as skipped under the default build; configuring eight voices is a compile-time rejection test, not a supported runtime mode. Warm up before measurement and report:

- number of measured blocks;
- mean, p99 and maximum block duration;
- mean and maximum CPU time per block;
- active voice count;
- voice steals during the run;
- compiler, optimization flags, host CPU and build SHA.

Host measurements are comparative only. They are not an FM-1 real-time acceptance result. Target acceptance requires the pinned firmware/SDK, target build and linker map, instrumentation in the actual callback, and concurrent UI/MIDI stress. The callback deadline must be taken from the pinned platform implementation, not inferred from host timings.

## 6. Host benchmark implementation

Run `sh tests/run_pcm_benchmark.sh` from the repository root. It builds a strict C99,
optimized host executable and measures 2,000 blocks of 256 stereo frames after
200 warm-up blocks for 0, 1, 2 and 4 voices. The PCM fixture is generated
deterministically in memory and loops for the duration of each case.

The report includes compiler version and strict C99 optimization flags, build SHA,
host OS/architecture, `CLOCKS_PER_SEC` conversion constant (not clock resolution), requested and active voice counts,
mean/p99/maximum CPU-clock ticks, mean/maximum milliseconds, and voice steals. `clock()` reports process CPU time; `CLOCKS_PER_SEC` is the conversion factor, not a guarantee of measurement granularity. Treat short intervals and host-to-host comparisons accordingly. The 8-voice stress case is reported as skipped when the compile-time maximum is four. The host clock is a comparative CPU-time measurement; it is
not a hardware deadline or an FM-1 acceptance result.

## 7. Integration boundary

This P1 work does not connect the engine to `app_audio()`, access flash, change storage formats, flash hardware, alter licenses, or merge to `main`. Those remain separate gated tasks.

# S-760 PCM core — P0 host implementation

Status: portable host-tested core; not yet integrated with the FM-1 platform or audio callback.

## Scope

- Fixed-capacity voice array (`S760_PCM_MAX_VOICES`, default 4); no heap allocation.
- Resident immutable signed 16-bit mono PCM source buffers supplied by the caller.
- Q32.32 phase accumulator and pitch step, calculated at Note On.
- Root-key tracking, semitone transposition and bounded fine-tune correction.
- Linear interpolation, validated forward-loop bounds (loop end is exclusive), mono-to-stereo output.
- Velocity scaling, linear pan, Q16 sustain level and note-off release.
- Oldest releasing voice is stolen first; otherwise oldest active voice.
- Note Off and All Notes Off; active-voice count for later integration.
- 32-bit interleaved output values saturated to signed 16-bit Q15 range.
- Bounded render blocks of at most 256 frames; invalid buffer/block arguments return an error before writing output.

## Important constraints

The PCM pointer must refer to a complete, resident, immutable buffer for the entire lifetime of the voice. The engine does not read files, flash, compressed data, or paged storage. It does not own or free sample memory. The FM-1 storage/prefetch layer is not implemented.

The initial renderer has no attack stage, filters, SMT mixing, stereo sample pairs, sample decoder, cache, or FM-1 callback integration. It is a P0 proof of a bounded PCM playback path, not a complete S-760 engine.

Fine tuning uses a first-order integer cents correction (578 parts per million per cent) to avoid floating-point/transcendental work at Note On. This is intentionally a small bounded approximation; validate tuning accuracy against a reference before treating it as final. Supported note/root separation is +/-60 semitones.

## Build and tests

Run from repository root:

```sh
sh tests/run_s760_pcm_tests.sh
```

The test suite covers descriptor and loop validation, root/octave pitch steps, forward loop wrap, left pan, release completion, All Notes Off, voice stealing, invalid starts, silence, output saturation and render-block bounds.

The portable source was compiled with strict C99 warnings and the deterministic tests passed under both a normal host build and AddressSanitizer + UndefinedBehaviorSanitizer. These host checks are not a target SDK build, linker/RAM measurement, real-time benchmark, or physical FM-1 test. No firmware has been flashed.

## Integration gate

Before connecting this core to `app_audio()`:

1. Pin the exact FM-1 base firmware and SDK revision.
2. Confirm callback buffer format, sample rate, callback deadline and interrupt context from that pinned source.
3. Confirm the PCM source memory is resident and safe for callback reads; do not pass an arbitrary flash/file pointer.
4. Replace `s760_voices_silent()` with engine voice/release accounting and defer settings flash writes until every release tail is silent.
5. Add target build, linker map, block-time instrumentation and worst-case concurrent UI/MIDI tests.
6. Measure voice CPU/RAM cost before enabling four-voice playback on hardware.

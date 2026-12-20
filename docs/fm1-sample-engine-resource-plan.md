# FM-1 sample engine: resource-bounded implementation plan

Status: design gate for the first PCM implementation. No target memory or CPU measurements are claimed here.

## Objective

Implement the S-760 instrument semantics on FM-1 without attempting to load a complete S-760 Volume or all sample payloads into RAM. Preserve the object hierarchy:

`Volume → Performance → Patch → Partial → Sample`

The runtime engine must consume a bounded working set. The library importer and the playback engine are separate subsystems.

## Non-negotiable constraints

- No dynamic allocation in the audio callback.
- No filesystem, flash erase/write, decompression setup, display work, waits, or MIDI queue processing in the audio callback.
- No assumption that the FM-1 flash is memory-mapped or that random flash reads are audio-safe until the selected firmware base proves it.
- No assumption that the community hardware memory figures are available to the application.
- Keep sample payloads out of the instrument object graph; objects store IDs and metadata, not copied PCM arrays.
- Do not publish copyrighted Roland sample payloads without confirmed redistribution rights.
- Keep the 27 FM-1 keys as musical input.

## Proposed runtime split

### 1. Instrument metadata

Store compact records and stable IDs:

- Sample: sample rate, frame count, encoding, root key, fine tune, start/end, loop points, loop mode, channel layout, payload ID.
- Partial: up to four mono sample slots (or two stereo pairs), per-slot level/balance and selection conditions, plus shared TVF/TVA/envelope/LFO parameters.
- Patch: Partial references, key zones, velocity zones and controller response.
- Performance: 32 Part records with MIDI channel, Patch ID, level, pan and output assignment.
- Volume: object directory and references to Performances.

Metadata must be validated when loaded. Invalid references fail closed; they must never silently point to object zero.

### 2. Sample payload store

The engine must use a storage abstraction. The abstraction is responsible for making a bounded PCM window available before the audio callback needs it.

Candidate backends, in order of validation:
1. Small resident PCM test fixtures in RAM (host tests and first target bring-up).
2. A measured, read-only memory-mapped region only if the pinned FM-1 platform explicitly supports safe reads during audio rendering.
3. A bounded prefetch/page cache fed by a non-audio task if the platform exposes a safe storage read API and sufficient RAM.
4. Offline conversion to a compact project format if the original disk format cannot be decoded efficiently at runtime.

Do not choose a backend based on an assumed flash layout. Confirm the selected base firmware's storage APIs, flash mapping, erase geometry, interrupt behavior and available RAM first.

### 3. Audio renderer

The first audible vertical slice should be deliberately narrow:

- 16-bit signed PCM input.
- Mono sample playback to stereo output.
- One active sample stream per voice in the first implementation.
- Fixed-point phase and pitch increment.
- Linear interpolation initially; compare CPU cost and aliasing before adding a higher-order interpolator.
- Root-key and fine-tune playback-rate tracking.
- Forward looping with validated start/end bounds.
- Per-voice gain and pan.
- Simple bounded amplitude envelope and note-off release.
- Explicit voice-steal policy and All Notes Off handling.

This first slice is not yet a full S-760 Partial. It establishes a measured PCM path while preserving the metadata model needed for later SMT mixing.

## Polyphony and SMT staging

Do not start at the S-760 reference maximum of 24 voices. Use staged gates:

| Stage | Runtime limit | Purpose |
|---|---:|---|
| P0 | 1 voice, 1 mono stream | Prove sample read, pitch, loop, envelope and output |
| P1 | 4 voices, 1 stream per voice | Measure voice cost, release tails and stealing |
| P2 | 4 voices, up to 2 streams per Partial | Measure stereo and layered sample costs |
| P3 | Raise voice/stream limits only from target measurements | Expand toward S-760 behavior without starving the UI or MIDI |

The S-760 Sample Mix Table semantics remain four mono slots or two stereo pairs per Partial. The staged limits are FM-1 runtime limits, not changes to the S-760 data model. Later SMT implementation may select among slots by key/velocity rather than always rendering all slots simultaneously.

## DSP cost controls

- Use fixed-point arithmetic in the audio hot path unless target benchmarks prove floating point is cheaper and safe.
- Precompute pitch increments when a voice starts or its pitch changes; do not call transcendental math per sample.
- Use integer envelope accumulators and bounded state machines.
- Keep filter processing disabled in the first PCM proof. Add TVF only after the PCM voice budget is measured.
- Avoid per-sample table searches, allocations, locks and unbounded loops.
- Accumulate voices in a wider integer type, then saturate once at the output boundary.
- Keep sample interpolation and loop-wrap logic branch-bounded.
- Instrument worst-case render time per audio block, not only average CPU usage.

## Memory accounting required before target integration

Measure and record:
- static application RAM;
- audio input/output buffers;
- voice state per voice;
- sample cache/page buffers;
- metadata/object working set;
- stack high-water mark for main and audio contexts;
- remaining headroom under worst-case UI, MIDI and audio load.

No fixed RAM budget is assigned until the exact firmware base, linker map and memory regions are verified. The engine must expose compile-time limits so voice count and cache size can be reduced without changing object semantics.

## Required tests

Host-side deterministic tests:
- invalid sample pointer/zero frames rejected;
- invalid loop bounds rejected or loop disabled safely;
- note pitch at root key equals source playback rate;
- octave-up doubles and octave-down halves the phase increment within fixed-point tolerance;
- loop wraps only inside validated bounds;
- note-off enters release and eventually silences the voice;
- voice stealing releases the selected voice without leaving a stuck note;
- output accumulation saturates instead of wrapping;
- zero active voices produce exact silence;
- maximum configured voices complete a fixed render block without out-of-bounds access.

Target-side gates:
- compile against the pinned SDK with strict warnings;
- measure worst-case audio-block execution time;
- capture linker map and RAM headroom;
- test simultaneous MIDI, display refresh and maximum configured audio load;
- verify storage reads do not block or disable interrupts in the audio callback.

## Current implementation boundary

The current `firmware/fm1/s760_fm1_app.c` remains a silent UI/MIDI bring-up slice. Its `s760_voices_silent()` stub is not valid once audio voices exist and must be replaced with actual active-voice and release-tail accounting before settings flash writes are enabled alongside PCM playback.

No PCM engine, sample decoder, storage backend, target build, linker map or hardware test is claimed by this document. The next code change should add a platform-independent, host-testable PCM core before wiring it into the FM-1 app.

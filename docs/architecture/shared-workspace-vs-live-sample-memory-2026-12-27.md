# Roland S-760 × FM-1 — shared workspace versus live sample memory

Date: 2026-12-27
Status: Documentation/design note only. No product code changed.

## Evidence classification

- **PROVEN — source-inspected (Plaits reference only):** Plaits constructs a 16 KiB BufferAllocator and resets it before each registered engine's Init. Sources: https://github.com/pichenettes/eurorack/blob/f4cfa7697095a28d292bff758beb51deb49b5a86/plaits/plaits.cc and https://github.com/pichenettes/eurorack/blob/f4cfa7697095a28d292bff758beb51deb49b5a86/plaits/dsp/voice.cc.
- **DERIVED:** Plaits reuses allocator address space across successive engine initialization calls. Its active main/aux signal buffers remain separate from this scratch arena.
- **HYPOTHESIS / PROPOSED (Roland):** serial archive/WAV parsing, validation, sample conversion or resampling scratch might share a bounded arena.
- **NOT PROVEN:** that Roland import/decode jobs are serialized, that any current buffer has a non-overlapping lifetime, or that an arena reduces peak memory in the Roland implementation.

## Roland sampler candidates — hypotheses only

Potential candidates to inspect:
- ZIP/archive directory parsing;
- WAV/RIFF header parsing and metadata normalization;
- sample format conversion when one asset is prepared at a time;
- resampling or endian/packing conversion scratch;
- import validation buffers after their last consumer has completed.

These are not confirmed eligible allocations. Each candidate requires exact source-level ownership and lifetime tracing.

## Resources to keep separately budgeted unless proven otherwise

- active sample head/preload data while a note may trigger;
- per-voice streaming rings for simultaneously playing voices;
- stream cursors, loop/interpolation state, envelopes and voice state;
- host transport packet queues and reassembly buffers while transfers are in flight;
- buffers still owned by USB/BLE/DMA or asynchronous producer/consumer callbacks.

This is a conservative budgeting rule, not a claim that the current implementation has already been audited for every item.

## Memory-budget model — proposed

persistent library metadata + active sample heads + (maximum simultaneous streams × per-stream ring/state) + transport queues + stereo/audio I/O + largest scratch phase + stack margin.

The formula is a planning model; actual maximum concurrency, sizes and memory use have not yet been measured.

## Required Roland evidence

1. Inspect exact sampler/import/streaming source revisions.
2. Define maximum concurrent voices and streamed voices independently.
3. Measure sample-head size and per-stream ring size; calculate worst-case RAM.
4. Record archive/decode scratch high-water and reject imports that exceed capacity.
5. Test fragmented files, malformed RIFF/ZIP input, cancellation, disconnect, voice reuse and simultaneous streams.
6. Prove no arena reset can invalidate memory still referenced by an active voice or transport callback.

Do not copy Plaits' 16 KiB size. No Roland arena size or RAM saving is currently established. This note does not authorize implementation, merge, firmware flash or licence changes.
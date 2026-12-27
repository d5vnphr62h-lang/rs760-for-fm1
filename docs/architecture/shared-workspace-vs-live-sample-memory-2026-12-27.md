# Roland S-760 × FM-1 — shared workspace versus live sample memory

Date: 2026-12-27
Status: Documentation/design note only. No product code changed.

## Plaits reference pattern

Plaits shares one fixed arena across mutually exclusive synthesis engines by resetting a bounded allocator before each engine's initialization. The principle is lifetime-based reuse of scratch, not blanket sharing of all DSP memory.

## Roland sampler applicability

The sampler's dominant memory lifetimes differ from a single-engine synthesizer. Several sample voices may play simultaneously, each requiring independent playback position, interpolation state, stream cursor, and (for streamed samples) a bounded ring buffer. Those live per-voice resources cannot be overlaid merely because the same sample engine implementation is used.

**Good candidates for a shared scratch arena:**
- ZIP/archive directory parsing performed serially;
- WAV/RIFF header parsing and metadata normalization;
- sample format conversion when one asset is prepared at a time;
- resampling or endian/packing conversion scratch, if the conversion is synchronous and the output is committed before the next job;
- import validation buffers that are no longer referenced after the validation phase.

**Must remain separately owned:**
- active sample head/preload data while a note may trigger;
- per-voice streaming rings for simultaneously playing voices;
- stream cursors, loop/interpolation state, envelopes and voice state;
- host transport packet queues and reassembly buffers while transfers are in flight;
- any buffer still owned by USB/BLE/DMA or an asynchronous producer/consumer.

## Memory-budget rule

Budget the worst case as:
persistent library metadata + active sample heads + (maximum simultaneous streams × per-stream ring/state) + transport queues + stereo/audio I/O + largest scratch phase + stack margin.

A shared scratch arena can reduce the final term only if import/decode phases are serialized and their lifetimes are proven non-overlapping. It does not reduce the per-stream term. Do not trade away ring depth or active sample heads to make a nominal arena fit.

## Required evidence

- Define maximum concurrent voices and streamed voices independently.
- Measure sample-head size and per-stream ring size, then compute exact worst-case RAM.
- Record archive/decode scratch high-water and reject imports that exceed capacity.
- Test fragmented files, malformed RIFF/ZIP input, cancellation, disconnect, voice reuse, and simultaneous streams.
- Confirm that no arena reset can invalidate a buffer still referenced by an active voice or transport callback.

Do not copy Plaits' 16 KiB size. The Roland sampler needs its own measured budget. This note does not authorize implementation, merge, firmware flash, or licence changes.
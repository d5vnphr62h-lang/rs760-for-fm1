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
## Source-level inventory — current browser sampler candidate

Inspection baseline: `rs760-for-fm1` PR #20, branch `integration/s760-followups-2026-12-25`, HEAD `888fcec53568ab2e94120504d6da7ad2a83a93ad`. This is the browser/WebPlayer implementation, not FM-1 firmware or hardware evidence.

### Proven from source

- `web/s760-decoded-cache.js`: decoded sample cache is an LRU capped at **8 entries**, but the cap is by entry count, not decoded bytes.
- `web/s760-web-engine.js`: browser engine defaults to **4 voices**. Each voice stores its own `source`; `source.buffer` references the decoded AudioBuffer until the source ends and disconnects.
- `web/s760-playback.js`: `replaceSource()` deletes the cache reference only; its own comment explicitly says playing voices retain their buffer. `beginBank()` clears source/cache/pending maps and increments a bank epoch, while already-started engine voices are not stopped by that method.
- `web/s760-zip-bank.js`: each ZIP sample is inflated on demand. A decompressed entry is capped at **16 MiB**. The central directory is copied into an ArrayBuffer with no explicit size cap in this implementation.
- `web/s760-web-engine.js`: `decodeSample()` makes an additional `arrayBuffer.slice(0)` before calling `decodeAudioData()`. The decoded PCM is browser-managed AudioBuffer storage; its exact physical allocation and temporary decoder copies are not exposed by this source.
- `web/app.js`: the archive Blob remains captured by per-entry source closures returned from `openS760SampleZip()`; selected source entries therefore keep their backing archive object reachable while those entries remain in the loader source map.

### Derived memory consequences

- The eight-entry LRU is **not a hard upper bound** on all live decoded audio. A voice can retain an AudioBuffer after its cache entry is evicted. With four voices, the source permits up to four additional voice-held buffers beyond the eight cache entries, depending on access/eviction order. This is a structural upper-bound scenario, not a measured runtime peak.
- Concurrent note requests for different sample slots can initiate distinct asynchronous loads/decodes. The pending map deduplicates requests per slot but has no global in-flight count or byte budget. Maximum simultaneous decode work is therefore not bounded by the eight-entry cache limit in the inspected code.
- During ZIP decode, compressed bytes, inflated payload, the copied ArrayBuffer passed to Web Audio, decoder-internal temporaries and the final AudioBuffer may overlap in lifetime. Exact overlap and peak bytes are browser/runtime-dependent and not measured.
- The 16 MiB ZIP entry limit bounds one declared uncompressed entry, not aggregate import/decode memory.
- A shared scratch arena cannot replace the cache, voice-held AudioBuffers, or archive backing data. It could only be considered for a demonstrably serial parse/convert phase after its consumers finish.

### Not proven / outstanding

- No actual decoded sample sizes or duration/channel distribution have been measured from the real S-760 library.
- No heap/RSS/AudioBuffer peak has been measured on iOS Safari, Android Chrome or FM-1 firmware.
- No proof exists that asynchronous decode concurrency is safe under a bounded RAM budget.
- No real-time FM-1 stream ring or transport buffer exists in this browser source baseline; those remain firmware architecture requirements, not measured allocations here.
- The source does not establish a safe fixed arena size or any RAM saving from arena reuse.

### Required next measurements

1. Inventory actual sample frame counts, channel counts, rates and decoded byte sizes from the real sample library.
2. Measure worst-case simultaneous decode requests and peak transient allocation under rapid multi-key input and bank replacement.
3. Measure live AudioBuffer retention across cache eviction and active voice completion.
4. Add a byte-based cache budget and a global decode admission limit only as a separately approved implementation proposal; do not infer those changes from this audit.
5. Keep firmware stream rings, sample heads, transport buffers and audio I/O in a separate hardware RAM budget.
## Cross-project audit applicability boundary

Cross-project audit governance (2026-12-27):
- Transferable principles to inspect: bounded host/receive/reassembly buffers, explicit memory and concurrency ownership, validation before processing/commit, ACK only after successful application commit, clear error classification/counters, and deterministic transport tests.
- These remain review prompts until checked against Roland's own host, sample/preset-transfer and future firmware-port source. They are not confirmed Roland defects.
- Interspecs v0.3 manufacturer ID, frame format, message codes, cache/rejected-slot rules, payload limit and stop-and-wait rules do not apply unless Roland explicitly adopts that protocol. Preserve the Roland S-760 object hierarchy and project-specific transport contract.
- A finding in Interspecs or another project must not be copied as a Roland implementation finding without exact source-level evidence.
- No product implementation, merge, flash or licence change is authorized by this audit note.

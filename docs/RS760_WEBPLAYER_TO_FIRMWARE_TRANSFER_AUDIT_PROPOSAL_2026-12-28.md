# Roland S-760 × FM-1 — WebPlayer-to-firmware transfer audit proposal

**Date:** 2026-12-28  
**Status:** DESIGN PROPOSAL / project audit plan only. No implementation, target certification or hardware validation.  
**Scope:** Roland S-760 × FM-1 only.

## 1. Finding

The S-760 WebPlayer must not be converted to native FM-1 firmware by copying its implementation one-to-one.

The WebPlayer has a distinct and valuable role as the external sample-library manager, editor, import/validation/packaging environment, audition tool and test harness. The physical FM-1 firmware is the primary real-time sampler and compact instrument interface. These components must preserve the same validated S-760 object semantics and state contracts, but they do not need the same code, storage model, UI or execution architecture.

This distinction is important because the FM-1 has no standard SD-card slot and limited internal storage. Browser/host library access and firmware sample residency are different product responsibilities.

## 2. Preserve the S-760 model, not the browser implementation

The semantic hierarchy remains:

Volume → Performance → Patch → Partial → Sample

A Partial retains the SMT model of up to four mono samples or two stereo sample pairs. The firmware and WebPlayer must agree on object identity, relationships, key/velocity zones, sample parameters, routing and note lifecycle.

The shared contract is the object/state behavior and validated data format. It is not a requirement to duplicate the WebPlayer's DOM, browser file APIs, WebAudio audition path, ZIP handling UI, library database or host-side storage in firmware.

## 3. Transfer categories

Classify every feature and module as one of:

1. **Shared semantic contract:** object model, parameter meaning, zone rules, validation outcomes and lifecycle behavior.
2. **Portable algorithm/data parser:** PCM math, format parsing or deterministic logic reviewed for target integer widths, memory, alignment and execution time.
3. **Firmware-native implementation:** audio-ISR-owned playback, bounded command handling, sample cache residency, physical controls and display.
4. **Host/WebPlayer responsibility:** large sample-library indexing, ZIP import/export, file selection, metadata editing, sample conversion/packaging and host-side storage.
5. **Unresolved/hardware-dependent:** streaming transport, physical storage capacity, target sample bandwidth, real-time cache misses, display/API details and any feature without target evidence.

A parser that passes host fixtures is not automatically safe in firmware. A sample pack that fits the WebPlayer is not proof that its payload fits internal FM-1 storage or the runtime sample cache.

## 4. S-760-specific firmware transfer checks

### Sample data and storage
- Keep the complete sample library externally managed unless a separately approved and measured on-device storage design proves otherwise.
- Define a versioned manifest for sample identity, content hash, format, channels, sample rate, frame count, root key, loop points, stereo pairing and provenance.
- Verify every internal slot/page size, metadata overhead, alignment, CRC and maximum payload against the exact target storage contract.
- Define sample residency, cache pinning, eviction, stale references and storage-full behavior. A buffer cannot be evicted while a voice or queued command can still reference it.
- Do not assume browser filesystem, ZIP access, IndexedDB or arbitrary host streaming has a direct firmware equivalent.

### PCM engine and real-time playback
- Keep the portable PCM engine separate from FM-1 registers, display and filesystem APIs.
- Assign mutable voice/PCM state to one explicit audio-context owner.
- Send bounded commands from main-loop/input/MIDI contexts; preserve Note On/Off, panic and command order.
- Measure worst-case interpolation, loop, release, voice-steal and natural-end paths against the actual DMA deadline.
- Prove behavior under queue saturation, missing sample pages, cache miss, stale descriptor, malformed sample and interrupted transfer.
- Verify stack, payload buffers, DMA spans and full live-app memory map. A separate link probe is not proof that all buffers fit in the integrated app.

### Physical interface
- Map every physical function key, encoder and all 27 musical keys to a meaningful, tested action.
- Keep the 27 keys as musical input, not menu shortcuts.
- Make the compact 240×240 landscape interface expose the complete supported sampler workflow through pages/focus/context actions.
- Test physical key/encoder behavior on hardware; WebPlayer pointer, touch or desktop-keyboard behavior is not equivalent evidence.

## 5. Required WebPlayer-to-firmware matrix

For each feature, document: WebPlayer behavior and error state; S-760 semantic object; browser dependencies (DOM, WebAudio, file/ZIP APIs, IndexedDB, workers); firmware disposition; native module; flash/RAM/pool/stack/DMA/cache/CPU budget; physical display/key/button/encoder access; host/C/target/hardware tests; exact commit SHA/evidence class; open risks and recovery.

## 6. Existing evidence must be interpreted narrowly

The repository has portable C PCM and command-queue building blocks, S7PG parsing and separate target link probes. These are useful foundations, but a separate compile/link probe does not establish that the complete live firmware app has active sample playback, adequate memory headroom or real-time correctness.

The earlier PI32v2 object audit also identified a compiler-helper concern involving __divdi3 in s760_pcm.c; re-check the exact current candidate and generated object before treating that source as target-ready. Do not transfer a stale pass/fail result to a different commit.

## 7. Acceptance sequence proposal

1. Freeze WebPlayer feature inventory and exact source SHA.
2. Extract S-760 object/data/lifecycle contracts independently of browser APIs.
3. Classify each feature into shared contract, native firmware, host-only, deferred or unresolved.
4. Verify host packer/parser parity and malformed-input behavior.
5. Build/link the complete native app candidate; inspect compiler helpers, linker map, buffer placement and stack.
6. Measure actual target PCM playback, cache behavior, command latency and worst-case audio deadline.
7. Verify every physical control and 27-key musical input on hardware.
8. Keep the WebPlayer as companion library/editor and update its shared behavior to match accepted firmware semantics.

## 8. Governance

This proposal does not authorize implementation changes, PR updates, merges, deployment, firmware flashing, stock firmware changes, bootloader changes or license changes. The S-760 project remains separate from FM1UNE and Moog Modeler 55.

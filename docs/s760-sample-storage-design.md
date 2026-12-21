# S-760 × FM-1 sample storage and streaming — ADR 001

Date: 2026-12-21  
Status: architecture constraint / design investigation only  
Scope: Roland S-760 sample payloads on M-VAVE FM-1  
No firmware flash, no merge, no new flash allocation, no sample redistribution.

## 1. Source archive facts

The current extracted S-760 manifest is S760_L-Series_Manifest.json (SHA-256:
636aedebddde8e8dcd6f4e0cd29aa482af3e5abcfd2b2a6dbce0b3d046db7d75).

It records:
- 647 extracted mono samples; 0 skipped;
- 55,857,472 bytes of signed 16-bit little-endian PCM;
- 633.3 seconds of aggregate audio if the provisional 44.1 kHz assumption is correct;
- sample-rate 44.1 kHz is an inference from public format research, not a decoded per-sample rate field;
- two samples (indices 73 and 170) were clamped to their allocated FAT chains because their declared sample lengths exceeded allocation. This remains an extraction caveat.

The manifest decodes 859 Partial→Sample references, 647 unique samples and no invalid sample references. It does not yet decode the complete Performance→Patch graph. Do not treat this as a complete, validated S-760 Volume reconstruction.

## 2. Capacity arithmetic

At the provisional 44.1 kHz mono rate:

| Representation | Whole archive | Approx. duration |
|---|---:|---:|
| 16-bit PCM | 55,857,472 B (53.27 MiB) | 633.3 s |
| 8-bit PCM | 27,928,736 B (26.63 MiB) | 633.3 s |
| 4-bit ADPCM theoretical payload | 13,964,368 B (13.32 MiB) | 633.3 s |

The FM-1 has 1 MiB SPI NOR. Dinghy 0.6.1 exposes eight persistent slots, each four 4 KiB sectors:
- per slot payload maximum: 16,372 B;
- all eight slots: 130,976 B total;
- raw 16-bit PCM capacity: about 1.49 seconds;
- theoretical 4-bit ADPCM capacity: about 5.94 seconds.

The platform's general RAM pool is 336 KiB (344,064 B). It is useful for page buffers, but it is not large enough to hold the full archive in either representation. These numbers rule out storing all 647 samples in internal flash or RAM. Compression does not close the gap.

## 3. Verified platform storage constraints

Pinned Dinghy 0.6.1 source (zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e):
- FM-1 slots: 0x97000..0xB6FFF, eight slots × four sectors;
- blobs: 0xF4000..0xFBFFF, eight sectors;
- settings: 0xFC000..0xFCFFF;
- update staging: 0xE0000..0xE4FFF;
- the flash-map's broad data window is 0x97000..0xDFFFF, but store.h's application allow-list currently permits only the existing slots, blobs and settings;
- the unassigned gap between the slots and OTA staging is not permission to erase or program it. Other firmware-family ports also use the wider 0x97000..0xFBFFF data area. No new sample region may be assumed free.

slot_load() reads a slot into caller RAM and verifies its CRC. On failure, the destination may contain invalid bytes; the loader must use an inactive staging buffer and publish it only after successful validation. slot_save() erases four sectors before writing. The platform documentation reports roughly 50 ms with interrupts disabled per 4 KiB erase; a four-sector save can therefore cause a severe audio interruption. Never save while any voice or release tail is active.

The low-level read path transfers in 256-byte chunks with interrupts masked around each SPI transaction. Its worst-case read latency and audio jitter have not been measured on the physical FM-1. Reads are not permitted from the audio ISR; page prefetch must run in the main loop and be measured under audio load.

## 4. Architecture decision

**Decision: the complete archive is host-resident; the FM-1 receives only the currently required sample pages.** Internal flash is a small persistent working set, not the master sample library.

Proposed data path:
1. Keep the 647-sample archive and decoded object manifest on the iPhone/host.
2. Resolve a Performance→Patch→Partial→SMT selection on the host once that graph is decoded and validated.
3. Convert the selected samples to a target-friendly page representation (candidate: 4-bit ADPCM, subject to quality and CPU benchmarks).
4. Transfer bounded, indexed pages to the FM-1 using a versioned chunk protocol with sample ID, page index, frame count, encoding, loop metadata, per-chunk sequence, and CRC.
5. Keep a small page cache in RAM. The audio ISR reads only from immutable, already-published RAM pages; it never reads flash, waits for USB, or decodes an unbounded stream.
6. Use the existing eight flash slots only as a user-selected persistent working set or recovery cache, and write them only after all voices and release tails are silent.
7. Use double-buffered page transitions per active voice where required. A page is published atomically only after all bytes and CRC checks succeed; underrun behavior must be deterministic silence/hold, never an out-of-bounds read.

## 5. Transport gate — unresolved

Dinghy's USB-MIDI receive queue exposes channel messages to the app, while SysEx is used by the platform update path and does not reach midi_get(). Therefore the current application API cannot implement sample-page transfer by simply calling midi_get().

Before writing a sample transport, inspect and modify the platform's USB-MIDI SysEx demultiplexer in a separate reviewed change. The new protocol must not consume, corrupt, or delay M-UPGRADE/update messages. USB Audio in the inspected Dinghy API is an FM-1-to-host recording stream, not a host-to-FM-1 sample-input transport. BLE-MIDI is not a verified data-transfer path for this platform.

No sample-transfer protocol is implemented in this ADR. USB throughput, iOS WebMIDI availability, SysEx payload limits, queue pressure, retry behavior, flash-write timing and audio underrun handling all require explicit tests.

## 6. Required measurements and tests

- Measure slot_load() duration and interrupt-off time for 256-byte chunks, with 1–4 voices rendering.
- Verify that flash reads do not stall XIP code/data fetch or audio DMA beyond the callback budget.
- Benchmark 4-bit ADPCM decode for 1, 2 and 4 voices at pitch extremes.
- Validate page-boundary interpolation, loop wrap, release-loop behavior and cross-page SMT mixing.
- Test lost, duplicated, reordered and CRC-invalid transport chunks.
- Test sample-page cache eviction while all voices are active.
- Prove no page pointer is published before CRC success and no active buffer is overwritten.
- Test the full transfer path on the intended iPhone/browser/USB connection before claiming host streaming support.

## 7. Explicit non-goals

- No claim that all 647 samples can reside on the FM-1.
- No new flash range, partition, or storage owner is authorized here.
- No modification to the platform SysEx/update path is included.
- No sample data is copied into this repository.
- No firmware flashing or hardware storage write is authorized by this design note.

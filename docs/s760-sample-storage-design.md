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

## 5. Transport gate — offline transfer path exists; live streaming remains open

The pinned Dinghy 0.6.1 source already has a separate USB-MIDI SysEx backup protocol in firmware/src/kit_backup.h. The USB parser assembles SysEx into the OTA frame queue; backup_poll() consumes matching backup frames through ota_frame_get(). The app-facing midi_get() still exposes only channel/system-realtime messages, not SysEx.

The backup protocol is:
- frame: F0 7D tag0 tag1 command ... F7;
- command 0: HELLO and allowed storage regions;
- command 1: READ, 1–256 raw bytes;
- command 2: ERASE one 4 KiB sector;
- command 3: WRITE up to 256 raw bytes into an erased sector;
- command 4: DONE, send reply and reboot;
- payload bytes are 7-bit packed.

This gives a plausible **offline sample-bank installation** path without changing the low-level USB SysEx parser, provided the selected Dinghy base is approved:
1. Set a project-unique outer STORE_MAGIC (candidate 0x30363753, ASCII "S760" in little-endian) before the platform store is included.
2. Set unique BACKUP_TAG0/BACKUP_TAG1 values (candidate "S7"), not Dinghy's default "DY".
3. Have the host prepare complete sample-slot images with the platform's 12-byte magic/length/CRC32 header and a bounded S-760 page record in the payload.
4. Restrict the host tool to the eight sample-slot addresses only. The generic backup helper can also reach settings and blobs, so host-side address allow-listing is mandatory.
5. Define BACKUP_STOP() to call the app's s760_backup_stop() hook. The app hook releases all active MIDI notes; the real voice-engine mute/stop must be added before PCM playback is enabled. Define S760_BACKUP_POLL() as backup_poll() in the wrapper. The first erase sets the backup lock; the app main loop services only S760_BACKUP_POLL() until command 4, after which the device replies and reboots.

The backup helper's code is GPL-3.0-only and has not been copied or integrated into this repository. Using it requires the platform-base and licence review already identified elsewhere in this audit. Its use for offline bank installation is a documented option, not an approved licence or code-import decision.

This protocol is not a live streaming solution: an erase/restore cycle stops the instrument and reboots after DONE. Live host-to-RAM page streaming during performance still requires a separate bounded transport path, an audio-safe page queue and measurements. USB Audio in the inspected Dinghy API is FM-1-to-host recording, not host-to-FM-1 sample input. BLE-MIDI is not a verified sample-data path.

No live sample-transfer protocol is implemented in this ADR. USB throughput, iOS WebMIDI availability, SysEx frame limits, queue pressure, retry behavior, flash-write timing and page-cache underrun handling all require explicit tests.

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


## 8. First bounded sample-bank fixture

Added `tools/s760_sample_pack.py`, a standard-library-only host packer. It accepts a manifest and the extracted WAV ZIP, selects one to eight sample indices, and emits one complete 16 KiB slot image per selected sample. It validates mono PCM16 WAV headers and lengths, writes the 12-byte platform slot record header (magic, length, CRC32), and places a versioned S7PG metadata header plus raw PCM in the payload. The inner S7PG v1 format is a draft and still needs a matching firmware parser.

The first fixture uses the eight shortest mono samples in the archive:

| Sample index | Name | PCM bytes |
|---:|---|---:|
| 537 | FX :ElectricBart | 3,928 |
| 530 | FX :Bottle | 5,878 |
| 153 | MLT:Rp Scratch 1 | 6,672 |
| 560 | FX :Pop | 7,032 |
| 157 | MLT:Rp Silverwar | 7,348 |
| 566 | FX :Silverware | 7,348 |
| 556 | FX :Metal Stick | 7,496 |
| 103 | MLT:Jz Atak K1 R | 8,998 |

These eight samples total 54,700 PCM bytes and 55,052 bytes including their S7PG page headers. They fit in eight slots without compression and leave most of the slot capacity unused. They are a small one-shot/FX-oriented bring-up fixture, not a decoded Performance or a representative full S-760 bank. Loop fields are preserved raw and must not be interpreted until their semantics are validated.

The generated local fixture is `s760_demo_8_short_samples.s7bank`; it is intentionally not committed to GitHub. No sample audio is included in the repository. The fixture is **not playback-ready** until the firmware parser, unique store magic, backup tag, backup/restore integration and audio voice path are implemented and tested.


## 9. App integration hooks prepared

The S-760 app now has an optional `S760_BACKUP_POLL()` main-loop hook, defaulting to a no-op. A Dinghy wrapper can define it as `backup_poll()` after including the approved backup helper. The app also exposes `s760_backup_stop()` for the helper's `BACKUP_STOP()` hook; it releases active MIDI notes and suppresses still-held physical keys. The current audio callback is deliberately silent, so the wrapper must add a real voice-engine stop/mute operation before enabling sample playback or backup restore while PCM is active.

The wrapper must call `backup_poll()` before `platform_poll()`, as specified by Dinghy, and must define a unique store magic and backup tag before including the relevant platform headers. These hooks are prepared but are not connected to Dinghy source in this repository.


## 10. Existing iPhone companion-player limitation

The existing Library artifact Roland_S760_FM1_Companion_Player_v1.html is a standalone Web Audio sample player and 647-record library inspector. It embeds 16 audition samples and allows additional WAV imports, but its own connection panel states that it does not receive real FM-1 MIDI controls and does not write samples to the controller. Its MIDI connection requests `navigator.requestMIDIAccess({sysex:false})`, so it cannot send the tagged SysEx backup protocol even on a browser with WebMIDI support. The page also warns that WebMIDI is generally unavailable in iOS Chrome.

Therefore this existing HTML is useful for host-side sample audition and library inspection, not for sample-bank upload. A future uploader must request SysEx permission (`sysex:true`) and must be tested on the exact iPhone/iOS/browser path. If iOS WebMIDI remains unavailable or permission is blocked, the host transfer requires a native CoreMIDI companion app or a different tested host (Android/desktop). Do not advertise the existing player as a controller or sample uploader.

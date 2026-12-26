# S-760 × FM-1 — host library, standalone sampler and expandable storage

Date: 2026-12-23
Status: owner-directed architecture decision; implementation plan, not hardware authorization
Scope: Roland S-760 × M-VAVE FM-1 only

## 1. Decision

The webplayer and the FM-1 firmware have different responsibilities and must not be constrained to the same storage capacity.

- **Webplayer:** retain and expose the complete legally available S-760 sample library, object metadata and sample-management workflow. It is the large-library browser/editor and transfer-preparation environment.
- **FM-1 firmware:** remain a real, standalone sampler. It must boot and make sound without a phone, browser, USB host or memory card, using a small resident/fallback sample set.
- **External sample sources:** allow users to import samples from a connected phone/host and, if the hardware expansion is validated and installed, from an M-Card/microSD store. Imported samples become editable sampler assets, not merely files played by the phone.
- **Optional M-Card:** treat it as an expansion backend, not a prerequisite for the base firmware and not an assumed feature of stock FM-1 hardware.

The phone is a library manager, editor and transfer endpoint. It is not the required audio renderer in the final standalone configuration.

## 2. Keep the sample collections distinct

Two different inventories exist in the research history and must not be silently conflated:

1. **Original S-760 CD-ROM inventory:** 562 extracted WAV samples; 55,553,192 bytes of PCM payload. The associated source image and extraction validation are documented in the CD-ROM research notes. Per-sample rate-code mapping and some stereo/loop semantics remain provisional.
2. **L-Series manifest inventory:** 647 extracted mono samples; 55,857,472 bytes of PCM according to ADR 001. This is a separate archive/manifest and has extraction caveats, including two samples clamped to allocated FAT chains.

The webplayer must represent each collection as a separately identified source/library until provenance and object relationships prove otherwise. Do not combine counts, metadata, sample IDs or claims of complete Volume reconstruction.

The 562-sample CD-ROM payload is about 52.98 MiB in decimal/binary conversion terms (55,553,192 bytes). A fully decoded Float32 representation is roughly 111 MB before browser overhead. The browser must not decode and retain the whole library at once.

## 3. Webplayer library architecture

The webplayer keeps the complete library available without requiring all PCM to be resident:

1. **Source catalog:** immutable source identity, provenance, source-image hash, extraction version and rights status.
2. **S-760 object graph:** Volume → Performance → Patch → Partial → Sample, with stable IDs and validation status.
3. **Sample index:** file/payload ID, encoding, channel count, frame count, rate-code/rate confidence, root key, tuning, loop metadata and source provenance.
4. **Payload store:** original WAV/PCM files kept separately from object metadata.
5. **Lazy decoder:** decode only the samples needed for the current Performance/Patch/Partial or audition.
6. **Bounded cache:** cap decoded AudioBuffers and evict least-recently-used inactive samples; never evict a sample currently referenced by an active voice.
7. **Phone import:** accept user-selected WAV files through the browser file picker; inspect and validate format, preserve the original file, and create a separate user-library namespace.
8. **Transfer preparation:** package selected samples plus metadata into a versioned, checksummed transfer bundle. The bundle format must not assume that Web MIDI/SysEx is available on iOS.

Do not store the full extracted copyrighted sample payload in this repository or redistribute it until rights are cleared. Repository fixtures should use synthetic/public-domain test audio or metadata-only fixtures.

## 4. Firmware sampler and storage abstraction

The firmware consumes sample assets through a source-independent interface. The sampler must not know whether a page came from internal flash, a phone transfer session or a card.

Conceptual flow:

```text
Internal fallback samples ─┐
Phone/host transfer ───────┼──> Sample Store API
M-Card / microSD ──────────┘          |
                                validated metadata
                                      |
                                page prefetch worker
                                      |
                              fixed RAM page buffers
                                      |
                               PCM voice renderer
                                      |
                         SMT / TVF / TVA / LFO stages
                                      |
                                  audio output
```

Required backend contracts:

- `open_sample(sample_id)`: resolve immutable metadata and source.
- `request_page(sample_id, page_index, destination)`: request a bounded page outside the audio callback.
- `page_ready(token)`: report validated completion; a page is published only after length and checksum validation.
- `release_sample(handle)`: release references without invalidating pages still used by voices.
- `import_begin / import_chunk / import_commit`: receive a new asset into staging, validate it, then atomically publish it.
- `get_capacity / get_status`: report backend availability, free space and errors.

The API must use fixed-capacity queues and caller-owned buffers on the real-time side. No heap allocation, filesystem access, card I/O, USB waits, decompression setup, display work or blocking locks are allowed in the audio callback.

### Internal flash

- Store firmware, configuration, compact metadata and a small set of fallback/bring-up samples only.
- Do not allocate new flash ranges until the exact firmware base, JEDEC ID, linker map and partition map for the target unit are pinned and reviewed.
- Existing flash slots are not a general-purpose 55 MB library. Any writes must use a validated staging/commit path and occur only when audio is safely stopped.
- Never overwrite stock firmware, update staging, settings or unknown sectors.

### SRAM

- Hold voice state, audio buffers, a small number of immutable sample pages, decoder state and bounded queues.
- Use double-buffered or multi-page windows where loop boundaries and playback direction require them.
- Cache sizing must be derived from measured available RAM and worst-case concurrent voices, not nominal SoC SRAM figures.
- A page underrun must have deterministic, bounded behavior (for example, controlled silence/hold and a diagnostic counter), never an invalid read or unbounded wait.

### M-Card / microSD

- The M-Card is an optional physical expansion requiring board-level modification and shared display-SPI1 bus use. It is not a standard user SD slot.
- The storage driver must arbitrate SPI1 with the display driver; neither side may monopolize the bus or violate display/audio deadlines.
- No card-detect pin is assumed. Card presence and filesystem health must be probed safely.
- Card removal, corrupt filesystem, missing sample and read timeout must not crash the sampler. Firmware must fall back to resident samples and expose a clear status.
- Do not design around an assumed sustained SPI throughput. Measure throughput distribution, worst-case read latency and jitter on the actual modified board under simultaneous display and audio load.

## 5. Phone/host transfer

Treat transfer and live streaming as separate capabilities:

- **Import/installation:** transfer selected sample files and metadata into a persistent card or approved internal working store. This can be slower and may require an explicit stop/silent state.
- **Live host-backed playback:** the phone supplies pages while the FM-1 plays. This is a later, separately gated feature and must not be required for standalone operation.

A browser file picker can import files into the webplayer, but that does not prove a browser can write to the FM-1. Existing MIDI/SysEx backup paths are firmware-base-specific and may stop/reboot the instrument; they are not automatically suitable for live audio streaming. iOS Chrome/Safari Web MIDI and SysEx support must be verified on the exact browser/OS path. If browser transport is unavailable, use a separately validated native companion or Android/desktop host rather than claiming unsupported iPhone transfer.

Every transfer needs:
- protocol and bundle version;
- sample ID and metadata;
- chunk sequence and total length;
- per-chunk and whole-sample CRC/checksum;
- bounded retries and timeout;
- explicit staging area and atomic commit;
- duplicate/reordered/missing-chunk handling;
- cancellation and recovery after disconnect;
- capacity checks before starting;
- user-visible progress and failure reason.

## 6. Playback and S-760 semantics

The storage redesign must preserve the S-760 hierarchy and not reduce the instrument to a generic file player.

- Volume → Performance → Patch → Partial → Sample remains the authoritative object hierarchy.
- A Partial supports the researched S-760 SMT model: up to four mono sample slots or two stereo pairs, subject to validation of source data semantics.
- Root key, fine tune, key/velocity zones, loop start/end/mode, sample rate, channel layout and source identity must survive import.
- TVF, TVA, envelopes and LFO remain shared Partial-level processing where the S-760 model requires it.
- The 27 physical FM-1 keys remain musical Note On/Off input at all times.

The first firmware milestone should be a small, measurable resident-sample voice path. External paging and multi-sample SMT expansion follow only after target timing and memory measurements.

## 7. Performance gates

Do not claim a voice count based on theoretical bus bandwidth alone. For 16-bit mono PCM at 44.1 kHz, the raw payload rate is 88.2 kB/s per continuously streaming voice; stereo and multiple SMT streams multiply this demand. Card protocol overhead, seeks, loop discontinuities, filesystem latency and bus sharing reduce usable throughput.

Required measurements on the actual target:
1. Available application RAM and stack high-water marks under the selected firmware base.
2. SPI1 card read throughput distribution and worst-case latency while the display refreshes.
3. Audio block worst-case execution time at the target sample rate/block size.
4. Cache hit/miss and underrun rates with 1, 4 and 8 voices; expand only from measured headroom.
5. Multi-stream Partial cost, including stereo pairs and layered samples.
6. Loop-boundary prefetch and page-switch correctness.
7. Card removal, corrupted media, missing sample and interrupted transfer behavior.
8. Boot and fallback playback with no phone and no card attached.

Initial performance target: prove one resident mono voice, then four voices. Any higher polyphony or card-streamed voice target is an evidence-based follow-up, not a promised specification.

## 8. Phased implementation plan

### Phase A — webplayer library integrity
- Identify and keep the 562-sample CD-ROM library separate from the 647-sample L-Series archive.
- Repair and verify the committed CD-ROM graph payload against its source inventory.
- Add a metadata-only library index with provenance and confidence fields.
- Implement lazy sample decode, bounded AudioBuffer cache and safe eviction.
- Add user WAV import without changing the original S-760 library.

### Phase B — portable firmware sample-store contract
- Define fixed-size sample descriptors, page descriptors, backend interface and error codes in portable C.
- Add host tests for page bounds, metadata validation, CRC failure, atomic publication, cache pinning and backend errors.
- Keep storage callbacks outside the PCM render function.
- Do not introduce a target-specific card driver yet.

### Phase C — resident sampler baseline
- Connect the existing portable PCM core to a small resident synthetic/test sample set.
- Replace silent voice accounting only after voice lifecycle and release-tail ownership are correct.
- Measure host and target behavior separately; no hardware claim from host tests.

### Phase D — phone/host import
- Specify and test a versioned chunked transfer protocol.
- First target persistent external storage where available; internal flash only for a strictly bounded working set after partition review.
- Test disconnect, retry, checksum, atomic commit and recovery.

### Phase E — M-Card feasibility and driver
- Review the exact board revision and M-Card wiring before any physical work.
- Prototype SPI arbitration and storage driver on a separate development unit or bench setup.
- Measure latency/jitter with display and audio active.
- No modification or installation without explicit owner approval.

### Phase F — standalone paged playback
- Implement card-backed prefetch into fixed RAM page buffers.
- Add loop-aware prefetch, cache pinning, deterministic underrun handling and media-failure fallback.
- Validate progressively at 1, 4 and 8 voices.
- Only then expand SMT, TVF/TVA/LFO processing.

## 9. Safety and governance

- No merge to main, firmware flash, hardware modification, destructive storage write or licence change is authorized by this document.
- Do not overwrite or repurpose stock flash partitions.
- Do not copy GPL or other third-party platform code until the platform/base and licence compatibility review is complete.
- Do not commit extracted sample payloads while redistribution rights are unresolved.
- Keep all work within the Roland S-760 × FM-1 repository; do not transfer project-specific implementation into Moog M55 or FM1UNE.
- Mark all unverified rate mappings, stereo relationships, loop semantics, transport capabilities and M-Card performance as provisional until measured or source-validated.

## 10. Acceptance criteria

This architecture is considered implemented only when all of the following are demonstrated:

- The webplayer exposes the complete, provenance-labelled CD-ROM library and can audition selected samples without decoding the entire bank.
- User WAV import works independently of the original archive.
- The firmware boots and plays its resident fallback samples with no phone or card.
- A validated external source can import samples into the firmware's sample manager.
- With an approved M-Card installed, the firmware can browse and play card-resident samples through bounded prefetch buffers.
- Removing or corrupting external storage does not crash the instrument or prevent fallback operation.
- The 27 keys remain musical input.
- The audio callback performs no storage I/O, dynamic allocation or blocking operations.
- Target RAM, audio timing, cache behavior and storage latency are recorded for the tested firmware/board revision.


## Follow-up implementation notes (2026-12-23)

- The committed Base64 runtime graph was inspected directly on the Alpha branch: the stored payload is 13,475 characters (not divisible by four), whereas the recorded generated payload length is 13,476. This is a confirmed truncation/integrity defect; do not treat the runtime graph as fixed until it is regenerated from the pinned source ISO and the gzip/JSON/source-hash tests pass.
- The webplayer chassis previously used a fixed 1200 × 675 stage without viewport fitting. The app now computes a uniform scale from the usable viewport on startup, resize and orientation change.
- Decoded sample buffers are now held in an eight-entry LRU cache. Original File objects remain available in the sample bank and can be decoded again on demand. Active voices retain their AudioBuffer references when a cache entry is evicted.
- The FM-1-inspired chassis and the physical device display are distinct presentation targets: browser layout fitting does not imply a firmware LCD implementation. The 240 × 240 firmware UI requires a separate target-specific screen/menu implementation and hardware validation.

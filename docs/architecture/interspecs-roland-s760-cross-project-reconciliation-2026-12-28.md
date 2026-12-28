# Roland S-760 × FM-1 — Interspecs cross-project reconciliation

Date: 2026-12-28
Status: **DRAFT / PROJECT-SPECIFIC CONCLUSIONS / DOCUMENTATION ONLY**.

Shared coordination plan: [fm1-interop-specs cross-project reconciliation plan](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/docs/fm1-firmware-research-cross-project-2026-12-27/docs/cross-project-reconciliation-plan-2026-12-28.md).

## 1. Own conclusions first

The FM1UNE recovery coordinator is not a sampler pipeline design. The Roland project has a different asynchronous lifecycle: the audio-side producer requests sample pages; a bounded queue transfers requests; a mainloop consumer reserves cache entries, reads and validates page data, then publishes completed pages for playback. The relevant shared concept is **generation-scoped validity of asynchronous work**, not PCM analysis-window recovery.

The project has already identified important lifecycle rules:
- stale-generation page requests are drained and discarded;
- page data is published only after exact-length read and CRC validation;
- active voices and queued commands must pin sample data against eviction;
- audio ISR must not perform storage reads, CRC, directory parsing or blocking work;
- queue/cache failure and retry semantics must be explicit;
- readiness must be published only after queue/cache/directory/workspace initialization, because the pinned startup sequence can enable interrupts before `app_main()`.

However, the current evidence must be read narrowly. The PI32v2 run #304 is a target symbol-closure/link probe, not proof of live queue/cache instances, a connected ISR producer, a physical storage adapter, complete app integration, measured mainloop latency or physical playback. Host CI covers the specified queue/consumer/parser tests, not target concurrency or hardware behavior.

Therefore:
- use Interspecs for generic generation/version validity, stale asynchronous work rejection, bounded queues, ownership/lifetime and evidence rules;
- keep S7DR/page/cache/voice semantics and exact request/drop/retry policy in this Roland repository;
- do not copy FM Tune's YIN, PCM window, detector priming or pitch-control reset API;
- do not copy Moog's MIDI note-owner tokens as a replacement for sample-page request identity.

## 2. Audited source/document identities

### Page-request pipeline contract

- File: `docs/S760_PAGE_REQUEST_PIPELINE_INTEGRATION_CONTRACT.md`
- Blob: `d36b5621f9273bc01412927e11be55143c63e24b`
- Branch: `docs/s760-page-request-pipeline-contract-2026-12-28`
- Exact source commit for PI32v2 run #304: `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`
- Target-link workflow: run #304 / `52333889532`, pinned Dinghy `14cda7a85d867d9fce7fdc1359b811866cad360e`.
- Host validation runs #1/#2 and extended run #11 are recorded against the same source commit.

### Other inspected project material

| File | Blob | Relevant scope |
|---|---|---|
| `docs/RS760_WEBPLAYER_TO_FIRMWARE_ROADMAP_2026-12-27.md` | `6a3d296da09cd61210021828f7fe58555f9d8bd3` | Firmware transfer stages, audio ISR ownership, sample residency and storage gates |
| `docs/RS760_WEBPLAYER_TO_FIRMWARE_TRANSFER_AUDIT_PROPOSAL_2026-12-28.md` | `7024ad986b0e0c660170df569a4886844edf535b` | WebPlayer vs firmware responsibilities and S-760-specific transfer categories |
| `docs/s760-pcm-p1-voice-ownership.md` | `86f380937667f5546f750b63d1c62b46d77c6a67` | Channel/note ownership, opaque voice handles, release and voice-steal semantics |
| `docs/fm1-sample-engine-resource-plan.md` | `9e4027faf0e61112435c1e47bed39ec042f08b61` | Bounded sample working set, storage abstraction, no allocation in audio callback |
| `README.md` | main branch blob `24f1921d4c57e153eba5387e1e3c5293d55f3db8` | Product hierarchy and strict separation from Moog/FM Tune |

## 3. Roland-specific request lifecycle and current evidence

### 3.1 Producer/consumer split

The page-request contract describes:
- audio-side request production;
- a 16-entry ring with one slot reserved to distinguish full from empty, yielding 15 usable entries;
- bounded consumer drain of at most 8 requests per call;
- an 8-slot page cache;
- exact-length storage read and CRC validation before publication;
- stale-generation request rejection.

The consumer is mainloop-only. Storage access and CRC do not belong in the audio ISR. The queue is bounded by item count, but the current drain limit does not bound elapsed time or bytes: eight maximum-size pages can represent up to 8,192 payload bytes before lookup, CRC and copy costs.

### 3.2 Failure/backpressure semantics

The inspected contract records:
- queue-full push drops the new request and increments overflow count;
- cache reservation failure consumes the already-drained request and does not requeue it;
- read failure/short read fails the reservation and returns the slot to EMPTY;
- a later producer request can retry, but there is no retry delay, suppression table or backoff;
- invalid and stale-generation requests are discarded;
- duplicate requests coalesce only at cache reservation, not in the queue.

This is not yet a complete retry/backpressure policy. The project must decide how cache eviction causes re-request, how repeated storage failures are suppressed/backed off, and how producer demand is restored after a dropped/cache-full request. Do not solve it with unbounded requeue or spinning.

### 3.3 Startup and readiness

The pinned Dinghy startup ordering in the contract enables interrupts before early `app_main()` work. Therefore queue/cache/directory/workspace initialization in `app_main()` cannot safely race an already-active ISR producer.

Required project-local design:
1. static ownership for queue, cache, parsed directory and consumer workspace;
2. producer disabled during initialization;
3. complete initialization and directory validation;
4. active generation established;
5. readiness published last with target-appropriate memory publication;
6. ISR producer checks readiness before enqueueing;
7. failure leaves readiness closed and playback deterministically unavailable.

This is a sampler-specific readiness protocol, not the FM Tune audio-session recovery state machine.

### 3.4 Target-link evidence boundary

Run #304 linked named queue, consumer, page-cache and S7DR parser functions into one PI32v2 probe ELF. The final ELF showed symbol closure and no listed 64-bit division helper symbols. It did **not** prove live application-owned instances, producer/consumer wiring in `app_main()`/`app_audio()`, physical storage mapping, actual RAM cost of live state, or runtime timing. The contract also records .bss and .pool sizes, but warns that the forced-symbol link does not allocate/initialize all live pipeline instances.

Host runs #1/#2 and #11 passed the named strict C99, Python/C parity and sanitizer test suites against the exact #304 source commit. These are host evidence only.

## 4. Cross-project mapping — reusable vs project-local

| Concept | Interspecs reusable principle | Roland-specific meaning |
|---|---|---|
| Generation/version | Work items carry owner-generation identity; stale work is rejected | Page requests carry sample-directory/cache generation |
| Queue | Bounded capacity, explicit overflow and ownership | 16-slot ring / 15 usable requests; drain max 8 |
| Publication | Data becomes visible only after validation and complete initialization | Page published after exact read and CRC success |
| Buffer lifetime | Explicit owner and no reuse while references are live | Voices/queued commands pin sample pages until all references retire |
| Realtime split | No blocking I/O or unbounded work in realtime callback | Audio ISR requests pages; mainloop performs storage read/CRC |
| Recovery | Invalid work is rejected and readiness restored only after valid initialization | Stale request discarded; page load/retry and cache lifecycle policy |
| Test evidence | Exact SHA, test identity, layer and non-claims | Host tests, target symbol link, live app, storage adapter and hardware are separate |

The common rule is **generation-scoped validity of asynchronous work**. The implementations must remain distinct:
- Moog generation/version protects event/state reconciliation and MIDI owner/route semantics.
- Roland generation protects page-request and cache work against stale directory/session state.
- FM Tune generation protects PCM-window and pitch-control state across audio-input discontinuities.

Do not collapse these into one generic event or reset API.

## 5. Proposed Roland-specific tests

1. **Stale request rejection:** enqueue requests under generation G, advance to G+1, and prove no G request is published.
2. **Generation change during consumer drain:** define whether the consumer stops immediately or validates each item; prove no mixed-generation publication.
3. **Queue saturation:** fill 15 usable entries, verify the next push/drop counter, and prove no memory corruption.
4. **Cache full:** confirm current request-loss behavior; after a page is evicted, prove the producer deterministically re-issues it.
5. **Read retry/backoff:** repeated short/error reads must not create unbounded synchronous retries or mainloop starvation.
6. **Publication atomicity:** consumer writes and CRC-validates privately; audio side sees only a complete ready page.
7. **Pin lifetime:** active/releasing voices and queued commands prevent page eviction/reuse; final release allows safe retirement.
8. **Startup race:** simulate IRQ/producer activity before and during initialization; readiness remains closed until all state is valid.
9. **Bounded service slice:** enforce both request and elapsed-time/byte budget; no spin when budget expires.
10. **Parser maximum:** 512-page valid directory and adversarial overlaps; record PI32v2 worst-case time, workspace and stack.
11. **Target application integration:** verify live instances and actual producer/consumer calls in the same application ELF, not just forced function symbols.
12. **Physical storage boundary:** remain blocked until exact V16/bootloader map, readback, range authorization and rollback are established.

## 6. Reconciliation back to Interspecs

Reusable findings to index:
- generation-tagged asynchronous work and stale-generation rejection;
- publish-after-validation and initialization-readiness barrier;
- bounded queue overflow, consumer budgets and explicit backpressure;
- buffer pinning/lifetime while voices or queued work can reference data;
- separation of realtime ISR work from storage/CRC/mainloop services;
- evidence ladder that distinguishes host tests, target object/link, live application integration and hardware.

Keep these Roland-only:
- S7DR directory/page format and CRC rules;
- queue/cache sizes and max drain;
- page residency, eviction and retry policy;
- sample descriptor/voice handle behavior and SMT object model;
- exact Dinghy `st_read()` return convention, flash range and bootloader gate;
- parser 512-page overlap algorithm and its workspace proposal.

## 7. Open decisions and next evidence

- Reconcile the latest target-link and application-ELF progress against the exact current candidate, not only run #304.
- Prove live static instances and actual application callsites; forced symbol inclusion is insufficient.
- Define producer suppression/retry after cache-full and storage errors.
- Define service time/byte budget in addition to the max-eight request count.
- Test readiness publication against the exact interrupt startup ordering and target memory model.
- Prove buffer pinning with active and releasing voices plus queued commands.
- Keep physical storage adapter and flash-map work blocked until explicit platform and rollback evidence.

## 8. Governance

Documentation-only. No Roland source, tests, PR metadata, firmware, physical storage, flash, hardware or license changed. No flash address, storage region or existing slot/blob is selected or authorized by this note.


## 9. Source-level confirmation — audio command queue and current app boundary

A follow-up source inspection distinguishes the command queue from the separate sample-page request pipeline.

| Source | Blob | Source-observed detail |
|---|---|---|
| `firmware/common/s760_audio_cmd.h` | `495fec14a00461368685971f7a473c8da7f1c3d2` | 64-entry power-of-two SPSC command queue; main-loop producer/audio-ISR consumer; volatile 32-bit indices and compiler publication barrier; explicitly not a multi-core/DMA synchronization API |
| `firmware/common/s760_audio_cmd.c` | `ee4aaa61722d8aa6b064408fddee99d6e35d494f` | Bounded push/pop; overflow increments dropped count; critical release overflow sets panic_pending; queue reset is only safe before audio IRQ enable or with IRQ masked |
| `firmware/fm1/s760_fm1_app.c` | `33f9f5f97803d7b74d4226526169ae185306f89e` | Current app slice explicitly has silent app_audio(); s760_voices_silent() is valid only while audio remains silent; no live PCM voice engine is wired into app_audio() in this source |

### Refined conclusions

1. The project has two distinct bounded asynchronous queues: the audio command queue (capacity 64) and the sample-page request queue (16 physical entries, 15 usable, as documented in the page-request contract). They serve different producer/consumer flows and must not be conflated.
2. The audio command queue is explicitly single-core SPSC, with main-loop producer and audio-ISR consumer. Its compiler barrier is not a hardware fence and its header explicitly disclaims multi-core/DMA synchronization. The target startup/IRQ model must remain part of the proof.
3. Critical release overflow sets a panic flag for the consumer to apply after draining. This resembles Moog's fail-safe critical-release principle, but the queue capacity, event model and panic semantics differ.
4. The current FM-1 app source still renders silence. The page-request target link and host tests do not mean the page pipeline is connected to active PCM playback. The existing silent-voice predicate cannot be carried forward once voices exist; the project documents that it must become real active-voice/release-tail accounting before flash-write gating is relied on.
5. The S7DR page generation and request queue remain a separate future/adjacent pipeline; the command queue's 64-entry capacity is not evidence about page-request capacity or cache readiness.

This source pass strengthens the shared principle of explicit queue topology and overflow handling, while reinforcing that **queue role, capacity, synchronization, panic policy and live application integration must be documented separately for each queue**.


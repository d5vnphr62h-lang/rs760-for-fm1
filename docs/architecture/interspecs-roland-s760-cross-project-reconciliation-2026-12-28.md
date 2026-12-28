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


## 10. Current project-status comparison — PR #20 vs PR #37 (2026-12-28)

This later pass supersedes any implication that PR #20's WebPlayer integration branch is the current firmware/page-pipeline base, and tightens the target-link evidence boundary.

### 10.1 Current branches and roles

| Item | Exact head / base | State | Role |
|---|---|---|---|
| main | 04d502291ac5858332b512bccf198064a9c63f97 | Current default branch | Deployment workflow baseline; not the integrated feature candidate |
| PR #20 | head 888fcec53568ab2e94120504d6da7ad2a83a93ad; base work/s760-note-ownership | Draft/open | WebPlayer/app integration of PR #14–#19, including CC120/CC123 handling and browser scenarios |
| PR #37 | head a28756f7e9f9852da4381b793924f3b0f5850879; base main | Draft/open | Firmware page-request pipeline, parser, queue/consumer, startup/readiness and target-link proof plan |

PR #20 and PR #37 are not a simple stack. Compared directly, PR #37 has 109 commits not in PR #20, while PR #20 has 252 commits not in PR #37. PR #20's head is also 98 commits behind current main; the newer main-side work includes the audio-command SPSC queue, target probes, S7PG parser and PI32v2 link/memory work. PR #37 is only 11 commits ahead of current main and is based directly on it.

### 10.2 PR #20 — browser integration evidence

- Exact head: 888fcec53568ab2e94120504d6da7ad2a83a93ad.
- Workflow https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51790273211: PASS on that exact head.
- PR description records 98/98 unit tests, 12/12 browser tests and 17/17 real-app scenarios.
- The combined branch resolves the competing CC120/CC123 implementations by retaining the session/port/channel-scoped behavior from PR #16/#18 and taking the browser test coverage from PR #19. It also carries portId/channel into the real playback router.
- No physical FM-1, phone or real CD-ROM sample test is claimed.

This is useful WebPlayer/app behavior and should not be discarded. However, the branch does not contain the newer 98 main-side commits described above. It is not the current firmware integration base.

### 10.3 PR #37 — current page-pipeline evidence boundary

- Exact PR head: a28756f7e9f9852da4381b793924f3b0f5850879.
- Exact-revision host workflow https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52354835612: PASS.
- Target-link run #304 / https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52333889532 passed on source commit a5cd4a67a901b884a444a4987e9e725ccf9b7b80, not on the current PR #37 head.
- The target-link source commit and current PR #37 head are not in the same direct ancestry line. Key source blobs differ:

| File | Target-link source a5cd4a6... | Current PR #37 head a28756f... |
|---|---|---|
| firmware/common/s760_sample_page.c | 3cfd61cddca842c1342a248b3522a72d11a65a35 | 112f859f8d60eaabf65b05d56a51b5e1198d4f88 |
| firmware/common/s760_sample_page.h | 099a54fb1b33608b8000eb2933f59810958ed2f4 | 02bd054f7b053fdd7a37ddcd85b47acf9188e324 |
| firmware/fm1/s760_fm1_app.c | bc920dad6b2fd75673897a4f5d3d881fddaca8b3 | 33f9f5f97803d7b74d4226526169ae185306f89e |
| firmware/common/s760_pcm.c | 98a47bf7b7e571bbc33454a2b15ed7402e7ad9a0 | 52794efb9822cd60e3488e96dc944e1c8362ab1c |

Therefore the #304 target-link pass is historical evidence for its exact source snapshot, not proof of target-link success on current PR #37 HEAD. PR #37's exact-head host pass is valid for host tests only. A fresh PI32v2 link run is required on the exact current PR #37 head before that gate can be called current.

### 10.4 Firmware application boundary

The current PR #37 source still has a deliberately silent app_audio() bring-up slice. The page request queue/parser/consumer and target-link probes do not yet prove that live PCM voices are connected to the page pipeline. The existing silent-voice predicate is valid only while audio remains silent; before a real voice engine is enabled it must be replaced with actual active/release-tail ownership accounting.

### 10.5 Engineering conclusion and next gate

Treat PR #20 and PR #37 as two useful but separate bodies of work:

1. Preserve PR #20's tested browser CC120/CC123 and note-owner behavior as a feature source, but do not merge its entire old branch over current main.
2. Keep PR #37 as the current main-based firmware/page-pipeline line.
3. Reconcile the browser event changes into that newer line by a source-level diff and targeted replay/reimplementation; retain session, port and channel scoping and test the actual playback router.
4. Re-run PI32v2 target link on exact PR #37 HEAD; do not transfer #304 across changed source blobs.
5. Keep live sample-page publication, PCM voice integration, storage readback and physical playback as separate later gates.

No source, test, PR metadata, firmware, physical storage, hardware or license changed in this status audit. No merge or flash is performed or authorized.

## 10.6 Latest PR #37 head and host-workflow source selection correction

After the preceding status section, PR #37 advanced to exact head a14fb222cb941ee5de98b760661d51cfc033a448. It is still Draft/open and remains based on main.

Seven commits were added after a28756f7e9f9852da4381b793924f3b0f5850879. They include the 512-page parser overlap benchmark, workflow wiring and fixes, and this documentation update. The benchmark is explicitly benchmark-only; the production parser/API/workspace was not changed by that candidate.

Latest PR-head workflow #52360495383 PASS is attached to exact PR #37 head a14fb222cb941ee5de98b760661d51cfc033a448. However, the workflow explicitly checks out source commit a5cd4a67a901b884a444a4987e9e725ccf9b7b80 into a separate s760-source directory before compiling the queue, consumer and directory parser tests. The benchmark source is taken from the PR branch, but the production directory parser linked into it is from that older a5cd source checkout.

Therefore:
- #52360495383 proves that the current PR branch's workflow and test harness execute successfully against the pinned a5cd source snapshot.
- It does not execute the current PR #37 production source files at a14fb222cb941ee5de98b760661d51cfc033a448.
- The 512-page comparison count (7,958 heapsort comparator calls + 511 adjacent checks versus 130,816 current-parser pair bound) is host-only and applies to the benchmark fixture/candidate logic; it is not a measurement of current PR #37 production parser performance or PI32v2 timing.
- Target-link run #304 still belongs to a5cd, and the current PR #37 source blobs remain different.

Next required proof is a new workflow mode that checks out the current PR #37 source tree and runs host tests/benchmark against those exact files, followed by a fresh PI32v2 link on the exact current head. Keep the historical a5cd validation as a separate pinned-baseline result.


## 11. Latest PR #37 exact-revision host run — source identity remains pinned

PR #37 remains Draft/open at head `2384775f6ec37b4d5777f2da1e0e2f432ff34567`.

- Host workflow #52360864095: PASS.
- Its log confirms that the job checks out PR #37 merge ref for the workflow/test harness, then separately checks out production source `a5cd4a67a901b884a444a4987e9e725ccf9b7b80` into `s760-source`.
- Queue, consumer and directory tests therefore execute against the pinned `a5cd4a6...` production source, not the current PR #37 production source files.
- Target-link run #52333889532 is also tied to `a5cd4a6...`; it is not target-link proof for current PR #37 HEAD.
- The 512-page benchmark remains host-only. It does not establish PI32v2 WCET or production parser timing.

The next gate is still to change the workflow source selection so the current PR #37 production files are tested directly, then run a fresh PI32v2 target link on that same exact SHA. Keep the existing a5cd baseline evidence separate. Live page publication, PCM voice integration, storage readback and physical playback remain separate gates.

Interspecs indexes the pinned-source host result as `S760-PAGE-001` and the historical target-link result as `S760-TARGET-001`. Neither record claims current PR #37 production-source target proof.


## 12. Source-tree gap: current PR #37 does not contain the pinned page-pipeline modules

A direct comparison of `firmware/common` at current PR #37 HEAD `2384775f6ec37b4d5777f2da1e0e2f432ff34567` with the pinned PI32v2 source `a5cd4a67a901b884a444a4987e9e725ccf9b7b80` shows that these production modules exist in the pinned source but are absent from the current PR #37 tree:

- `s760_page_request_queue.c`
- `s760_sample_page_request_consumer.c`
- `s760_sample_page_cache.c`
- `s760_sample_directory.c`

The current branch has a different `s760_sample_page.c/.h` implementation. This explains why the workflow pins the old source: its test compilation requires modules not present in the current branch.

**Required next engineering gate:** selectively port/reconcile the missing queue, consumer, cache and directory modules against the current page API, current PCM/app integration and target constraints. Then run host tests and PI32v2 link on the exact same current source SHA. Merely replacing `ref: a5cd...` with the PR head would produce a false fix and likely a compile failure.

No source or workflow code was changed in this audit. The existing #52360864095 PASS remains valid only for the pinned a5cd source and PR #37 test harness; it is not current PR #37 production-source proof.


## 13. Page-pipeline API and payload compatibility audit

The source-tree gap is accompanied by a data-contract mismatch; the old page pipeline cannot be copied into current PR #37 unchanged.

### 13.1 Page API changed

- Pinned a5cd page API: `s760_sample_desc_t` plus `s760_sample_page_t`; helpers calculate expected page extents, validate metadata and verify CRC.
- Current PR #37 page API: `s760_sample_page_parse()` parses an S7PG v1 payload (44-byte header plus PCM16 data) into `s760_pcm_sample_t` and `s760_sample_page_info_t`.
- The old directory/consumer code is based on S7DR metadata and storage offsets. It must be reconciled with the current S7PG payload parser and the current S7DR/S7PG storage contract; the two `s760_sample_page.h` APIs are not source-compatible.

### 13.2 Cache payload capacity mismatch

- Pinned consumer/cache contract: `S760_PAGE_CACHE_PAYLOAD_BYTES = 1024`.
- Current S7PG parser: `S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES = 16372`, including a 44-byte header.
- Therefore the old 1,024-byte cache slot cannot hold every payload accepted by the current S7PG parser. The integration must explicitly choose and validate a page-size contract, bounded chunking, or a cache/workspace redesign. Do not silently enlarge cache slots without a PI32v2 RAM budget.

### 13.3 App and PCM lifetime boundary

- Pinned a5cd app included the PCM engine, PCM command queue, sample-bank manager and load-request layer.
- Current PR #37 app removed those includes/state objects and explicitly leaves `app_audio()` silent in the UI bring-up slice.
- The current PCM engine API can consume a `s760_pcm_sample_t`, but the application has not yet connected page-cache payload ownership/pinning to the lifetime of PCM samples used by active or releasing voices.
- Before enabling audio, define how a READY cache slot becomes a stable PCM sample, how it remains pinned for active/release-tail voices, how generation changes invalidate stale requests, and how the main-loop storage consumer stays outside the audio ISR.
- Replace the current always-silent voice predicate with real active-voice and release-tail accounting before relying on flash-write gating.

**Conclusion:** the next source integration needs an explicit adapter between S7DR directory metadata, S7PG page parsing, cache residency/pinning and PCM voice lifetime. It is not a mechanical file copy. No product source, cache sizing, app audio path or firmware was changed in this audit.


## 14. Review design published

The detailed, non-implementation design is now in `docs/architecture/s760-page-pipeline-integration-design-2026-12-28.md` (commit `d3a307476f92b13c3c6f901105980d998735a4cd`).

It recommends S7DR v1 raw PCM16 pages as the streaming-page contract, keeps S7PG v1 parsing separate unless a new version is approved, and specifies a paged PCM resolver because the current engine expects contiguous sample memory. It also defines queue/cache/storage ownership, page-miss behaviour, generation policy, RAM/WCET gates and staged acceptance tests.

The six acceptance definitions are mirrored in the central Interspecs catalogue as PROPOSED only. No source implementation, workflow mutation, PR update, merge or firmware flash was performed.

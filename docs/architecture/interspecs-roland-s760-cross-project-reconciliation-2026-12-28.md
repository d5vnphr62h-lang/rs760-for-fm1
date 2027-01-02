# Roland S-760 × FM-1 — Interspecs project-local reconciliation

Date: 2026-12-30  
Status: **DRAFT / PROJECT-SPECIFIC / DOCUMENTATION ONLY**  
Active project candidate: [PR #37](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/37), branch `docs/s760-page-request-pipeline-contract-2026-12-28`, product-code baseline `f25c43a47ca2cd68dcbd7e212b3f0057fa5de1d9`.

This document records only Roland-specific architecture, evidence and unresolved gates. Reusable cross-project principles are maintained in the [Interspecs reconciliation plan](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/docs/fm1-firmware-research-cross-project-2026-12-27/docs/cross-project-reconciliation-plan-2026-12-28.md). This companion note does not define a shared runtime API.

## 1. Roland-specific architecture and boundaries

The S-760 page path is a sampler-specific lifecycle:

1. Audio-side code requests a logical sample page.
2. A bounded request queue transfers demand to the main loop.
3. The main-loop consumer resolves directory metadata, reserves cache storage and performs the storage read.
4. A page is published only after exact-length validation and CRC verification.
5. The audio side pins a READY cache page while it is in use; main-loop eviction must not reuse pinned storage.

The audio ISR must not parse the sample directory, read storage, calculate page CRCs, block, or perform unbounded work. The sample-page request queue is distinct from the separate audio-command queue. Their capacities, producers, consumers and overflow semantics must not be conflated.

S7DR directory semantics, S7PG payload semantics, page/cache geometry, sample/voice handles, storage adapter details and the exact retry/eviction policy remain owned by this repository.

## 2. Current PR #37 source and CI identity

PR #37 is open, Draft and unmerged; base is `main`. The product-code baseline exercised by the latest host runs is `f25c43a47ca2cd68dcbd7e212b3f0057fa5de1d9`. The later changes in this reconciliation are documentation-only and do not alter that tested product code.

Exact product-code-baseline workflow results:

| Workflow | Run | Result | Evidence scope |
|---|---:|---|---|
| Page pipeline host tests, PR | 184 / 52809787322 | PASS | Exact PR head; strict C99 plus ASan/UBSan queue, cache, readiness, consumer and directory tests |
| G1 S7DR parser tests, PR | 129 / 52809787263 | PASS | Exact PR head; strict C99 parser tests plus ASan/UBSan |
| Page pipeline host tests, push | 183 / 52809776754 | PASS | Exact pushed head; host validation |
| G1 S7DR parser tests, push | 128 / 52809776758 | PASS | Exact pushed head; parser validation |

The G2 PI32v2 compile/size probe run #19 (`52802565513`) belongs to the earlier source head `f0e5f8c613ffe161486fe0c4832377d719447ce7`, not the current documentation-only head. Its artifact is compile/disassembly/ABI-size evidence only; it is not a full application link or live runtime proof. The current head has no new PI32v2 compile, linked application ELF, linker map or target-runtime result.

Historical PI32v2 link run #304 is tied to source commit `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`, not the current PR #37 head. It is not current-head application-link evidence.

## 3. G2 emitted-code and ABI observations

The G2 target artifact for earlier PR commit `23ca1c0ad2c4baa2199499f1731511fcbe15bacd` (workflow run [#18](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52801461487)) was independently downloaded and its SHA-256 verified against the GitHub artifact digest:

`7eb349097f92a92f1bdd5d2396297d77d7e0bfcc55398db33c0e7391d3e0f03d`.

The inspected PI32v2 disassembly showed:
- queue head/tail accesses emitted as byte-width operations at offsets 192 and 193;
- queue entry fields written before the byte-width head publication store;
- queue overflow counter word-aligned at offset 196;
- cache pin count word-aligned at slot offset 28, with 1,060-byte slot stride;
- readiness gate byte-width load/store;
- cache mutator critical sections containing `cli` and `csync; sti`;
- no unexpected compiler helper symbols in the inspected queue/cache/directory/readiness objects.

The PI32v2 ABI type-size probe reported queue 200 bytes, cache 8,488 bytes, directory 16,392 bytes, consumer workspace 1,024 bytes and readiness gate 1 byte: 26,105 bytes in total for those type sizes. This is not a linker allocation map and does not prove that application instances are allocated or that total application RAM fits.

These observations are limited to compiler output and ABI layout for the pinned toolchain. They do not prove target bus atomicity, interrupt-controller masking/priority, nested-interrupt behaviour, memory-system ordering, target timing or actual application call-site safety.

## 4. Readiness and IRQ integration gate

The pinned Dinghy startup sequence enables interrupts before calling `app_main()`. Therefore an ISR producer cannot safely access queue/cache/directory/workspace objects merely because their initialization is scheduled in `app_main()`.

The readiness contract requires:
- static, zero-initialized readiness storage;
- all queue/cache/workspace instances initialized and directory validation completed before readiness publication;
- readiness publication as the final initialization step;
- the ISR to test readiness before touching any G2 object or pointer;
- no reset or reinitialization while an ISR can observe the objects;
- failure to initialize leaves the gate closed.

The current readiness gate is isolated and host-tested but is not connected to the application ISR. The current app audio callback remains silent; no live G2 producer or PCM page resolver is connected. Do not infer application integration from object compilation or the historical #304 symbol-link probe.

Before connecting G2, still prove the exact ALNK0 interrupt path and priority, whether the CLI critical section masks that interrupt, byte/word access indivisibility under the actual target memory system, and the complete ISR domination of every G2 object access by the readiness check.

## 5. Queue/cache and main-loop behaviour requiring product decisions

Current implementation contracts expose these specific behaviours:
- the 16-entry request ring has 15 usable entries; a full push drops the new request;
- the consumer drains at most 8 requests per call;
- the cache has 8 slots and the consumer does not evict pages itself;
- cache reservation failure consumes the already-drained request; it is not requeued;
- read failure/short read clears the reservation; a later request can retry;
- there is no retry delay, suppression table or backoff for repeated storage failures;
- invalid and stale-generation requests are discarded;
- duplicate requests coalesce at cache reservation, not in the queue.

Before live playback integration, define deterministic re-request after cache eviction/cache-full loss, retry suppression/backoff after storage errors, a byte/time service budget in addition to the count-of-eight bound, watchdog policy during bounded reads, and deterministic audio underrun behaviour. Do not add spinning or unbounded requeue.

## 6. Storage and flash boundary

The consumer accepts a logical offset and exact byte count through a read callback. A future adapter must validate logical bounds without overflow, translate only through an explicitly approved payload descriptor, and return exact byte count or a negative error.

The pinned Dinghy `st_read()` return convention differs from the consumer's byte-count contract. Any adapter must translate the convention without losing errors. No physical flash base, extent, partition, slot or blob is selected or authorized here. Exact V16/bootloader map, full readback, ownership proof and rollback remain prerequisites.

## 7. Remaining Roland gates

1. Confirm actual target interrupt priority and CLI masking behaviour for ALNK0.
2. Confirm target byte/word access atomicity and memory publication assumptions.
3. Establish full linker RAM allocation and application ownership, not just `sizeof` totals.
4. Add a target application-link probe on the exact current PR #37 source, with real static instances and call sites rather than forced function symbols alone.
5. Measure PI32v2 parser worst-case time and main-loop page service latency under maximum valid/adversarial workloads.
6. Define cache-full recovery, storage retry/backoff, service-slice time/byte budgets and underrun behaviour.
7. Integrate a stable cache-page view with PCM voice ownership, including release tails and voice stealing, before enabling playback.
8. Keep physical storage adapter, V16 readback, hardware playback and firmware flash blocked until the relevant owner-approved evidence exists.

## 8. Roland-specific mapping to shared Interspecs principles

The reusable principles and cross-project boundaries are defined centrally in the [Interspecs reconciliation plan](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/d8df4290450e86d51052fd9590f4bda7f2e8740b/docs/cross-project-reconciliation-plan-2026-12-28.md), especially its shared-principles and Roland reconciliation sections. This project-local note does not create a shared queue API, generic synchronization primitive, universal reset policy or cross-project numeric requirement.

The Roland-specific application of those principles is:

| Shared principle (defined centrally) | Roland-specific meaning retained here |
|---|---|
| Generation-scoped asynchronous validity | Sample-directory/page generation; stale S7DR page requests and late consumer completions must not publish into a different media generation |
| Publish only validated data | Raw S7DR page payload becomes READY only after exact-length read and integrity validation |
| Bounded handoff and explicit backpressure | This repository's 16-entry ring has 15 usable entries; max-eight consumer drain; queue-full, cache-full and storage-failure behaviour are recorded in Sections 5 and 6 |
| Explicit ownership lifetime | Cache-page pins must cover every active/releasing PCM voice reference; the separate G3 contracts define the proposed page-handle lifecycle |
| Realtime separation | S7DR parsing, storage access, CRC and page loading remain outside the ALNK0 audio ISR |
| Evidence layers remain distinct | Host tests, PI32v2 object compilation, application link/map, target runtime timing and physical S-760/FM-1 playback are separate gates |

S7DR/S7PG format details, queue/cache capacities, drop/retry/eviction behaviour, Dinghy startup and storage-read conventions, parser performance, page/voice ownership and physical storage gates remain exclusively Roland-specific. The central document indexes the reusable principles; this note records their Roland implementation implications.

This update is a scope reconciliation only. It does not move or remove product source, tests or firmware.

## 9. Target startup and IRQ-source audit — 2026-12-30

A direct source read of the pinned Dinghy revision `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e` adds concrete startup and interrupt-configuration evidence.

### 9.1 Pinned upstream source identity

| File | Blob SHA | Relevant source observation |
|---|---|---|
| `firmware/src/platform.c` | `dbd8b685ab01dc92ef6571293851ec9c42795677` | Startup order, ALNK0/TIMER5 setup, app_main entry |
| `firmware/hal/fm1_irq.h` | `f76f3f6a94ca34804dd809cab8cf07fff96ee12e` | IRQ source IDs, priority encoding, CLI/CSYNC/STI helpers |
| `firmware/hal/fm1_isr.S` | `7bf35833e90f8f2429e614eedfc2348b914f5def` | ISR wrapper save/call/restore/CSYNC/RTI sequence |

### 9.2 Startup ordering confirmed in source

In `fm1_cstart()`, Dinghy:
1. calls `fm1_irq_init()`;
2. clears BSS and initializes runtime data;
3. initializes audio and attaches `isr_alnk0`;
4. starts TIMER5;
5. calls `fm1_irq_enable_all()`;
6. calls `app_main()`.

The pinned platform source configures ALNK0 through `fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3)` and TIMER5 through `fm1_timer5_start(isr_timer5, 4)`. The source comment says TIMER5 outranks the audio ISR. The IRQ HAL encodes the supplied priority in ICFG and exposes `fm1_irq_off()` as `cli`, and `fm1_irq_on()` as `csync; sti`.

This confirms the configured priority values and that global IRQ enable precedes `app_main()`. It does **not** independently establish the silicon's exact priority arbitration, whether `cli` masks every relevant ALNK0 delivery in every state, or whether the chosen critical-section duration is safe under the audio deadline. Those remain target-runtime/architecture validation items.

### 9.3 Exact-head run #19 artifact reinspection

G2 PI32v2 compile/size workflow run #19 belongs to PR #37 source head `f0e5f8c613ffe161486fe0c4832377d719447ce7`. Its artifact ID is `18261063716`, GitHub digest and independently computed local SHA-256 both equal:

`5dc8f9adf1a310482a36564d8ad2bdf9c570409e1fa854f18a22479728149e24`.

The artifact contains five separately compiled production translation units, object disassemblies, undefined-symbol reports and the ABI size probe. It contains no linked application ELF or linker map. The readiness disassembly confirms a byte load of the volatile gate and a byte store for one-shot publication. The C acquire/release barriers are compiler barriers and emit no target instruction. The queue disassembly confirms request fields are written before the byte head publication store; the overflow counter increment is emitted as a word operation. The cache disassembly confirms CLI/CSYNC/STI sequences in main-loop mutators and word accesses for the pin counter.

These are emitted-code observations only. They do not prove the indivisibility of byte/word accesses at the memory bus, hardware memory ordering, or ISR/main-loop interleaving on the physical chip. In particular:
- the 32-bit `overflow_count` getter is a concurrent diagnostic read if used while the ISR can increment it; do not use it for correctness/control, and require a target atomicity proof or IRQ-masked snapshot before relying on a coherent value;
- the cache pin counter is 32-bit and is shared between the ISR pin/unpin side and main-loop mutation checks; its generated word accesses still need target atomicity evidence;
- the readiness byte is the single publication point; compiler barriers alone do not prove the hardware memory-ordering contract.

### 9.4 Revised next gate

A diagnostic-only, non-flashing probe plan is now recorded in [`docs/validation/S760_G2_PI32V2_INTERRUPT_AND_PUBLICATION_PROBE_PLAN.md`](../validation/S760_G2_PI32V2_INTERRUPT_AND_PUBLICATION_PROBE_PLAN.md). It separates CLI/ALNK0 masking, ALNK0/TIMER5 nesting, aligned byte/word stress, readiness-before-access and critical-section timing into independent evidence rows. The plan is design-only; it does not add a probe implementation or authorize target execution.

The source audit narrows the unknowns but does not close them. Required next evidence remains:
1. authoritative PI32v2/AC791N documentation or a controlled target test for CLI global masking and ICFG priority/preemption;
2. controlled target validation of aligned byte and word access indivisibility for the exact shared objects;
3. a target test of readiness publication with the real ALNK0 ISR enabled before `app_main()`, proving the ISR cannot touch any pipeline object before the gate is published;
4. measured maximum IRQ-masked section duration and audio deadline impact;
5. a complete application ELF/linker map with actual statically allocated instances and live call sites.

No G2 ISR integration was added. The application audio callback remains silent. No firmware flash, merge, physical storage mutation or license change was performed.


## 10. PI32v2 toolchain documentation cross-check — version boundary

A secondary review of the public `tidelands/pi32v2-isa` documentation found a useful compiler capability statement: its current `docs/TOOLCHAIN.md` describes `__atomic_*` / `__sync_*` support up to 32 bits and says read-modify-write operations mask interrupts and take the shared core lock. It also describes larger atomic operations as interrupt-masked.

This is **not** accepted as proof for the current G2 objects:
- the Roland workflow pins PI32v2 LLVM release `pi32v2-23.1.7-2`;
- the current public TOOLCHAIN.md example refers to `pi32v2-23.1.8-6`;
- the documentation does not establish that plain volatile byte/word loads/stores are atomic;
- the G2 sources currently use volatile fields and compiler barriers, not `__atomic_*` operations;
- compiler documentation is not a silicon-level bus/interrupt test.

It is a candidate route for a future implementation review, not a basis to replace the present target proof gate. If atomic builtins are considered, compile the exact current sources with the exact pinned release, inspect generated code and runtime helpers, and verify worst-case interrupt masking and audio deadline impact. Do not silently add an atomic runtime helper to the ISR path.

Reference: `https://github.com/tidelands/pi32v2-isa/blob/main/docs/TOOLCHAIN.md` (current documentation branch; version differs from the Roland workflow's pinned release).

No source or workflow change was made.


## 11. Authoritative cross-repository audit — 2026-12-31

The Roland repository is the source of truth for all Roland-specific implementation, test, build and hardware status. Interspecs is a secondary index of reusable principles and cross-project evidence; older central snapshots must be marked historical/superseded rather than used to override newer Roland findings.

The detailed audit, including stale central evidence records, exact PR #37 and diagnostic baselines, S7DR/S7PG terminology, the G3 and physical-storage gates, and the PR #21 workflow scope discrepancy, is maintained in [ROLAND_INTERSPECS_CROSS_REPO_AUDIT_2026-12-31.md](../validation/ROLAND_INTERSPECS_CROSS_REPO_AUDIT_2026-12-31.md).

**Terminology correction:** S7DR v1 describes the streaming directory/page table and its raw mono PCM16 page payloads. S7PG v1 remains a separate self-describing sample-payload/import format. A page becomes READY only after exact-length read and integrity validation of the raw S7DR page payload.

The latest functional G2 diagnostic source remains `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b`; current PR #37 head `a815695d92539a6e2e0fa222f50807f31c18e743` is three documentation-only commits ahead. The isolated compile/link result is not production application integration or target-runtime/hardware proof.

No product source, firmware, tests, physical storage, license or deployment was changed. No merge or flash was performed.


## 2026-12-31 follow-up — display-equipped isolated G2 probe

The FM-1 LCD diagnostic path has now passed exact-head PI32v2 compile/link in [workflow #52961845342](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52961845342), source commit `c0d94bb20d29944d2e2750fb472ae63216048940`. Its artifact [18329345232](https://api.github.com/repos/d5vnphr62h-lang/rs760-for-fm1/actions/artifacts/18329345232) was independently downloaded and checked: ZIP SHA-256 `713a077aa7f1da861ad65c64f180fcf8f0c3a19f4fd90436283220b3df864a1e`; ELF SHA-256 `e4492e5a365b505f6a9b68c65888fbfbcea94e16021b3517321b7cceeedee59b`; all 13 embedded manifest entries passed and the undefined-symbol report is empty.

This closes compile/link verification of the display-equipped isolated probe only. It does not establish target execution, actual IRQ-1 deferral, production G2 object initialization, target atomicity, vector-level nesting, WCET, storage latency or playback. IRQ-1 remains NOT RUN; no flash or merge was performed. See the [Roland-local diagnostic report](../validation/S760_G2_PI32V2_DIAGNOSTIC_COMPILE_LINK_REPORT.md) and [authoritative cross-repo audit](../validation/ROLAND_INTERSPECS_CROSS_REPO_AUDIT_2026-12-31.md).

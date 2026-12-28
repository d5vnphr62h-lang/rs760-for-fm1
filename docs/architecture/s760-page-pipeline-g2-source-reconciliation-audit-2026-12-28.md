# S-760 G2 source reconciliation audit — 2026-12-28

**Status:** G2 implementation not started. Source reconciliation complete; target-safe cache synchronization contract remains unresolved.
**PR:** #37 — Draft/open; no merge.
**Inspected PR head:** `837c50a6f3bf0168a884ee17833d70fefd76dac7`.
**G0:** S7DR v1 raw PCM16 page payloads approved.
**G1:** S7DR parser exists in this branch and has exact-head host evidence recorded separately.

## 1. Current-branch inventory

The inspected PR #37 tree contains:
- `firmware/common/s760_sample_directory.c/.h` — S7DR v1 parser.
- `firmware/common/s760_sample_page.c/.h` — separate S7PG v1 contiguous sample-payload parser.
- `firmware/common/s760_pcm.c/.h` — contiguous PCM sample interface.
- `validation/s760_page_request_pipeline_extended_test.c` — characterization test source.

It does **not** contain:
- `s760_page_request_queue.c/.h`;
- `s760_sample_page_cache.c/.h`;
- `s760_sample_page_request_consumer.c/.h`;
- `s760_page_cache_irq.h/.c`.

The extended characterization test includes `s760_sample_page_request_consumer.h`, so it is not independently buildable from the current branch tree. The existing page-pipeline host workflow avoids that gap by checking out the separate pinned source revision before compiling the pipeline tests. Its successful result therefore proves the pinned source snapshot, not G2 integration into the current PR head.

## 2. Pinned-source modules inspected

Pinned source revision: `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`.

The following modules were inspected:
- `s760_page_request_queue.c/.h`;
- `s760_sample_page_cache.c/.h`;
- `s760_sample_page_request_consumer.c/.h`.

Useful baseline contracts:
- SPSC queue: 16 ring entries, 15 usable; bounded drain of 8; metadata-only requests.
- Cache: 8 slots × 1,024-byte payload; EMPTY/LOADING/READY; generation and load-token checks; exact-length and CRC validation; pin counts.
- Consumer: main-loop-only; synchronous exact-read callback; at most 8 requests per call; raw S7DR payload CRC before READY publication.

These modules are a reference implementation only. Their successful host and target-link runs on the pinned revision do not establish that they are safe to transplant into the current PR branch.

## 3. Reconciliation findings and blockers

### 3.1 Interrupt and memory-order contract

The pinned cache conditionally includes `s760_page_cache_irq.h` under `S760_PAGE_CACHE_FM1_TARGET`, but that adapter is not present in the current PR tree. The cache's comments require main-loop metadata transitions to mask interrupts, while ISR pin/unpin operations are lock-free. The code also uses compiler barriers and volatile fields.

Before porting:
- locate and inspect the exact HAL lock implementation and its interrupt-enable/restore semantics;
- prove that every shared field has a single-writer or protected access pattern;
- verify that pin/unpin cannot race with eviction, generation activation, or READY publication;
- define compiler and CPU publication ordering for the actual PI32v2 toolchain;
- avoid a lock wrapper that unconditionally enables interrupts when called from a nested or already-masked context.

A compiler barrier alone is not a concurrency proof. No target-safe adapter has yet been established in the current source tree.

### 3.2 Queue producer readiness

The pinned queue initializer is intended to run before audio interrupts are enabled. The pinned Dinghy startup ordering documented in the integration contract enables interrupts before `app_main()`. Consequently, initializing the queue from `app_main()` while an ISR producer can run is unsafe.

The current app keeps `app_audio()` silent and has no page-request producer. G2 must remain disconnected from audio until a readiness protocol is implemented and tested. Queue/cache initialization must have explicit static ownership and readiness must be published only after initialization and directory validation.

### 3.3 Cache and consumer policy gaps

The pinned implementation has known characterized behaviours:
- cache-full requests are consumed and not requeued;
- storage failure clears the reservation; a later request retries immediately;
- the consumer has no backoff/suppression policy;
- queue-level duplicate requests are not deduplicated;
- cache lookup-by-key for an ISR-side resolver is not provided;
- no LRU/eviction policy is integrated into the consumer.

These are acceptable characterization facts for an isolated G2 host component, but not a complete live-audio request policy. Do not silently add an ISR retry policy or evict pages without a separately tested ownership contract.

### 3.4 Existing PCM interface remains separate

The current PCM engine accepts a contiguous `s760_pcm_sample_t`. G2 must not pass a single cache page as if it were a complete sample or change the existing PCM API. Paged frame resolution, cross-page interpolation and voice pin lifetime belong to G3.

### 3.5 Storage boundary

The consumer may use only a logical-offset exact-read callback. No physical flash base, partition, slot or blob is selected. The callback remains a host mock until the V16/bootloader map, full readback and ownership/rollback gates are separately cleared.

## 4. G2 implementation boundary

A safe G2 implementation may add the queue, cache and consumer as isolated common modules, with:
- host-portable queue/cache/consumer tests;
- explicit target-lock adapter boundary, not a guessed HAL implementation;
- static caller-owned cache and staging workspace;
- strict exact-length and CRC validation before READY;
- generation/token validation;
- no storage I/O or CRC in the ISR;
- no audio integration and no PCM API changes.

Do not claim target concurrency safety, RAM fit, ISR WCET, storage latency or playback readiness from host tests. Do not wire the producer into `app_audio()` or `app_main()` as part of G2.

## 5. Next required evidence

1. Inspect the pinned Dinghy IRQ primitives and identify the exact lock/restore semantics available to this branch.
2. Define a target lock adapter contract with safe nested-state handling or prove the existing primitive is only called from permitted contexts.
3. Port the queue/cache/consumer selectively and add them to the current branch build.
4. Add strict host tests for FIFO/full/wrap, duplicate coalescing, token/generation staleness, pin balance, pinned eviction, exact read, short read, I/O failure and CRC failure.
5. Run strict C99 and ASan/UBSan on the exact new PR #37 HEAD.
6. Keep target-link/RAM and runtime concurrency evidence separately labelled until exact-head target build and linker accounting exist.

## 6. Scope and non-goals

No firmware flash, physical storage mapping, flash write/erase, PCM playback, paged PCM resolver, license change, PR metadata change or merge was performed. No claim is made that G2 is complete.


## 7. G2 isolated host implementation added

After the reconciliation above, the queue, cache and consumer were added to the current PR #37 branch as isolated common modules:
- `firmware/common/s760_page_request_queue.c/.h`;
- `firmware/common/s760_sample_page_cache.c/.h`;
- `firmware/common/s760_sample_page_request_consumer.c/.h`;
- `firmware/common/s760_page_cache_irq.h`.

The queue/cache/consumer source was selectively ported from the pinned #304 source revision. The current branch now owns the source and tests; the host workflow no longer checks out the older revision for its primary test suite.

### Exact Dinghy IRQ finding

Pinned Dinghy revision: `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`.

The HAL defines:
- `fm1_irq_off()`: `cli`;
- `fm1_irq_on()`: `csync; sti`;
- `irq_save()`: executes `cli` and returns constant zero;
- `irq_restore()`: ignores the saved value and always executes `csync; sti`.

Therefore the generic `irq_save/irq_restore` pair is **not nesting-safe and does not restore prior interrupt state**. The new cache adapter intentionally calls `fm1_irq_off/on` directly and documents a strict call-context precondition: main-loop only, global interrupts enabled on entry, no nesting, not callable from an ISR or an already-masked section. The cache's pin/unpin functions remain ISR-only and do not acquire this main-loop lock.

This resolves the API ambiguity for the isolated component, but it does not prove target runtime concurrency. The target compiler/link and actual ISR interleaving still need exact-head evidence. Do not relax the call-context precondition or use this adapter in a nested critical section.

### Added tests and exact-head evidence

Added:
- `tests/s760_page_request_queue_test.c`;
- `tests/s760_sample_page_request_consumer_test.c`;
- `tests/s760_sample_page_cache_test.c`;
- `tests/s760_sample_page_cache_irq_test.c`;
- `tests/fakes/fm1_irq.h` (host stub for the target adapter boundary).

The cache lifecycle suite covers READY publication, duplicate reservation coalescing, pin/unpin, pinned eviction rejection, bad length, bad CRC, failed loads, stale tokens after slot reuse, full cache, generation-switch barriers, stale handles, refcount underflow and overflow. The IRQ adapter test compiles the target lock path against a host stub and checks balanced lock/unlock calls and that pin/unpin do not acquire the main-loop lock. This validates adapter call shape and balance only; it is not an interrupt concurrency simulation.

The updated workflow `.github/workflows/s760-page-request-pipeline-host.yml` now builds the queue, cache, consumer and directory from the candidate branch itself. It runs strict C99, ASan and UBSan, including the extended pipeline characterization and the 512-page parser harness.

**Exact current candidate SHA:** `01c32460a8c24549caaf3dda754a1a14342b5d2a`.

**CI-PROVEN on that exact SHA:**
- [Page pipeline exact-head host run #52395653961](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52395653961) — success. Strict C99 suite passed; ASan/UBSan suite passed; source checkout was the candidate branch HEAD.
- [G1 S7DR exact-head run #52395653126](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52395653126) — success on the same SHA.

These runs prove the tested host code and fixtures on this exact SHA. They do not prove PI32v2 compilation of the newly ported modules, target RAM fit, target interrupt concurrency, timing/WCET, physical storage reads, or audio playback.

## 8. Remaining G2 gates

1. Run a PI32v2 compile/link probe on the exact candidate SHA, including the target cache adapter, and inspect symbols and linker RAM accounting. A host stub does not substitute for this.
2. Confirm target call sites obey the non-nested main-loop lock precondition; do not wire the consumer into a context that can run with IRQs already masked.
3. Establish target evidence for producer/consumer queue publication and cache pin/unpin interleaving. Compiler barriers and volatile fields alone are not a complete concurrency proof.
4. Keep queue readiness disabled until explicit initialization ownership/readiness publication is implemented. Current `app_audio()` remains silent and no ISR producer is connected.
5. Keep cache-full retry/eviction policy and main-loop time budgeting open. The consumer currently drops a drained request when reserve returns FULL and has no backoff.
6. Keep physical storage adapter, paged PCM resolver and voice integration outside G2.

No firmware flash, physical storage mapping, flash write/erase, merge, or PR metadata change was performed.

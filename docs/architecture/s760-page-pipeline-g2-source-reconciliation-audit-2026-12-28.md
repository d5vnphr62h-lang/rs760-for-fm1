# S-760 G2 source reconciliation audit — 2026-12-28

**Status:** G2 isolated queue/cache/consumer implementation is host-tested and PI32v2 object-compile/ABI-size-probed. Runtime ISR concurrency, readiness integration, RAM instance ownership and playback remain open.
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


## 9. PI32v2 target compile and target ABI sizing

**Pinned toolchain:** PI32v2 LLVM 23.1.7-2, verified archive SHA-256 `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257`.  
**Pinned HAL:** `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`.

The dedicated workflow compiled the four G2 production translation units with the actual PI32v2 compiler:
- `s760_page_request_queue.c`;
- `s760_sample_page_cache.c`, including the production `cli` / `csync; sti` adapter;
- `s760_sample_page_request_consumer.c`;
- `s760_sample_directory.c`.

It also checked the undefined-symbol lists for prohibited 64-bit divide/modulo and atomic runtime helpers and produced target disassembly artifacts.

**Successful target compile/size probe:** [run #52396463862](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52396463862), exact source SHA `9e191cd25f35da63754911a6a6d188f6c4fb4ab8`.

Target ABI object sizes reported by `llvm-nm -S`:
| Object type | Bytes |
|---|---:|
| SPSC request queue | 200 |
| Page cache (8 slots × 1,024-byte payload) | 8,488 |
| S7DR decoded directory | 16,392 |
| Consumer staging workspace | 1,024 |
| **Combined fixed-instance footprint** | **26,104** |

The 26,104-byte total is a target-ABI size calculation for these four objects if instantiated once each. It is not a linker map proving that these instances are currently allocated in the product, nor does it include application stacks, other globals, audio buffers, or future resolver/voice state.

This is **BUILD-OBSERVED / target-object evidence**, not target runtime evidence. It does not prove ISR interleaving, cache pin lifetime under real audio load, WCET, storage latency, target linker RAM fit for live instances, or hardware playback.

### Exact-head regression after the target adapter host-test seam

The test-only IRQ seam was added after an intermediate host run used an outdated workflow revision and attempted to assemble PI32v2 `csync` instructions on x86. That failure was a test-harness mismatch, not a production target compile failure. The corrected host workflow uses `S760_PAGE_CACHE_IRQ_TEST` only for the host lock-balance test; production PI32v2 builds use the direct assembly path.

On exact SHA `62d90534f26141c598b422df1a0886481f7f7322`:
- [Page pipeline host run #52396129614](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52396129614) — PASS, strict C99 + ASan/UBSan.
- [G1 parser run #52396130095](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52396130095) — PASS.

The target compile on `3a4e7f5...` used the same production branch of the adapter as the later test-seam-only change. The workflow is coupled to the host workflow and this audit document so subsequent candidate commits rerun target compilation. The exact-head target compile, target ABI sizing, host tests and G1 parser tests all passed on SHA `9e191cd25f35da63754911a6a6d188f6c4fb4ab8`.

## 10. Current G2 acceptance boundary

G2 source modules now exist in the current branch and pass host tests. Their four production translation units also compile with the PI32v2 compiler, with target ABI sizes recorded. G2 is **not yet accepted for live audio integration**.

Still open:
- prove queue publication and cache pin/unpin interleaving on the target architecture or with a credible target concurrency harness;
- prove that only permitted main-loop contexts enter the non-nested IRQ lock;
- implement and test initialization/readiness publication before any ISR producer is connected;
- decide bounded cache-full retry/eviction and storage-failure suppression;
- measure consumer and storage time budgets;
- instantiate fixed objects only after linker map and total RAM ownership review.

No producer has been wired into `app_audio()`; the app remains silent. No physical read adapter, paged PCM resolver, voice integration, flash mapping, hardware playback, firmware flash or merge was performed.


## 11. G2 readiness-publication gate — exact-head evidence

Added an isolated one-shot readiness gate:
- `firmware/common/s760_page_pipeline_ready.h/.c`;
- `tests/s760_page_pipeline_ready_test.c`;
- `docs/architecture/s760-page-pipeline-g2-readiness-publication-contract-2026-12-28.md`.

The gate is a statically zero-initialized, one-byte volatile flag. The ISR-facing read returns not-ready until main-loop code publishes readiness after queue/cache/workspace initialization and directory validation. Publication is one-shot; there is no reset API. The gate itself does not initialize or validate the objects it protects.

**Exact candidate HEAD:** `c828929ac3dd062dd35abbecf4e6149413cea7f6`.

**CI-PROVEN on that exact SHA:**
- [G1 S7DR parser exact-head run #52397761487](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52397761487) — success.
- [G2 host exact-head run #52397761573](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52397761573) — strict C99 suite and ASan/UBSan suite success, including readiness tests.
- [G2 PI32v2 compile/size run #52397761616](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52397761616) — success. Readiness translation unit compiled for PI32v2; disassembly emitted; undefined-symbol check passed.

The target ABI probe reports `g2_size_ready_gate = 1` byte. Other fixed-instance sizes remain queue 200 bytes, cache 8,488 bytes, directory 16,392 bytes and consumer workspace 1,024 bytes. These are object-size probes, not a linker map or proof of live allocations.

**Evidence limits:** Host tests use deterministic probes and do not simulate actual interrupt preemption. Target object compilation and disassembly do not prove byte-store atomicity under the exact runtime, memory-order behaviour, producer/consumer interleaving, cache pin lifetime, or application startup integration. The gate is not connected to the application, and no ISR producer has been wired into `app_audio()`.

G2 remains **not accepted for live audio integration**. The next required evidence is a target-specific startup/interleaving proof that demonstrates the ISR checks the gate before touching any pipeline state, and that queue/cache publication and pin/unpin are safe under real interrupt interleaving. The current isolated gate only establishes the API contract and host-visible one-shot semantics.


## 12. Readiness gate acquire-side ordering correction — exact-head verification

A follow-up source review identified that the original readiness gate had a release-side compiler barrier before the volatile publication store, but no explicit acquire-side compiler barrier after the ISR observed `ready == 1`. The ISR helper now reads the volatile flag into a local byte, returns immediately unless it equals one, and executes a compiler memory barrier before returning ready. This prevents subsequent pipeline reads in the caller from being moved before the successful gate observation by the compiler. The publication helper retains the release-side barrier before the store.

This is still a compiler-ordering contract for the single-core interrupt model, not a C11 atomic or hardware memory-fence proof. The actual target runtime assumptions remain: single-core execution, indivisible byte access, ISR checks the gate before touching any pipeline object, and no reset/reinitialization while interrupts are active. The gate remains unconnected to the application.

**Exact candidate HEAD:** `67bcca78f50067c3b3baf09f6d3e6fbf4e3f20fc`.

**CI-PROVEN on that exact SHA:**
- [G1 parser run #52398673384](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52398673384) — success.
- [G2 host run #52398673324](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52398673324) — success; strict C99 and ASan/UBSan suites completed.
- [G2 PI32v2 compile/size run #52398673233](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52398673233) — success; readiness, queue, cache, consumer and parser translation units compiled with the pinned PI32v2 toolchain, disassembly emitted, and prohibited undefined-symbol check passed.

The readiness object disassembly contains a byte load of the flag, a comparison against one and a return path before any caller pipeline access. The publication function contains the byte store after the null/already-published checks. Compiler barriers emit no target instruction, as expected; their role is compiler ordering. This disassembly is evidence of emitted instruction shape only, not a proof of runtime interrupt interleaving or hardware atomicity.

The target ABI size probe remains a static type-size measurement, not a linker map proving live allocations or total RAM fit. No queue producer has been connected to `app_audio()`; no physical storage, paged PCM resolver, voice integration, flash mapping, hardware playback, firmware flash or merge was performed.

**G2 status remains:** isolated modules compile and pass host tests, but G2 is not accepted for live audio integration. A credible target concurrency/interleaving proof and startup call-site integration review are still required.

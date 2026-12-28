# S-760 paged-sample request pipeline — integration contract

**Status:** Engineering proposal / audit record. No runtime integration, physical storage mapping, firmware flash, or product-readiness claim is made by this document.

**Scope:** S7DR directory, page-request queue, page-request consumer, page cache, and the future read-only storage boundary. This is specific to `rs760-for-fm1`; cross-project transport contracts belong in `fm1-interop-specs`.

## 1. Evidence: PI32v2 target-link #304

GitHub Actions [run #304](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52333889532) completed successfully on 2026-12-28.

- Branch: `fix/s760-page-cache-platform-irq-boundary`
- Commit: `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`
- Workflow: `S-760 Dinghy 0.6.1 target build probe`
- Job: `Non-flashing PI32v2 application build`
- Pinned Dinghy: `14cda7a85d867d9fce7fdc1359b811866cad360e`
- PI32v2 toolchain archive SHA-256: `a1545cddbc451a06bac43eb5cd96d831470c42a97c5c0b1f98879a20fc7647bd`
- Artifact: `s760-dinghy-pi32v2-build-probe`, 343,789 bytes, SHA-256 `485173129bbcf2eba71440a98e682d1857b5b929e86527ba03a02c2ac4438a7`.

The linker command explicitly forces the following function sections into the same ELF and supplies their object files:

- Page cache: 8 public functions.
- Page-request queue: 5 public functions.
- Request consumer: 1 public function.
- S7DR parser: 2 public functions.

The run log confirms compilation of the queue, consumer, directory parser and target page-cache object, followed by the single PI32v2 link. The final ELF symbol table contains the named functions and no unresolved functional symbols. The queue's object-level `memcpy` dependency resolves to the pinned platform implementation in the final ELF. No `__divdi3`, `__udivdi3`, `__divmoddi4` or `__udivmoddi4` symbol was found in the final symbol table.

### ELF sections

| Section | Bytes |
|---|---:|
| `.text` | 37,844 |
| `.ram_text` | 2,924 |
| `.data` | 8 |
| `.bss` | 50,184 |
| `.pool` | 30,720 |

The .text delta against the preceding cache-only probe is 1,852 bytes. The RAM section sizes are unchanged.

**Evidence limit:** this is a symbol-closure/link probe, not proof of live runtime instances or end-to-end execution. The linker forces function symbols with `-u`; it does not allocate and initialize a page queue, cache, parsed directory or consumer workspace as application-owned instances. The unchanged .bss therefore must not be interpreted as the RAM cost of a live pipeline. No physical storage adapter or live queue producer/consumer is wired into `app_main()` / `app_audio()` by this run. The commit is on the separate branch above and is not the head of PR #33.

## 2. Existing host-test assets and evidence status

The branch at run #304 contains:

- `tests/s760_page_request_queue_test.c`
- `tests/s760_sample_page_request_consumer_test.c`
- `tests/s760_sample_directory_test.c`
- `tests/test_s760_sample_directory_parity.py` on the source revision.
- `validation/s760_page_request_pipeline_extended_test.c` on this documentation branch; it is compiled against the exact #304 source revision by the dedicated workflow.

The strict host runner `tests/run_s760_pcm_tests.sh` compiles and executes the queue, consumer and directory tests. The host workflow also contains ASan/UBSan compile-and-run commands for these components.

The target-link run #304 did **not** execute the existing general host workflow. To close that evidence gap without changing the source branch or PR #33, a dedicated workflow was added on the documentation branch: [host validation run #1](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52352247385) and [run #2](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52352255796) both completed successfully against the exact source commit `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`. Both runs confirmed the checked-out SHA, passed strict C99 queue, consumer and directory tests, passed Python/C S7DR golden-vector parity, and passed the same three C test binaries under ASan/UBSan. The duplicate successful runs are retained as independent workflow executions, not counted as separate test coverage. After adding extended characterization cases, [host validation run #11](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52352516105) also completed successfully against the same exact #304 source commit. It passed the extended test in strict C99 and ASan/UBSan.

Existing tests cover queue FIFO, bounded drain, usable capacity, overflow, wrap/reuse and invalid arguments; consumer load, duplicate coalescing, stale/invalid requests, storage failure, short read and CRC failure; directory valid multi-page input, CRC/length/header rejection, structural rejection, limits and failure-without-publication. The extended characterization test additionally verifies an eight-request consumer drain with a ninth request, the current cache-full drop behavior, stale queued work after a generation change, and immediate retry on a new request after storage failure. These tests are host CI evidence only; they do not establish target timing, concurrency under real interrupts, or a worst-case 512-page parser bound on PI32v2.

## 3. Pinned Dinghy startup ordering: initialization constraint

The pinned `firmware/src/platform.c` startup sequence is:

1. `fm1_irq_init()`.
2. Clear `.bss` and initialize `.pool` / `.data`.
3. Initialize audio hardware with `fm1_audio_init(...)`.
4. Start timer/USB services.
5. Call `fm1_irq_enable_all()`.
6. Call `app_main()`.

The audio ISR can therefore run after global interrupt enable and before or during early `app_main()` work. Do not initialize a queue in `app_main()` while an ISR producer can already access it.

### Required readiness protocol

- Queue, cache, directory output and consumer workspace must have explicit static ownership; the directory output is not a stack local.
- The page-request producer must remain disabled while the pipeline is being initialized.
- Initialize the queue and cache, parse the complete directory into its owned output, and establish the active generation before publishing readiness.
- Publish readiness last, after a compiler/memory publication barrier appropriate to the target.
- The audio ISR checks readiness before enqueueing any page request.
- A failed parse or adapter initialization leaves readiness closed and playback in a deterministic unavailable/underrun state.
- Never reinitialize the queue while the producer can run. Generation changes must reject stale requests and must not invalidate pinned pages or active voices.

A static-zero queue may be a valid initial representation, but this must not be used as an excuse for concurrent reinitialization. The chosen initialization mechanism must be demonstrated by a test or a platform pre-IRQ hook before runtime integration is accepted.

## 4. Storage-read interface boundary

The current consumer API is:

`int32_t read(void *context, uint32_t offset, void *destination, uint32_t bytes)`

Its contract is exact-length success (return `bytes`) or negative error. Short reads are errors. The consumer owns no physical address and must not know a flash base.

A future read-only adapter may receive a validated logical payload base and payload length from a separately approved platform descriptor. For every request it must check, without overflow:

- `offset <= payload_length`
- `bytes <= payload_length - offset`
- translation from logical payload offset to a physical address is within the approved region
- the translated physical range is readable under the exact firmware/bootloader map

Only then may it invoke a platform read. The adapter returns exactly `bytes` on success and a negative status otherwise. It must not erase, program, allocate, or reuse existing slots/blobs.

Pinned Dinghy `st_read()` returns zero on success, not a byte count. It reads in chunks of at most 256 bytes and briefly masks/restores interrupts around each platform flash-read call. A future adapter wrapper would need to translate this return convention into the consumer's exact-byte contract and preserve error information. This observation does not authorize using `st_read()` against any unapproved physical range.

**Hard gate:** no physical base, extent, allow-list, flash partition, existing slot or blob is selected by this contract. The exact V16/bootloader flash map, full readback, ownership proof and migration/rollback contract remain prerequisites.

## 5. Mainloop service contract

The consumer is mainloop-only. It drains at most `S760_PAGE_REQUEST_QUEUE_MAX_DRAIN` (8) requests per call, reserves cache entries, performs synchronous reads for newly reserved entries, and publishes only after exact length and page CRC validation.

The existing API is bounded by request count, not by elapsed time or bytes per iteration. Eight maximum-size pages represent up to 8,192 payload bytes, before directory lookup, CRC and copy costs. Therefore a count limit alone is not a mainloop-latency guarantee.

Before integration, measure and define:

- maximum storage-read latency for the selected adapter;
- maximum bytes and maximum elapsed time per mainloop service slice;
- behavior when a service slice budget is exhausted (retain remaining requests; do not spin);
- watchdog servicing policy during any bounded multi-chunk read;
- queue-overflow and cache-full behavior;
- retry/backoff policy after storage failure, avoiding unbounded repeated reads;
- deterministic underrun behavior in the audio path.

No storage read, CRC, directory parse, blocking wait, or flash operation may run in the audio ISR.

### Observed failure and backpressure semantics

The current code has several consequences that must be treated as explicit runtime behavior, not assumed away:

- The ring has 16 entries but reserves one slot to distinguish full from empty: usable capacity is 15. A push on full drops the new request and increments `overflow_count`.
- The consumer drains at most 8 requests per call. Remaining requests stay queued.
- The page cache has 8 slots. The consumer does not evict pages itself.
- If cache reservation fails (including cache full), the consumer increments `cache_errors` and the already-drained request is not requeued.
- If storage read fails or is short, the consumer fails the reservation and the slot returns to EMPTY. A later request can retry, but there is no retry delay, suppression table or backoff in this consumer.
- Invalid and stale-generation requests are drained and discarded by design.
- Duplicate requests coalesce only once the consumer reaches cache reservation. The queue itself does not deduplicate.

Consequently, a producer that repeatedly requests a page which cannot be loaded can create repeated queue traffic and repeated storage attempts. A cache-full request can be lost after draining and depends on a later producer request to retry. Before live audio integration, define bounded retry/backoff or request suppression, and a deterministic way to re-issue work after cache eviction. Do not solve this by spinning or requeueing indefinitely inside the consumer.



## 6. Directory parser performance audit

The current `s760_sample_directory_parse()` checks each page extent against every earlier page extent. At the configured maximum of 512 pages this is:

`512 × 511 / 2 = 130,816` storage-range comparisons.

The bound is finite, but PI32v2 execution time and mainloop impact have not been measured. The parser is not an audio-ISR function; nevertheless, an unmeasured worst-case mainloop stall is unacceptable as a product-readiness assumption.

A candidate optimization is a deterministic sort of a 512-entry `uint16_t` page-index workspace by `storage_offset`, followed by adjacent-range overlap checks. This needs 1,024 bytes of caller-owned workspace and can reduce comparisons to O(n log n), while leaving the original page-table order unchanged. Do not silently add a 1 KiB automatic stack object or change the parser API without measuring stack/RAM ownership and validating the sorting implementation.

### Host-only characterization added on the documentation branch

validation/s760_page_request_parser_512_benchmark.c now builds a valid 512-page S7DR fixture and checks overlap rejection when the overlapping record is at the beginning, middle and end of page-table order. It also checks the no-overlap case. A benchmark-only heapsort/index-workspace candidate sorts page indexes by storage offset and checks adjacent extents; it does not modify the production parser or directory order.

[Exact-source host workflow run #28](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52359941815) passed strict C99 and ASan/UBSan, with source identity fixed to a5cd4a67a901b884a444a4987e9e725ccf9b7b80. On that Ubuntu 24.04 runner:
- Current production parser, valid 512-page fixture: 741 host CPU clock ticks (diagnostic only; not a stable latency metric).
- Candidate heapsort: 7,958 comparator calls and 511 adjacent-range checks.
- Current nested-loop worst-case pair bound: 130,816 comparisons.
- All valid/overlap fixtures passed parity of accept/reject outcome.

This is evidence that the benchmark harness and candidate overlap algorithm are functionally consistent on the tested cases, and that the candidate performs fewer comparisons on the host. It is not a PI32v2 timing result, a full-parser apples-to-apples benchmark, proof of worst-case behavior for all malformed input, or authorization to change the production parser. The 1,024-byte workspace remains benchmark/test-owned; production RAM ownership is unchanged.

Required remaining audit sequence:

1. Run the same 512-page cases on the actual PI32v2 toolchain and, when possible, target execution.
2. Benchmark a production-shaped workspace-based parser candidate under the same target conditions.
3. Record worst-case time, code size, workspace bytes, stack use and output parity.
4. Retain the current implementation unless the candidate demonstrates a measurable target benefit without violating memory ownership.

## 7. Required acceptance gates

| Gate | Required evidence | Current status |
|---|---|---|
| Target symbol closure | PI32v2 run #304, exact ELF and symbols | **CI-proven** |
| Queue/consumer/parser host tests | Strict C99 tests + Python/C parity on exact #304 commit | **CI-proven** (host runs #1/#2) |
| ASan/UBSan | Queue, consumer and directory tests on exact #304 source | **CI-proven** (host runs #1/#2) |
| Live instance RAM | Target map with statically owned queue/cache/directory/workspace | **Not proven** |
| Startup race prevention | Readiness gate and test of IRQ-before-app_main ordering | **Not implemented** |
| Mainloop time budget | Measured adapter and consumer latency | **Not measured** |
| Backpressure / retry policy | Characterization of current drops/retries; bounded policy and producer suppression | Characterized; **policy not implemented** |
| Parser worst case | Host 512-page overlap characterization; PI32v2 benchmark still required | Host harness **CI-proven**; target timing **not measured** |
| Physical read adapter | Approved V16/bootloader map and bounded adapter | **Blocked** |
| Full readback / migration / rollback | Exact device backup and approved data-preservation contract | **Blocked** |
| Hardware playback | Separate authorized hardware validation | **Not performed** |

## 8. Next implementation boundary

The next safe work is host-only and non-flashing:

1. Add host tests for consumer max-drain with more than eight queued items, generation transition with stale queued work, cache-full request loss, and repeated read-failure retry behavior; treat these as characterization tests until a bounded retry policy is designed.
2. **Done on host only:** add a 512-page parser benchmark/overlap characterization and compare the current algorithm's pair bound with a benchmark-only workspace-sort candidate. PI32v2 timing and a production-shaped candidate remain open.
3. Specify and test readiness publication / initialization ownership before connecting the ISR producer.
4. Keep the read adapter as an interface-only mock until the physical storage gate is cleared.

No merge, firmware flash, physical flash write, license change, PR #33 modification, existing slot/blob reuse, or physical flash address selection is authorized or implied.

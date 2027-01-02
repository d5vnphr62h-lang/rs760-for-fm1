# S-760 G2 queue/cache concurrency source audit

**Status:** SOURCE-OBSERVED audit; not target runtime proof and not live-audio approval.  
**Reviewed branch:** `docs/s760-page-request-pipeline-contract-2026-12-28`  
**Reviewed baseline:** `e31ec79bbdc8812517bd2423a408dc9fb5540111`  
**Scope:** queue, page cache, IRQ adapter, readiness gate and main-loop request consumer. No producer is connected to `app_audio()`.

## 1. Executive result

The current design is internally consistent **only under a narrow single-core execution contract**:

1. Exactly one audio ISR is the queue producer and the only cache pin/unpin caller.
2. The main loop is the sole queue consumer and the sole caller of cache reserve/complete/fail/evict/generation activation.
3. Main-loop cache mutators are entered with global interrupts enabled and use the non-nesting CLI / CSYNC+STI adapter.
4. The ISR checks the static readiness gate before touching any queue/cache/directory/workspace object.
5. Queue/cache initialization and directory validation complete before readiness is published, and none of these objects is reset while the ISR can run.

Under those conditions, the queue's one-empty-slot ring and the cache's IRQ-masked metadata transitions have plausible single-core ISR/main-loop safety. This audit does **not** establish those conditions at real call sites, prove byte/word access atomicity from target runtime behaviour, or prove ISR timing.

## 2. Queue ownership and interleaving

### Shared state

- Producer-owned: `head`, entry contents before publication, and `overflow_count`.
- Consumer-owned: `tail`.
- Both sides observe the opposing index.
- Entry contents are published by writing all three fields, executing a compiler memory barrier, then publishing `head`.
- Consumer observes `head`, executes a compiler barrier, copies the entry, then publishes `tail`.

### Permitted interleavings

| ISR arrival point during main-loop drain | Result |
|---|---|
| Before consumer reads `tail` | Consumer sees the latest published state. |
| After consumer reads `tail`, before it reads `head` | Consumer may see and consume the newly published item. |
| After consumer reads `head`, before entry copy | Consumer may defer the new item until the next drain; the already-visible entry remains protected because `tail` has not advanced. |
| After entry copy, before `tail` publication | Producer can see the old tail and conservatively report full; this can drop a request but cannot overwrite an unread entry. |
| After `tail` publication | Producer sees the released ring slot and may reuse it. |

The producer cannot be interrupted by the main-loop consumer on a single-core MCU: the main loop cannot run until the ISR returns. This is the key reason a producer write followed by a publication barrier and index store is sufficient without a second lock, provided the target's byte loads/stores are indivisible and the processor is single-core.

### Queue findings

- **No overwrite path found** under single-producer/single-consumer ownership.
- **False-full/drop window exists** if the ISR arrives after the consumer copied an entry but before it advances `tail`. This is safe but contributes to request loss; the queue's overflow counter records it.
- `overflow_count` is a 32-bit volatile counter updated by the ISR and may be read by main loop. Its read/update atomicity and alignment should be confirmed against PI32v2 code generation. It is diagnostic only and must not control correctness.
- The API does not enforce single producer or single consumer. Any second ISR producer, nested producer, or second consumer invalidates the proof.
- `queue_init()` is not concurrency-safe. It must remain before producer activation and must never be used for runtime reset while the ISR can run.

## 3. Cache ownership and interleaving

### Main-loop transitions

All state-changing main-loop operations are protected by the target IRQ adapter:
- reserve and publish LOADING;
- final READY publication in complete;
- fail/clear;
- evict/clear;
- generation activation and invalidation.

The adapter is deliberately non-nesting: `cli` on entry, `csync; sti` on exit. All such calls therefore require global interrupts enabled on entry and no enclosing masked section.

### ISR transitions

Only `pin()` and `unpin()` are intended for the audio ISR. They do not acquire the main-loop lock. This is coherent for a single-core system because:
- while ISR code is executing, the main loop cannot mutate the cache;
- while a main-loop cache transition is inside CLI, the ISR cannot enter;
- the cache payload is exposed only after READY publication;
- eviction and generation invalidation reject pinned slots;
- handles bind slot index, generation and load token, preventing an old handle from releasing a reused slot.

### Completion copy outside the critical section

`complete()` validates a LOADING slot, copies payload and computes CRC outside the IRQ-masked publication section, then masks interrupts and revalidates state/generation/token before setting READY. This is safe only while:
- LOADING slots are never visible to ISR pin/read operations;
- no other main-loop context re-enters cache mutation during the copy;
- the storage staging buffer remains stable for the whole call;
- generation changes and failure/eviction remain main-loop-only.

No current code path permits an ISR to mutate a LOADING slot. Do not broaden ISR cache access to reserve, fail, evict, or generation activation.

### Cache findings

- **No cache payload read-before-READY path found** in the current pin API.
- **No eviction while pinned path found** under the stated ownership contract.
- **No stale-handle decrement path found**: unpin checks state, token and generation before decrementing.
- `pin_count` is 32-bit volatile. The single audio ISR is its only increment/decrement owner; main-loop readers/mutators are protected by IRQ masking. Confirm target word access is indivisible and prohibit nested/second ISR callers.
- `complete()` performs an initial LOADING/token/generation check outside CLI. This is acceptable only because it is main-loop-only and no other main-loop caller can run concurrently; this API is not reentrant.
- The lock-balance host test verifies balanced lock/unlock calls, not actual interrupt suppression, priority behaviour or ISR interleaving.

## 4. Readiness gate limits

The gate has release-side and acquire-side compiler barriers around a volatile byte. This provides compiler ordering in the intended single-core interrupt model, but it is not a C11 atomic protocol and does not prove:
- target byte access atomicity;
- correct ISR call-site placement before every pipeline access;
- startup order in the actual firmware entry path;
- absence of a pre-existing producer or alternate access path;
- safe reset/reinitialization while interrupts are active.

The current readiness test calls the gate between simulated initialization steps. It is a sequencing test, not a real interrupt-preemption test.

## 5. Evidence gaps and required tests

| Item | Current evidence | Required next evidence |
|---|---|---|
| SPSC queue ordering | Source review + sequential FIFO/wrap/overflow tests | Deterministic ISR injection at consumer checkpoints; PI32v2 disassembly for index/counter access |
| Queue full/drop | Sequential capacity test | Characterize false-full interleaving and verify no unread-entry overwrite |
| Cache pin vs evict | Sequential state tests + lock-balance seam | Target interleaving harness or on-target controlled interrupt test proving ISR cannot run inside CLI sections |
| Cache publication | Source barriers + sequential tests | PI32v2 disassembly and target test that READY is never observed before payload copy |
| Generation switch | Sequential tests | Interleaving proof for pin/unpin vs generation activation; call-site proof that activation is main-loop-only |
| Readiness/startup | Gate unit test | Actual startup call-site audit and proof that ISR checks gate before all G2 object access |
| 32-bit counters | Declared volatile types | Target disassembly/alignment proof; diagnostic reads must not affect control flow |
| ISR timing | None | Target measurement under worst-case cache pin/unpin and queue push load |

## 6. Next bounded action

Before any G3 resolver or voice integration:
1. Add deterministic queue preemption tests at consumer checkpoints and retain the current SPSC contract.
2. Inspect PI32v2 disassembly for byte indices and 32-bit diagnostic/refcount operations; record alignment and instruction shape.
3. Audit the actual firmware startup and audio ISR call sites to prove readiness is checked before any G2 object access and that initialization occurs before publication.
4. Keep queue producer disconnected from `app_audio()` until all three are complete.

No cache API expansion, runtime audio integration, physical storage mapping, firmware flash, merge or PR metadata change is authorized by this audit.


## 7. PI32v2 object-disassembly inspection

The G2 target artifact from run [#14](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52398809348), built from `e31ec79bbdc8812517bd2423a408dc9fb5540111`, was inspected directly.

Observed instruction shapes:
- Queue `head` and `tail` are loaded/stored with byte-width `b[...]` operations at offsets 192 and 193.
- Queue entry fields are written before the byte-width head publication store.
- `overflow_count` is word-aligned at queue offset 196 and read with a word load; overflow increment is emitted as a word memory increment.
- Cache `pin_count` is word-aligned at slot offset 28; slot stride is 1,060 bytes, also divisible by four. Pin/unpin use word loads and word memory increments/decrements.
- Cache state is read/written with byte-width operations.
- The readiness object is one byte and its load/store are byte-width operations.

This confirms compiler-selected access widths and structure offsets for the pinned PI32v2 toolchain. It does **not** establish the target memory system's atomicity guarantees, bus behaviour, or nested interrupt behaviour. The source contract still requires one producer ISR, one consumer main loop, no nested cache ISR callers, and main-loop critical sections entered with interrupts enabled.

The artifact's ABI probe reports queue 200 bytes, cache 8,488 bytes, directory 16,392 bytes, workspace 1,024 bytes, and readiness gate 1 byte. These are object type sizes, not a linker allocation map.

## 8. Revised assessment

The disassembly review reduces uncertainty about alignment and emitted access widths. It does not close the target atomicity/runtime gate. The 32-bit diagnostic overflow counter remains non-authoritative; do not use it to decide queue correctness or pipeline state. The cache's 32-bit pin count remains protected from main-loop mutation by CLI sections, while its ISR-only mutation depends on there being exactly one non-nested audio ISR caller.

No deterministic interleaving harness has yet been added. Sequential tests and the lock-balance seam must not be described as concurrency proof.


## 9. Current firmware call-site audit

Reviewed `firmware/fm1/s760_fm1_app.c` at the audited branch revision. The application still declares `app_audio()` as a silent callback and does not include or call the G2 queue, cache, readiness gate, directory parser or request consumer. No G2 object is currently instantiated in this application file, and no G2 producer call exists in the audio callback.

This is a positive isolation finding, not startup proof. The actual platform startup path and ISR dispatch are supplied by the selected Dinghy/Felucca base firmware and are not implemented in this repository file. Therefore there is no current G2 startup sequence to approve. When integration is proposed, the owner must review the exact pinned platform startup revision and the full ISR call path before adding any G2 object access. The readiness check must be the first G2 operation in the ISR, and object initialization must precede one-shot publication.

The audit did not change `app_audio()`, add a producer, instantiate cache/queue objects, or modify platform startup.


## 10. Deterministic queue preemption tests — 29 Dec 2026

Added a compile-time-only test hook to the queue drain implementation. The hook is absent from normal production builds unless `S760_PAGE_REQUEST_QUEUE_TEST_HOOK` is explicitly defined. It exposes three deterministic injection points:

1. After the consumer snapshots `tail`, before it snapshots `head`.
2. After the consumer snapshots `head`, before it copies the entry.
3. After the consumer copies the entry, before it publishes the advanced `tail`.

The new `tests/s760_page_request_queue_preemption_test.c` exercises the following outcomes:

- At point 1, an ISR push into an empty queue is visible to the subsequent `head` snapshot and is consumed without reading a partial entry.
- At point 2, a push after the consumer's `head` snapshot is deferred to the next drain; the already-snapshotted request is read intact and the new request remains queued.
- At point 3, a push while the queue still appears full is rejected and increments the overflow counter. After `tail` publication, a subsequent push succeeds. Existing unread entries remain intact and in FIFO order.

Exact-head host evidence:
- Commit: `73f792ae8a7b053d58f818c8d1bc60fb74c5fb47`.
- Host workflow run [#157](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52432589392): **success**, strict C99 and ASan/UBSan, including the new deterministic tests.
- G1 parser workflow run [#102](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52432589389): **success** on the same exact HEAD.
- The PI32v2 G2 compile workflow had succeeded on preceding source-equivalent commit `23b75266d0a949d417d91841f33e526076e98fd6`; the later change in `73f792a` modifies only the host test source. This is not a PI32v2 compile claim on `73f792a`.

These tests establish deterministic algorithmic behaviour at the three modeled queue checkpoints. They do **not** prove actual target interrupt preemption, PI32v2 memory atomicity, interrupt priority behaviour, or cache pin/evict interleavings. The queue's one-producer/one-consumer ownership contract remains mandatory. The cache concurrency and actual firmware startup/ISR gates remain open.



## 11. Cache ISR interleaving model and pinned platform startup audit — 30 Dec 2026

### 11.1 Cache test harness

The target IRQ host test was extended to model one pending audio ISR that becomes runnable immediately after the fake main-loop critical section executes its unlock operation. The fake HAL keeps an interrupt-depth flag; a scheduled ISR callback is deferred while depth is one and dispatched only after the unlock returns depth to zero.

The new cases cover:

- **Pin before eviction:** an already-pinned READY slot causes eviction to return `S760_PAGE_CACHE_ERR_PINNED`.
- **Pending pin during eviction:** the main loop clears a READY slot while interrupts are masked; the pending ISR runs after unlock and sees EMPTY, returning `S760_PAGE_CACHE_ERR_STATE`.
- **Pending pin during generation activation:** old-generation READY data is invalidated under the lock; the pending ISR runs after unlock and sees EMPTY.
- **Pending pin after READY publication:** completion copies and validates payload, publishes READY while masked, then unlocks; the pending ISR runs and successfully pins the fully copied payload.
- **Pin before generation activation:** a live pin causes generation activation to return BUSY; after unpin, activation succeeds.

Exact-head host evidence:
- Commit: `7399c5e29874eaa9634dab4409a2ab6f7134d474`.
- G2 host run [#161](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52769934825): **success**, strict C99 and ASan/UBSan, including the expanded cache interleaving test.
- G1 parser run [#106](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52769934841): **success** on the same exact HEAD.

This host harness verifies the intended serialized outcomes when an interrupt is pending across a critical section. It does not execute PI32v2 interrupt instructions, prove that CLI actually masks the ALNK0 interrupt at the required priority, or prove target bus/atomicity semantics. The production lock precondition remains unchanged: main-loop-only, global interrupts enabled on entry, non-nested; pin/unpin are the only ISR-side cache calls.

### 11.2 Pinned Dinghy platform startup and audio ISR call path

Inspected the pinned base firmware source at `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`, the revision used by the G2 target compile workflow:

- `firmware/crt0.S` enters `fm1_cstart()` with `cli` executed before the C startup call.
- `firmware/src/platform.c:458-462` calls `fm1_irq_init()`, clears `.bss` and the pool, then copies initialized data/runtime sections.
- `firmware/src/platform.c:483-490` initializes ALNK0 with the `isr_alnk0` wrapper, starts USB and TIMER5, and only then calls `fm1_irq_enable_all()`.
- `firmware/src/platform.c:491` calls `app_main()` **after global interrupts are enabled**.
- `firmware/hal/fm1_audio.h:71-74` attaches the ALNK0 IRQ wrapper during audio initialization.
- `firmware/hal/fm1_isr.S` defines `isr_alnk0` as an assembly wrapper that saves context, calls `fm1_alnk0_irq`, restores context, executes `csync`, and returns with `rti`.
- `firmware/src/platform.c:366-388` implements `fm1_alnk0_irq()`. It sets `in_audio`, reads/acknowledges ALNK0 status, clears the free half-buffer, and calls `app_audio(o, HALF_FRAMES)` at line 378.

**Startup implication:** `app_main()` is not guaranteed to initialize G2 before the first audio ISR can run. Any future G2 objects initialized from `app_main()` therefore require a statically allocated, zero-initialized readiness gate. The ISR-side callback must check that gate before any queue, cache, directory, workspace, or other G2 object access. Main-loop initialization must finish all objects and validate the directory before the one-shot ready publication. The existing gate implementation is designed for this fail-closed startup sequence, but it is not currently wired into the application callback.

**Current application isolation:** `firmware/fm1/s760_fm1_app.c` still has a silent `app_audio()` callback and no G2 includes, object instances, initialization or calls. It is an app-layer source file; the selected base firmware supplies the platform translation unit and startup. No G2 startup integration exists in the current branch. This source audit does not infer a complete firmware image or linker integration from the app-layer file.

The startup sequence is now source-observed for the pinned Dinghy revision. It does not establish that the same call path applies to any different Felucca/Dinghy revision or a future platform integration. Any integration PR must pin the exact base-firmware revision and re-audit the call path.

### 11.3 Remaining gates

| Gate | Status after this update |
|---|---|
| Queue checkpoint algorithmic interleavings | Host-tested at exact HEAD |
| Cache pin/evict/generation/publication modeled interleavings | Host-tested at exact HEAD |
| Production CLI/CSYNC/STI behaviour on PI32v2 | Source/disassembly evidence only; target runtime pending |
| Actual application startup ordering | Source-observed for pinned Dinghy revision; G2 is not integrated |
| Readiness gate wired as first G2 callback operation | Not implemented |
| Actual ALNK0 ISR interleaving and timing | Hardware/target test pending |
| Storage resolver, physical mapping and page-read latency | Not implemented / pending |

No G2 objects, producer calls, readiness checks, or platform startup changes were added to `s760_fm1_app.c` or the pinned platform. The audio path remains intentionally disconnected.


## 12. Exact-head PI32v2 disassembly and ABI review — 30 Dec 2026

The G2 target workflow was rerun on exact PR head `23ca1c0ad2c4baa2199499f1731511fcbe15bacd` (workflow run [#18](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52801461487), success). Its artifact `s760-g2-pi32v2-compile-evidence` (artifact ID `18260289914`) was downloaded and independently SHA-256 checked against the GitHub artifact digest:

`7eb349097f92a92f1bdd5d2396297d77d7e0bfcc55398db33c0e7391d3e0f03d`

The archived PI32v2 disassembly was inspected directly. The following code-generation facts were confirmed:

- Queue `head` and `tail` are byte loads/stores at structure offsets 192 and 193. Queue entry fields are stored before the byte-width `head` publication store.
- Queue `overflow_count` is word-aligned at offset 196; its increment and getter use word operations. It remains diagnostic only.
- Cache `pin_count` is word-aligned at slot offset 28. The slot stride is 1,060 bytes, divisible by four. `pin()` and `unpin()` use word loads and word memory increment/decrement operations for the count.
- Cache slot state is accessed with byte-width operations.
- The readiness gate is accessed using a byte load in `s760_page_pipeline_ready_isr()` and a byte store in `s760_page_pipeline_publish_ready()`. The compiler barriers are ordering constraints and do not appear as runtime instructions in this disassembly.
- The target cache mutators contain the expected `cli` entry and `csync; sti` exit instructions. This is emitted-code evidence for the pinned toolchain, not proof of interrupt-controller masking at runtime.

The exact-head target ABI probe reports:

| Object type | PI32v2 size |
|---|---:|
| Request queue | 200 bytes |
| Page cache | 8,488 bytes |
| Sample directory | 16,392 bytes |
| Consumer workspace | 1,024 bytes |
| Readiness gate | 1 byte |
| **Combined type-size total** | **26,105 bytes** |

The 26,105-byte total is a sum of object type sizes, not a linker map or a claim that these instances have been allocated in the application. It excludes application state, stack, platform runtime, and any future voice/PCM state.

The object undefined-symbol checks found no unexpected compiler runtime helpers in the queue, cache, directory, or readiness objects. The consumer object's four undefined symbols are the expected calls to queue drain and cache reserve/complete/fail; they are not compiler helper dependencies.

**Evidence boundary:** this confirms instruction selection, field offsets, alignment, and type sizes for the pinned PI32v2 compiler/toolchain at this exact source head. It does not prove that byte or word operations are indivisible on the target memory system, that `cli` suppresses the relevant ALNK0 interrupt at the required priority, or that nested/competing ISR access is impossible. Target runtime atomicity, interrupt priority and timing remain open. No G2 object has been instantiated in `s760_fm1_app.c`; the audio callback remains disconnected.


## 13. Cache interleaving gap closure C1/C2/C5 — 30 Dec 2026

The cache test suite was extended on exact branch HEAD `c54a093ffdb1253fca17828b31b26fd35e3a82c5`.

### C1 — ISR pin attempt during reserve

The fake IRQ adapter schedules a pending ISR pin for slot zero before `reserve()`. The callback is dispatched only after the reserve critical section unlocks and the fake interrupt depth returns to zero. The test verifies that pin returns `S760_PAGE_CACHE_ERR_STATE`, the slot is `LOADING`, generation and load token match the reservation, and `pin_count` remains zero.

### C2 — ISR pin attempt in the payload-copy / READY-publication window

A compile-time-only seam, enabled solely by `S760_PAGE_CACHE_TEST_HOOK`, calls the test callback after the payload copy and compiler barrier but before `complete()` enters its final IRQ-masked publication section. The callback verifies that the bytes have been copied while the slot is still `LOADING`, then calls `pin()` and expects `S760_PAGE_CACHE_ERR_STATE`. Completion subsequently publishes `READY`; a normal pin then succeeds and can be unpinned.

The hook is not compiled into production builds unless the explicit test macro is defined. The test demonstrates the state-machine behaviour at this deterministic host checkpoint; it is not a real PI32v2 interrupt-preemption test.

### C5 — stale unpin after same-slot recycling

The state-machine test now:
1. loads and pins page A in slot S;
2. unpins and evicts A;
3. reserves and completes page B in the same physical slot S;
4. pins B;
5. attempts to unpin A's old handle.

The old handle returns `S760_PAGE_CACHE_ERR_STALE`; B remains READY with its new token and `pin_count == 1`. Unpinning B's current handle then succeeds and returns the count to zero.

### IRQ dispatch guard and CI coverage

The fake IRQ adapter now asserts that a deferred ISR callback is dispatched only when `irq_depth == 0`. The PR path filter includes both `tests/s760_sample_page_cache_test.c` and `tests/s760_sample_page_cache_irq_test.c`. The IRQ test is compiled with `S760_PAGE_CACHE_TEST_HOOK` in both strict C99 and ASan/UBSan phases; the production translation units in the PI32v2 workflow are built without that macro.

Exact-head evidence for `c54a093ffdb1253fca17828b31b26fd35e3a82c5`:

- G2 host push run [#177](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52809400216): **success**; strict C99 and ASan/UBSan, with both cache test executables reporting PASS.
- G2 host PR run [#178](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52809410464): **success**; strict C99 and ASan/UBSan.
- G1 parser push run [#122](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52809400163): **success**.
- G1 parser PR run [#123](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52809410441): **success**.
- G2 PI32v2 compile/ABI probe run [#21](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52809400160): **success**; pinned toolchain and Dinghy HAL verification, production G2 translation-unit compile, ABI size probe and evidence artifact upload all completed.

**Evidence boundary:** C1, C2 and C5 are now host-tested on the exact commit, in strict C99 and under ASan/UBSan. The PI32v2 run proves target compilation and ABI probe completion for the production configuration without the test hook. None of these results proves physical interrupt masking, target memory atomicity, ALNK0 priority behaviour, or actual hardware ISR timing. The app remains disconnected from G2 and no firmware integration or flash validation is implied.

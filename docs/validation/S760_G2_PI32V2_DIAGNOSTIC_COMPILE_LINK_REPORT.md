# S-760 G2 PI32v2 isolated diagnostic — compile/link report

**Status:** COMPILE/LINK PASS — STATIC EVIDENCE ONLY. The diagnostic has not been executed on an FM-1.  
**PR:** [#37](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/37), Draft/open/unmerged.  
**Exact PR HEAD compiled:** `2c80605ae1f07f9ea9c06559fe876fd8a27e4fe5`.  
**Last functional diagnostic-source change:** `af9ddb177b49ea916fde602ad2f7f7d8b956b01b`; the exact compiled PR head includes a comment-only cleanup after it.  
**Probe source blob:** `11dc14fa23944e4b9cb8788429e6b751931930c0`.  
**Probe source:** [`firmware/diagnostic/s760_g2_pi32v2_probe.c`](../../firmware/diagnostic/s760_g2_pi32v2_probe.c)  
**Readiness implementation:** [`firmware/common/s760_page_pipeline_ready.c`](../../firmware/common/s760_page_pipeline_ready.c)  
**Workflow:** [S-760 G2 isolated PI32v2 probe compile-link (NO FLASH)](../../.github/workflows/s760-g2-isolated-probe-compile.yml)  
**Diagnostic push run:** [success on source commit `af9ddb177...`](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868000577)  
**Diagnostic PR run:** [success on exact PR HEAD `2c80605...`](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868024943)  
**Exact-HEAD host validation:** [G2 host PR run](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868024872) · [G1 parser PR run](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868024816)  
**Artifact:** [s760-g2-isolated-probe-compile-link-no-flash](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868024943/artifacts/18289526816)

## 1. Reproducible build identity

| Input | Identity |
|---|---|
| PI32v2 toolchain | `pi32v2-23.1.7-2` |
| Toolchain archive SHA-256 | `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257` |
| Compiler | Clang 23.1.7, target `pi32v2` |
| Dinghy source | `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e` |
| Build target | `-mcpu=ac791n` |
| Link mode | `-nostdlib`, pinned Dinghy `app.ld`, `crt0.S`, `fm1_isr.S`, `fm1_vec.S` |
| Exact build checkout | `2c80605ae1f07f9ea9c06559fe876fd8a27e4fe5` |
| Dirty source status | empty |

The workflow verifies the toolchain archive SHA-256 before extraction and verifies the exact Dinghy Git revision before compiling. It compiles the diagnostic entry and the actual production `s760_page_pipeline_ready.c` implementation into the same isolated ELF. It does not include Dinghy `platform.c`, which would introduce unrelated platform startup, settings, storage and OTA paths.

## 2. Link result and memory footprint

The diagnostic-only ELF linked successfully with an empty undefined-symbol report.

| ELF section | Size | Address |
|---|---:|---:|
| `.text` | 2,396 B | `0x02000120` |
| `.ram_text` | 0 B | `0x01C00000` |
| `.data` | 0 B | `0x01C08000` |
| `.bss` | 4,172 B | `0x01C08000` |
| `.pool` | 0 B | `0x01C20000` |
| `.noinit` | 64 B | `0x01C7C000` |

The BSS contains the 4,096-byte two-half diagnostic audio buffer and 76 bytes of probe state, including the production one-byte readiness gate. The 64-byte `.noinit` region is the Dinghy fatal-crash record. This is the diagnostic image's footprint, not the production S-760 application or G2 runtime RAM budget.

The linker map and symbol report expose the actual static addresses:

- readiness gate: `0x01C09036` (one byte)
- shared byte test object: `0x01C09037`
- aligned shared word test object: `0x01C09044`
- publication sentinel: `0x01C0902C`

The ELF contains `s760_page_pipeline_ready_isr`, `s760_page_pipeline_publish_ready`, `fm1_alnk0_irq`, `fm1_timer5_irq`, and the retained `s760_probe_irq1_mask_window` entry. The compiler-generated disassembly is included for review. The byte and aligned word accesses are emitted as byte-width and word-width loads/stores. This proves compiler lowering only; it does not prove physical bus indivisibility, controller ordering, or runtime behaviour under nested interrupts.

## 3. IRQ-1 probe logic and its limit

The retained, callable `s760_probe_irq1_mask_window()` function is not automatically invoked by `app_main()`. If separately authorized and invoked on target, it:

1. snapshots the ALNK0 C-handler entry counter immediately before `fm1_irq_off()`;
2. enters the pinned `cli` helper and waits for the caller-supplied bounded TIMER4 interval;
3. samples the ALNK0 half-buffer pending bit and the entry counter again while still masked;
4. restores interrupts with `fm1_irq_on()`;
5. waits up to 1 ms for an ALNK0 C-handler entry and records the post-restore count and pending-bit snapshot.

The pre-CLI snapshot is deliberately conservative: if an ALNK0 callback occurs between the counter snapshot and the CLI instruction, the entry delta causes the test to fail rather than hiding that event in a post-CLI baseline. Its return value is positive only if the ALNK0 pending bit was observed during the mask window, the C-handler entry count did not change from the pre-CLI snapshot through the masked interval, and an entry occurred after restore. The mask duration is capped at 1 ms. This cap is a probe safety bound, not an owner-approved audio deadline. A run with no pending ALNK0 event is inconclusive.

This is still only probe logic. No invocation has occurred, and IRQ-1 remains open pending target measurements.

## 4. Other probe coverage and limits

**Implemented in the isolated diagnostic:**

- Uses the actual production one-byte readiness-gate implementation.
- Keeps the gate closed for a bounded startup observation window after global IRQ enable. Early ALNK0 callbacks count the closed-gate event, output silence and return without reading post-publication sentinel or shared test state.
- Publishes a sentinel and test values before one-shot readiness publication.
- Checks the sentinel after readiness publication.
- Alternates aligned 8-bit and 32-bit shared values in the main loop while ALNK0 samples them.
- Tracks TIMER5 entry while the ALNK0 C callback is active.
- Uses fixed-size static state, bounded ISR work and no storage or flash APIs.

**Important limitations:**

- The readiness test uses a sentinel and test objects, not the production queue/cache/directory/workspace. It verifies the readiness helper's observed ordering in this isolated harness, not full production G2 initialization.
- TIMER5-during-audio observations cover C-handler body overlap. They can miss nesting in the assembly ISR wrapper's entry/exit windows; zero counters cannot prove absence of vector-level nesting.
- Finite byte/word stress counters are runtime observations and have not been collected.
- Static single-instruction load/store emission does not establish hardware bus atomicity for all RAM regions or silicon revisions.
- The probe initializes the audio peripheral and enables ALNK0/TIMER5 if executed. It outputs silence, but physical execution still requires the separate authorization, muted/disconnected audio setup, approved timing budget and rollback path.

## 5. Evidence package and checksums

- Artifact ID: `18289526816`.
- Artifact ZIP size: 25,577 bytes.
- GitHub artifact SHA-256: `56c391ca4f14b8dace4383c24315d78ac9197cf4c5f35143e09087ff6cd3ab02`.
- Independently downloaded artifact ZIP SHA-256: the same value.
- ELF SHA-256: `4da0bc88fbf73947b7f9dbb17f215af56672dbc984c967d9ac9788e3a7add50e`.

The artifact contains the ELF, linker map, section report, object and linked disassembly, static symbol/address report, undefined-symbol report, toolchain version and archive checksum, pinned Dinghy revision, exact source commit, clean-tree status and per-file SHA-256 manifest. The per-file manifest was independently checked against the downloaded artifact; all entries passed.

## 6. What this closes — and what it does not

**Closed for exact PR HEAD `2c80605ae1f07f9ea9c06559fe876fd8a27e4fe5`:**

- The isolated probe compiles with the pinned PI32v2 compiler and strict warnings.
- Dinghy startup and ISR wrapper assembly compile.
- The diagnostic image links against the pinned Dinghy linker script.
- The actual production readiness-gate implementation is linked into the diagnostic image.
- The linked ELF has no undefined symbols.
- The linker map, static symbol addresses, section report, disassembly and checksums were generated and retained.
- Exact-head diagnostic push and pull-request workflows passed.
- Exact-head G1 parser and G2 host-contract pull-request workflows passed; corresponding push workflows also passed on the same code state.

**Still open pending separately authorized target execution:**

- IRQ-1: actual ALNK0 deferral and service after `cli` / `csync; sti`.
- IRQ-2: actual ALNK0/TIMER5 priority and complete vector-level nesting/entry/exit ordering.
- MEM-1: target-observed aligned 8-bit/32-bit access behaviour and shared-state stress.
- PUB-1: observed early ISR entry while the actual readiness gate remains closed, followed by safe post-publication sentinel observation.
- TIME-1: measured critical-section duration and audio-service deadline impact against an owner-approved budget.

No target execution, firmware flash, production application link, production G2 integration, storage access, flash write, or audible playback test occurred. The diagnostic is not a flashable release. Hardware execution remains a separate owner-authorization gate.

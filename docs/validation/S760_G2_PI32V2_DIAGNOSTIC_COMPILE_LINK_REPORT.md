# S-760 G2 PI32v2 isolated diagnostic — compile/link report

**Status:** COMPILE/LINK PASS — STATIC EVIDENCE ONLY. The diagnostic has not been executed on an FM-1.  
**PR:** [#37](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/37), Draft/open/unmerged.  
**Exact PR HEAD compiled:** `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b`.  
**Last functional diagnostic-source change:** `b798707575542b133797623c213cf2fda398d622`.  
**Probe source blob:** `2fa471d425d7e674751a1afb5320c36a2b7766c8`.  
**Probe source:** [`firmware/diagnostic/s760_g2_pi32v2_probe.c`](../../firmware/diagnostic/s760_g2_pi32v2_probe.c)  
**Readiness implementation:** [`firmware/common/s760_page_pipeline_ready.c`](../../firmware/common/s760_page_pipeline_ready.c)  
**Workflow:** [S-760 G2 isolated PI32v2 probe compile-link (NO FLASH)](../../.github/workflows/s760-g2-isolated-probe-compile.yml)  
**Diagnostic push run:** [success on source commit `b798707...`](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868193471)  
**Diagnostic PR run:** [success on exact PR HEAD `fdec0e...`](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202395)  
**Exact-HEAD host validation:** [G2 host PR run #284](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202363) · [G1 parser PR run #229](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202452)  
**Artifact:** [s760-g2-isolated-probe-compile-link-no-flash](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202395/artifacts/18288558315)

## 1. Reproducible build identity

| Input | Identity |
|---|---|
| PI32v2 toolchain | `pi32v2-23.1.7-2` |
| Toolchain archive SHA-256 | `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257` |
| Compiler | Clang 23.1.7, target `pi32v2` |
| Dinghy source | `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e` |
| Build target | `-mcpu=ac791n` |
| Link mode | `-nostdlib`, pinned Dinghy `app.ld`, `crt0.S`, `fm1_isr.S`, `fm1_vec.S` |
| Exact build checkout | `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b` |
| Dirty source status | empty |

The workflow verifies the toolchain archive SHA-256 before extraction and verifies the exact Dinghy Git revision before compiling. It compiles the diagnostic entry and the actual production `s760_page_pipeline_ready.c` implementation into the same isolated ELF. It does not include Dinghy `platform.c`, which would introduce unrelated platform startup, settings, storage and OTA paths.

## 2. Link result and memory footprint

The diagnostic-only ELF linked successfully with an empty undefined-symbol report.

| ELF section | Size | Address |
|---|---:|---:|
| `.text` | 2,420 B | `0x02000120` |
| `.ram_text` | 0 B | `0x01C00000` |
| `.data` | 0 B | `0x01C08000` |
| `.bss` | 4,176 B | `0x01C08000` |
| `.pool` | 0 B | `0x01C20000` |
| `.noinit` | 64 B | `0x01C7C000` |

The BSS contains the 4,096-byte two-half diagnostic audio buffer and 80 bytes of probe state, including the production one-byte readiness gate. The 64-byte `.noinit` region is the Dinghy fatal-crash record. This is the diagnostic image's footprint, not the production S-760 application or G2 runtime RAM budget.

The linker map and symbol report expose the actual static addresses:

- readiness gate: `0x01C0903A` (one byte)
- shared byte test object: `0x01C0903B`
- aligned shared word test object: `0x01C09048`
- publication sentinel: `0x01C09030`

The ELF contains `s760_page_pipeline_ready_isr`, `s760_page_pipeline_publish_ready`, `fm1_alnk0_irq`, `fm1_timer5_irq`, and the retained `s760_probe_irq1_mask_window` entry. The compiler-generated disassembly is included for review. The byte and aligned word accesses are emitted as byte-width and word-width loads/stores. This proves compiler lowering only; it does not prove physical bus indivisibility, controller ordering, or runtime behaviour under nested interrupts.

## 3. IRQ-1 probe logic and its limit

The retained, callable `s760_probe_irq1_mask_window()` function is not automatically invoked by `app_main()`. If separately authorized and invoked on target, it:

1. snapshots the ALNK0 C-handler entry counter immediately before `fm1_irq_off()`;
2. enters the pinned `cli` helper and samples the ALNK0 half-buffer pending bit before waiting;
3. waits for the caller-supplied bounded TIMER4 interval, then samples the pending bit and entry counter again while still masked;
4. restores interrupts with `fm1_irq_on()`;
5. waits up to 1 ms for an ALNK0 C-handler entry and records the post-restore count and pending-bit snapshot.

Its return value is positive only if the initial pending snapshot is clear, the ALNK0 pending bit becomes set during the mask window, the C-handler entry count does not change from the pre-CLI snapshot through the masked interval, and an entry occurs after restore. The pre-CLI baseline is conservative: an ALNK0 callback in the narrow snapshot-to-CLI interval causes the test to fail rather than being hidden in a post-CLI baseline. The mask duration is capped at 1 ms. This cap is a probe safety bound, not an owner-approved audio deadline. A run without a fresh pending transition is inconclusive.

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

- Artifact ID: `18288558315`.
- Artifact ZIP size: 25,836 bytes.
- GitHub artifact SHA-256: `35ad6da37d97644e43d29e7ced19334d5a5d7e1366553f72c2cf29ce59f82a39`.
- Independently downloaded artifact ZIP SHA-256: the same value.
- ELF SHA-256: `4c63f2e30ddbfe60dfdee229a3140828e3f2a222522e415e10dc5f7dc1b08987`.

The artifact contains the ELF, linker map, section report, object and linked disassembly, static symbol/address report, undefined-symbol report, toolchain version and archive checksum, pinned Dinghy revision, exact source commit, clean-tree status and per-file SHA-256 manifest. The per-file manifest was independently checked against the downloaded artifact; all entries passed.

## 6. What this closes — and what it does not

**Closed for exact PR HEAD `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b`:**

- The isolated probe compiles with the pinned PI32v2 compiler and strict warnings.
- Dinghy startup and ISR wrapper assembly compile.
- The diagnostic image links against the pinned Dinghy linker script.
- The actual production readiness-gate implementation is linked into the diagnostic image.
- The linked ELF has no undefined symbols.
- The linker map, static symbol addresses, section report, disassembly and checksums were generated and retained.
- Exact-head diagnostic push and pull-request workflows passed.
- Exact-head G1 parser and G2 host-contract push and pull-request workflows passed.

**Still open pending separately authorized target execution:**

- IRQ-1: actual ALNK0 deferral and service after `cli` / `csync; sti`.
- IRQ-2: actual ALNK0/TIMER5 priority and complete vector-level nesting/entry/exit ordering.
- MEM-1: target-observed aligned 8-bit/32-bit access behaviour and shared-state stress.
- PUB-1: observed early ISR entry while the actual readiness gate remains closed, followed by safe post-publication sentinel observation.
- TIME-1: measured critical-section duration and audio-service deadline impact against an owner-approved budget.

No target execution, firmware flash, production application link, production G2 integration, storage access, flash write, or audible playback test occurred. The diagnostic is not a flashable release. Hardware execution remains a separate owner-authorization gate.


## 7. FM-1 diagnostic display addition — pending verification

The isolated probe source and compile workflow have been extended to use Dinghy's LCD driver, graphics helper and generated font from the pinned revision `14cda7a85d867d9fce7fdc1359b811866cad360e`. The workflow records SHA-256 values for those display inputs. No Dinghy source is vendored into the Roland repository and no licence file or project licence was changed.

The intended screen readout includes early/closed-gate ALNK0 count, post-publication count, sentinel failures, IRQ-1 pending and entry snapshots, TIMER5 counts, 8-bit/32-bit invalid observations, mask-run information, readiness state and early-IRQ status. LCD calls are made only from main context, with a 250 ms refresh interval; the ISR callbacks do not draw. IRQ-1 is displayed as NOT RUN until explicitly invoked.

The display uses a 240 × 16 pixel drawing canvas to limit the diagnostic image's RAM footprint. Three-value rows show low 24-bit values; single-value rows show full 32-bit values.

**Verification status:** the source and workflow changes are committed, but no Actions run has yet been returned for the new head. The LCD integration is therefore not yet compile/link verified. No target execution or flash is claimed.

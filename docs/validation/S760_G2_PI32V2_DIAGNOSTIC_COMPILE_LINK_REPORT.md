# S-760 G2 PI32v2 isolated diagnostic — compile/link report

**Status:** COMPILE/LINK PASS — STATIC EVIDENCE ONLY. The diagnostic has not been executed on an FM-1.  
**PR:** [#37](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/37), still Draft/open.  
**Exact diagnostic source commit:** `bf0ea5aa8adf142644e33b8ef4b617b726dd49a9`  
**Probe source:** [`firmware/diagnostic/s760_g2_pi32v2_probe.c`](../../firmware/diagnostic/s760_g2_pi32v2_probe.c)  
**Readiness implementation:** [`firmware/common/s760_page_pipeline_ready.c`](../../firmware/common/s760_page_pipeline_ready.c)  
**Workflow:** [S-760 G2 isolated PI32v2 probe compile-link (NO FLASH)](../../.github/workflows/s760-g2-isolated-probe-compile.yml)  
**Workflow runs:** [push run — success](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52867776486) · [pull-request run — success](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52867776486)  
**Artifact:** [s760-g2-isolated-probe-compile-link-no-flash](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52867613875/artifacts/18288503599)

## 1. Reproducible build identity

| Input | Identity |
|---|---|
| PI32v2 toolchain | `pi32v2-23.1.7-2` |
| Toolchain archive SHA-256 | `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257` |
| Dinghy source | `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e` |
| Build target | `-mcpu=ac791n` |
| Link mode | `-nostdlib`, pinned Dinghy `app.ld`, `crt0.S`, `fm1_isr.S`, `fm1_vec.S` |
| Source checkout | `a497454eaf6ca2f9956a918472ed49d00363c4ea` |
| Dirty source status | empty |

The workflow verifies the toolchain archive SHA-256 before extraction and verifies the exact Dinghy Git revision before compiling. It compiles the diagnostic entry and the actual production `s760_page_pipeline_ready.c` implementation into the same isolated ELF.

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

The BSS contains the 4,096-byte two-half diagnostic audio buffer and 68 bytes of state, including the production one-byte readiness gate. The 64-byte `.noinit` region is the Dinghy fatal-crash record. This is the diagnostic image's footprint, not the production S-760 application or G2 runtime RAM budget.

The linker map and symbol report expose the actual static addresses:
- readiness gate: `0x01C09036` (one byte)
- shared byte test object: `0x01C09037`
- aligned shared word test object: `0x01C09044`
- publication sentinel: `0x01C0902C`

The ELF contains `s760_page_pipeline_ready_isr`, `s760_page_pipeline_publish_ready`, `fm1_alnk0_irq`, `fm1_timer5_irq`, and the retained `s760_probe_irq1_mask_window` entry. The IRQ-1 helper now snapshots the 8-bit ALNK0 callback-entry counter with interrupts masked, checks that it did not advance inside the mask window, captures the ALNK0 pending bit, restores interrupts, then waits boundedly for the callback-entry counter to advance. The compiler-generated disassembly is included for review. This proves static compilation/linking and emitted instruction selection only; it does not prove physical bus indivisibility, target interrupt controller ordering, or live nested interrupt behaviour.

## 3. Evidence package and checksums

- Artifact ZIP size: 25,571 bytes.
- GitHub artifact SHA-256: `2ad7ec9341cce1409b17c7b81cd291a61c3daa8c039040817b881c84a56437c6`.
- Independently downloaded artifact ZIP SHA-256: the same value.
- ELF SHA-256: `c3ce4e53827deff7a3b4327891d03fde34da5fb28bfb41e68c22a060f5aa1198`.

The artifact contains the ELF, linker map, section report, full probe object and ELF disassembly, static symbol/address report, undefined-symbol report, toolchain version and archive checksum, pinned Dinghy revision, source commit, clean-tree status and per-file SHA-256 manifest.

## 4. Probe coverage and limitations

**Implemented in the isolated diagnostic:**
- Uses the actual production one-byte readiness gate implementation.
- Holds the gate closed during a bounded startup observation window; early audio callbacks return without reading post-publication state and output silence.
- Publishes a sentinel and test values before the one-shot readiness publication.
- Checks the sentinel after readiness publication.
- Alternates aligned 8-bit and 32-bit shared values in the main loop while the audio ISR samples them.
- Tracks TIMER5 entry while the audio callback is active.
- Retains a callable, bounded IRQ-1 mask-window function. It records the ALNK0 pending state while masked and the audio callback entry delta after restoring interrupts.

**Important limitations:**
- The IRQ-1 mask-window function is retained in the ELF but is not automatically invoked by `app_main`; target test procedure must explicitly invoke it. Its maximum single mask window is 1 ms. A window in which no ALNK0 event becomes pending is inconclusive, not a failure.
- The readiness test uses a sentinel and test objects, not the production queue/cache/directory/workspace. It verifies the readiness helper's observed ordering in this isolated harness, not full production G2 initialization.
- TIMER5-during-audio observations are runtime counters; compile/link does not establish whether nesting occurs.
- No target execution has populated any runtime counters.

## 5. What this closes — and what it does not

**Closed for exact source commit `a497454eaf6ca2f9956a918472ed49d00363c4ea`:**
- The isolated probe compiles with pinned PI32v2 compiler and strict warnings.
- The production readiness-gate C implementation compiles and links into the same image.
- Dinghy startup and ISR wrapper assembly compile.
- The diagnostic image links against the pinned Dinghy linker script.
- The linked ELF has no undefined symbols.
- The linker map, static symbol addresses, section report, object/ELF disassembly and checksums were generated and retained.
- The pull-request diagnostic compile/link workflow passed for this exact source revision; the push diagnostic compile/link workflow also passed for its exact source revision.
- G1 parser and G2 host-contract push and pull-request workflows passed for the same source commit.

**Still open pending separately authorized target execution:**
- IRQ-1: actual ALNK0 deferral and service after `cli` / `csync; sti`, using an explicitly invoked mask-window test that captures a real pending event.
- IRQ-2: actual ALNK0/TIMER5 priority and complete vector-level nesting/entry/exit ordering.
- MEM-1: target-observed aligned 8-bit/32-bit access behaviour and shared-state stress.
- PUB-1: observed early ISR entry while the actual readiness gate remains closed, followed by safe post-publication sentinel observation.
- TIME-1: measured critical-section duration and audio-service deadline impact against an owner-approved budget.

No target execution, firmware flash, production application link, production G2 integration, storage access, flash write, or audible playback test occurred. The diagnostic is not a flashable release. Hardware execution remains a separate owner-authorization gate.

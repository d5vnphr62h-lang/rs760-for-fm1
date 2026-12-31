# S-760 G2 PI32v2 isolated diagnostic — compile/link report

**Status:** COMPILE/LINK PASS — STATIC EVIDENCE ONLY. The diagnostic has not been executed on an FM-1.  
**PR:** [#37](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/37), still Draft/open.  
**Last verified probe source commit:** `92c4c928e69b5588da5e926b445684659c233eda` (the current branch contains a subsequent gate-hardening change pending CI).  
**Probe source:** [`validation/s760_g2_irq_publication_probe.c`](../../validation/s760_g2_irq_publication_probe.c)  
**Workflow:** [S-760 G2 isolated PI32v2 diagnostic link](../../.github/workflows/s760-g2-pi32v2-diagnostic-link.yml)  
**Workflow runs:** [push run — success](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52863226897) · [pull-request run — success](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52863234839)  
**Artifact:** [s760-g2-isolated-pi32v2-diagnostic-link](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52863234839/artifacts/18286298407)

## 1. Reproducible build identity

| Input | Identity |
|---|---|
| PI32v2 toolchain | `pi32v2-23.1.7-2` |
| Toolchain archive SHA-256 | `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257` |
| Dinghy source | `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e` |
| Build target | `-mcpu=ac791n` |
| Link mode | `-nostdlib`, pinned Dinghy `app.ld`, `crt0.S`, `fm1_isr.S`, `fm1_vec.S` |
| Source checkout | `91c7a769286b8b864055b32484e11db558dce300` |

The workflow verifies the toolchain archive SHA-256 before extraction and verifies the exact Dinghy Git revision before compiling. It also retains SHA-256 values for the pinned Dinghy inputs. The build identity in the artifact is `92c4c928e69b5588da5e926b445684659c233eda`; the branch now includes an additional readiness-gate and stress-observation hardening commit, `067e9c91fe58b6ed68247da5203d5f98e3d3fcfc`, whose exact-head workflow is running.

## 2. Link result and memory footprint

The diagnostic-only ELF linked successfully with an empty undefined-symbol report.

| ELF section | Size | Address |
|---|---:|---:|
| `.text` | 2,268 B | `0x02000120` |
| `.ram_text` | 0 B | `0x01C00000` |
| `.data` | 0 B | `0x01C08000` |
| `.bss` | 4,188 B | `0x01C08000` |
| `.pool` | 0 B | `0x01C20000` |
| `.noinit` | 64 B | `0x01C7C000` |

The 4,188-byte BSS includes the 4,096-byte two-half diagnostic audio buffer and 92 bytes of probe state. The 64-byte `.noinit` region is the Dinghy fatal-crash record. This is the diagnostic image's footprint, not the production S-760 application or G2 runtime RAM budget.

The linker map places the aligned 32-bit shared test word at `0x01C08004`; the byte test object is separately byte-addressed. The disassembly shows the tested aligned 32-bit load/store lowered to single target load/store instructions and the byte load/store lowered to byte-width instructions. The bounded main-loop stress alternates two legal signatures for an aligned byte and word while both interrupt handlers sample them and count any invalid values; the reverse direction also snapshots ISR-written values. The overlap counters are explicitly named as C-body overlap observations: they are set/read inside the C handlers and can miss a preemption during the assembly wrapper's entry/exit prologue or epilogue. A positive counter is evidence of C-handler overlap; zero is not proof that no vector-level nesting occurred. Static compiler lowering does **not** prove physical bus indivisibility, controller ordering, or runtime behaviour under nested interrupts.

## 3. Evidence package and checksums

- Artifact ZIP size: 18,161 bytes.
- GitHub artifact SHA-256: `26c550a44fa4b03d98eb52f5ff8fb92b07eb9fe1f214d0513df8a4421d0eb41e`.
- Independently downloaded artifact ZIP SHA-256: the same value.
- ELF SHA-256: `ada8d178fa33dd581a743d7eba0b87dacfa5c3b8f05b503a9e1d3e7f5c41cac7`.

The artifact contains the ELF, linker map, linked section table, symbol sizes, full linked disassembly, undefined-symbol report, toolchain version and archive checksum, pinned Dinghy revision and source checksums, exact source commit, link command and per-file artifact checksums.

## 4. What this closes — and what it does not

**Closed for this exact source revision:**
- The isolated probe C source compiles with the pinned PI32v2 compiler and strict warnings.
- Dinghy startup and ISR wrapper assembly compile.
- The diagnostic image links against the pinned Dinghy linker script.
- The linked ELF has no undefined symbols.
- The linker map, section report, symbol report and disassembly were generated and retained.
- Both push and pull-request diagnostic workflow runs passed for exact probe source commit `92c4c928e69b5588da5e926b445684659c233eda`. The G1 parser and G2 host-contract push and pull-request runs also passed for that same commit.

**Still open pending separately authorized target execution:**
- IRQ-1: actual ALNK0 deferral and service after `cli` / `csync; sti`.
- IRQ-2: actual ALNK0/TIMER5 priority and complete vector-level nesting/entry/exit ordering. The current C-body overlap counters do not cover the full assembly wrapper window.
- MEM-1: target-observed aligned 8-bit/32-bit access behaviour and shared-state stress.
- PUB-1: observed early ALNK0 entry while the readiness gate remains closed.
- TIME-1: measured critical-section duration and audio-service deadline impact.

No target execution, firmware flash, production application link, production G2 integration, storage access, flash write, or audible playback test occurred. The diagnostic source deliberately starts the audio peripheral and enables the two interrupt sources if it is ever executed. It keeps the readiness gate closed for one nominal audio-half interval, masks interrupts for a bounded interval, induces bounded ALNK0/TIMER5 overlap windows, and runs a finite byte/word stress loop. In the latest source hardening, early ALNK0 events are acknowledged and the free audio half is serviced without touching the post-readiness diagnostic state; early TIMER5 entries acknowledge the timer and return. The pre-unmask ALNK peripheral pending register is captured separately from the post-unmask handler-entry count. Memory-stress invalid-value counters are split by ISR to avoid nested writers corrupting the diagnostic counters. Therefore the ELF must not be flashed or run until a separate hardware-test authorization, controlled test setup and rollback plan are in place.

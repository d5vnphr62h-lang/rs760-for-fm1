# S-760 G2 PI32v2 interrupt, access and readiness probe plan

**Status:** DESIGN / TEST PLAN + ISOLATED DIAGNOSTIC SOURCE COMMITTED — compile/link passed; target execution remains unauthorized and unperformed.  
**Project:** `rs760-for-fm1`  
**PR:** [#37](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/37), Draft/open  
**Product-code baseline:** `f25c43a47ca2cd68dcbd7e212b3f0057fa5de1d9`  
**Pinned Dinghy:** `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`  
**Pinned PI32v2 toolchain:** `pi32v2-23.1.7-2`

This plan defines a minimal, isolated target probe for the assumptions blocking G2 integration. It does not change the production ISR, connect the page-request queue, enable page playback, select a physical storage address, or authorize a firmware flash.

## Pinned HAL facts used by this plan

The following source files were fetched directly from Dinghy revision `14cda7a85d867d9fce7fdc1359b811866cad360e`:

| File | Blob SHA | Probe-relevant fact |
|---|---|---|
| `firmware/hal/fm1_irq.h` | `f76f3f6a94ca34804dd809cab8cf07fff96ee12e` | ALNK0 vector 11, TIMER5 vector 63; `fm1_irq_off()` emits `cli`; `fm1_irq_on()` emits `csync; sti` |
| `firmware/hal/fm1_isr.S` | `7bf35833e90f8f2429e614eedfc2348b914f5def` | Both wrappers save state, call the C body, restore state, execute `csync`, then `rti`; the wrapper contains no explicit `sti` |
| `firmware/hal/fm1_audio.h` | `02e2cc32dd1cd9f00aad1e92fc87cb45771bc40a` | ALNK0 uses a double-buffered DMA audio path; the free-half/ack sequence is peripheral-specific |
| `firmware/hal/fm1_timer.h` | `c20e10fee980481b6292782e755f95ddcee40e10` | TIMER5 is a 10 kHz system tick and its handler must acknowledge the source |
| `firmware/hal/fm1_time.h` | `d62920d5a72ed30e4876ea39af87db0a86ce98aa` | TIMER4 is a free-running 24 MHz counter with no interrupt; unsigned counter differences are the intended timing method |
| `firmware/src/platform.c` | `dbd8b685ab01dc92ef6571293851ec9c42795677` | Audio half size is 256 stereo frames; ALNK0 is configured with priority argument 3, TIMER5 with argument 4; source comment says TIMER5 nests during audio rendering; global IRQ enable precedes `app_main()` |

At 44.1 kHz, one 256-frame half is approximately 5.805 ms. TIMER5's 10 kHz interrupt is a system service source, not a suitable probe stopwatch. Use TIMER4 snapshots for elapsed-time measurements. The pinned platform source comment explicitly says TIMER5 outranks and nests during audio rendering; the handler sets/uses `in_audio`, acknowledges TIMER5, samples TIMER4, advances the millisecond accumulator from elapsed TIMER4 ticks, and maintains a separate modulo-10 subcounter for USB/UART scheduling. Thus a delayed TIMER5 invocation can catch up elapsed milliseconds but may still perturb scan and USB/UART cadence. The priority/nesting comment is source intent, not a substitute for target observation.

The Dinghy ISR wrapper contains no explicit `sti`, while the platform source explicitly describes TIMER5 as nesting during audio rendering. Do not resolve that apparent tension by inference: verify the controller's entry-gate semantics and observe actual entry/exit ordering. The priority arguments and source comment express intended behaviour, not measured behaviour. IRQ-2 must remain INCONCLUSIVE if the required source overlap was not achieved.


## 1. Questions the probe must answer

Keep these claims separate; passing one does not imply the others.

| ID | Question | Required evidence |
|---|---|---|
| IRQ-1 | Does the Dinghy `cli` critical section prevent ALNK0 from entering while the section is active? | Target event/count evidence showing an ALNK0 event is pending during a bounded mask window and is serviced only after the matching restore |
| IRQ-2 | What happens when TIMER5 becomes pending while ALNK0 is active, and vice versa? | Target-observed entry/exit ordering, with the configured priorities and the exact ISR wrapper recorded |
| MEM-1 | Are aligned 8-bit and 32-bit shared loads/stores indivisible for the actual memory region and execution topology? | Target stress results plus emitted assembly for the exact pinned compiler; no inference from host tests |
| PUB-1 | Can the ALNK0 ISR run after global IRQ enable but before `app_main()` finishes initialization without touching any G2 object? | Early-IRQ count, closed-gate access counters and assembly/control-flow review proving the gate test precedes every G2 pointer/object access |
| TIME-1 | What is the maximum duration of the relevant IRQ-masked section, and what is its impact on the audio service deadline? | Target cycle/timer measurements under representative and worst-case bounded operations |

The Dinghy source audit establishes startup order and configured priority arguments only: ALNK0 is passed priority argument 3, TIMER5 argument 4, and global IRQ enable occurs before `app_main()`. The HAL exposes `cli` and `csync; sti`. These source facts do not close any row above. The pinned platform sequence calls `fm1_audio_init()` (which attaches ALNK0 and enables the audio peripheral) before `fm1_irq_enable_all()`, then calls `app_main()`. This creates a real startup interval in which an ALNK0 event may become pending before global delivery is enabled; PUB-1 must demonstrate whether an early handler entry actually occurs before app initialization completes.

## 2. Probe isolation and safety boundary

- Put the probe in a dedicated diagnostic-only target entry/build, not in the production page pipeline or PCM renderer.
- Do not call G2 queue/cache/consumer APIs from either probe ISR.
- Do not use real storage, mutate flash, alter boot metadata, or write persistent sample data.
- Keep audio output muted or disconnected during physical execution; no speaker/listening test is needed for these interrupt measurements.
- Use only bounded loops and fixed-size static state. Use TIMER4 (not TIMER5) for elapsed-time measurement. No allocation, storage access, logging I/O or unbounded waits in an ISR.
- Record the exact source SHA, Dinghy SHA, toolchain archive SHA-256, linker command, ELF SHA-256 and artifact SHA-256.
- The first deliverable is compile/link plus disassembly only. Target execution is a separate stage and requires explicit hardware-test authorization and an approved rollback path.
- A compile-only success must be labelled compile evidence, never runtime proof.

## 3. IRQ-1 — CLI masking of ALNK0

### Method

1. Add a diagnostic counter at the first instruction-level-safe point in the ALNK0 probe handler.
2. In main context, snapshot the ALNK0 count and TIMER4, enter the exact Dinghy `fm1_irq_off()` helper, and hold the mask only for a preselected bounded interval measured with the free-running TIMER4 counter.
3. Ensure at least one ALNK0 source event becomes pending during that interval. The test must prove this independently; merely observing no handler entry during a short interval is inconclusive.
4. Restore with the exact paired `fm1_irq_on()` helper.
5. Record whether ALNK0 is serviced after restore, how many source events were observed/acknowledged, and whether the peripheral reports a single pending bit or a count/FIFO of events.
6. Repeat over a bounded sweep of mask lengths that stays within an explicitly approved diagnostic deadline.

### Pass criteria

- No ALNK0 handler entry is observed inside the masked interval.
- A deliberately pending ALNK0 event is serviced after restore, according to the peripheral's documented pending semantics.
- No event loss, stuck interrupt, duplicate acknowledgement or audio-buffer overrun occurs.
- The measured maximum interval is below the separately approved audio deadline budget.

If ALNK0 events coalesce into one pending bit, the result proves deferred delivery, not lossless event counting. Record that distinction.

## 4. IRQ-2 — ALNK0/TIMER5 priority and nesting

The source configures ALNK0 with argument 3 and TIMER5 with argument 4, and contains a comment that TIMER5 outranks the audio ISR. Do not infer the actual hardware priority ordering or nesting behaviour from those arguments alone.

### Method

- Instrument entry and exit of both diagnostic handlers with separate counters and a low-overhead trace marker.
- Arrange for TIMER5 to become pending during a bounded ALNK0 handler interval, then reverse the experiment where the hardware/peripheral setup permits. Because the Dinghy wrapper contains no explicit `sti`, do not expect nested entry without first confirming the controller's entry-gate semantics. Avoid using TIMER5 as a measurement clock: it is the 10 kHz system tick, and a delayed/coalesced tick can perturb platform timing.
- Record raw ICFG snapshots where safely available, actual handler nesting order, and whether the second handler runs only after the first returns.
- Keep each handler short and deterministic. Do not use a long busy-wait to force nesting.
- Compare the observation against the exact Dinghy ISR assembly wrapper and pinned hardware documentation.

### Pass criteria

- Observed ordering is repeatable and matches the documented target controller semantics.
- If nesting does not occur, record that fact; do not assume the numeric priority arguments provide preemption while global interrupts remain masked.
- No production assumption about nesting may be made until the actual wrapper and target behaviour agree.

## 5. MEM-1 — aligned byte/word shared-access stress

### Test objects

Use isolated, naturally aligned, `volatile` diagnostic objects in the same RAM class intended for G2 shared state:

- one 8-bit value alternating between two distinct patterns;
- one 32-bit value alternating between two distinct patterns;
- separate ISR sample counters and invalid-pattern counters.

The main context performs only single aligned stores. The ISR performs only single aligned loads and checks that every observed value is one of the two published patterns. Inspect the final assembly to ensure the compiler did not combine, split or remove the accesses.

### Interpretation

- Any third/torn value is a failure.
- No invalid value across a finite run is supporting empirical evidence only; it is not a universal proof for every memory region, alignment, bus master or chip revision.
- Repeat on the actual memory region used by the eventual G2 objects.
- Keep read-modify-write tests separate: a single aligned load/store test does not prove `++`, compare-and-swap, pin-count updates or compound state transitions are atomic.
- If the G2 pin counter or overflow diagnostic remains concurrently shared, either establish the exact target atomicity contract or redesign its access (for example, an IRQ-masked diagnostic snapshot where safe). Do not use an unproven diagnostic read to control correctness.

## 6. PUB-1 — readiness before any G2 access

### Required ordering

1. Static readiness gate starts closed.
2. The real ALNK0 entry path may execute before `app_main()`; the first G2-related operation must be the readiness test.
3. If closed, the handler returns without reading or writing any queue, cache, directory, workspace or G2 pointer.
4. Main context initializes all intended instances and completes directory validation.
5. Main context publishes readiness exactly once as its final initialization step.
6. Only later ALNK0 entries may touch the initialized instances.
7. No reset/reinitialization is allowed while the ISR can observe the instances.

### Probe instrumentation

Use a separate diagnostic readiness gate and probe-owned sentinel state. Count:
- ALNK0 entries while readiness is closed;
- any attempted access after a closed-gate branch;
- ALNK0 entries after publication;
- accesses after publication.

Inspect disassembly/control flow to prove the closed-gate branch dominates every probe-object dereference. The runtime counter alone cannot prove absence of an uninstrumented access.

### Pass criteria

- At least one pre-publication ALNK0 entry is observed, or the test explicitly reports that the early-entry condition was not stimulated and remains inconclusive.
- No probe-object access occurs before publication.
- Post-publication accesses see fully initialized sentinel values.
- No second publication or runtime reinitialization path exists.

Do not claim PUB-1 passed if the test never demonstrates that the ISR actually ran while the gate was closed.

## 7. TIME-1 — critical-section duration and audio impact

Measure separately:
- shortest and longest observed duration for each actual G2 critical-section shape;
- maximum duration under the highest allowed main-loop load;
- ALNK0 pending-to-entry latency;
- audio buffer/half-buffer service margin and any overrun/underrun flags.

Report raw timer ticks, clock assumptions, conversion method, sample rate, buffer geometry and test repetition count. A host wall-clock measurement is not a substitute. The diagnostic must not use a timing loop that is longer or less bounded than the production critical section being evaluated.

No numeric acceptance threshold is invented here. The owner must approve the audio deadline and guard margin before interpreting TIME-1 as PASS.

## 8. Required artifacts and review package

The probe package must include:

1. Exact source commit and dirty-tree status.
2. Exact pinned Dinghy source revision and relevant file blob SHAs.
3. Exact PI32v2 toolchain archive SHA-256 and compiler/assembler version output.
4. Compile and link logs; full ELF and linker map.
5. Disassembly for the probe handlers, critical-section helpers, readiness gate and all shared accesses.
6. Undefined-symbol report and any compiler runtime helper inventory.
7. ELF section sizes and actual static instance addresses/sizes; do not substitute a sum of `sizeof` values for the linker map.
8. Raw target measurements and test configuration.
9. Explicit PASS / FAIL / INCONCLUSIVE status per ID IRQ-1 through TIME-1.
10. Independent SHA-256 verification of every downloaded artifact before comparing or accepting it.

## 9. Decision table

| Result | Permitted next step |
|---|---|
| Compile/link only | Review generated code and package completeness; no target claim |
| IRQ-1 passes, other rows open | Record CLI/ALNK0 observation only; G2 remains disconnected |
| MEM-1 empirical stress passes | Record bounded empirical evidence; retain architecture-level atomicity caveat unless authoritative guarantees are found |
| PUB-1 passes with real early ISR entry | Close only the tested readiness ordering case |
| TIME-1 passes against an owner-approved budget | Close only the measured critical-section timing case |
| All rows pass and reviewed | Prepare a separate G2 integration proposal; this does not authorize implementation, merge or flash |

## 10. Explicit non-goals

This plan does not:
- implement or connect the G2 queue/cache/consumer to ALNK0;
- select an atomic builtin or memory barrier instruction;
- assume that `CSYNC` is a general memory fence;
- assume RTICX behaviour is equivalent to Dinghy behaviour;
- infer silicon guarantees from a finite stress test;
- choose the final audio deadline or acceptable jitter;
- create a physical storage adapter or select a flash region;
- authorize firmware flashing, merge, or physical storage mutation.

**Conclusion:** the immediate engineering deliverable is a non-flashing diagnostic target package with inspectable source, ELF, linker map and disassembly. Runtime claims remain blocked until the separately authorized physical target measurements are captured and independently reviewed.



## 11. Isolated diagnostic implementation and compile/link evidence

The selected implementation is the dedicated probe entry:

- `firmware/diagnostic/s760_g2_pi32v2_probe.c`
- `firmware/common/s760_page_pipeline_ready.c` (the actual production readiness helper)
- `.github/workflows/s760-g2-isolated-probe-compile.yml`
- [Compile/link evidence report](S760_G2_PI32V2_DIAGNOSTIC_COMPILE_LINK_REPORT.md)

The last functional diagnostic-source change is `b798707575542b133797623c213cf2fda398d622`. Exact PR HEAD `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b` was subsequently compiled by the pull-request workflow.

The diagnostic uses the production readiness gate and a probe-owned sentinel. It is a standalone entry point and does not include Dinghy `platform.c`, production page queue/cache/directory/workspace, storage, OTA or persistent flash operations. Early audio callbacks output silence and return without touching post-publication sentinel/shared test state. The retained IRQ-1 helper is callable but not automatically invoked by `app_main`; target test procedure must explicitly invoke it.

The pinned PI32v2 toolchain and Dinghy revision were verified. Exact-head diagnostic compile/link, G1 parser and G2 host-contract push and pull-request workflows passed. The linked ELF has no undefined symbols. The linker map, static addresses and object/ELF disassembly are in artifact [18288558315](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202395/artifacts/18288558315).

- Artifact ZIP size: 25,836 bytes.
- GitHub artifact SHA-256: `35ad6da37d97644e43d29e7ced19334d5a5d7e1366553f72c2cf29ce59f82a39`.
- Independently downloaded artifact ZIP SHA-256: the same value.
- ELF SHA-256: `4c63f2e30ddbfe60dfdee229a3140828e3f2a222522e415e10dc5f7dc1b08987`.
- ELF sections: `.text` 2,420 bytes; `.bss` 4,176 bytes; `.noinit` 64 bytes.
- Static readiness gate address: `0x01C0903A`; shared byte: `0x01C0903B`; aligned shared word: `0x01C09048`; publication sentinel: `0x01C09030`.

These are compile/link and static disassembly results only. They do not prove any runtime counter, actual interrupt deferral, nesting, target memory atomicity or measured timing.

## 12. Diagnostic review notes and runtime gate

The IRQ-1 mask helper is retained in the ELF but is not called by `app_main`. If separately authorized and invoked, it snapshots the ALNK0 C-handler entry counter immediately before the `cli` boundary, samples the pending bit after masking but before the bounded wait, and samples it again during the mask window. It requires a fresh pending transition from clear to set while interrupts remain masked. It then checks that the entry count did not change across the pre-CLI baseline and masked interval, restores interrupts, and waits up to 1 ms for a subsequent C-handler entry. A callback in the narrow snapshot-to-CLI interval conservatively fails the no-entry-during-mask condition. A window without a fresh pending transition is INCONCLUSIVE. The 1 ms cap is a probe safety bound, not an approved audio deadline.

The readiness test uses a sentinel and isolated shared test objects, not production G2 queue/cache/directory/workspace instances. It therefore cannot close full G2 readiness correctness. The TIMER5 overlap counter covers the C-handler body and can miss preemption in assembly-wrapper entry/exit windows. Finite byte/word stress counters have not been collected; single-instruction load/store emission does not prove physical bus indivisibility.

The diagnostic is not a flashable release. No target execution, firmware flash, storage access, flash write or audible playback test has occurred. Hardware execution still requires explicit owner authorization, an approved audio deadline, muted/disconnected audio output, an approved rollback path and a defined method to retrieve the diagnostic counters.


## 13. FM-1 display readout — implementation added, build pending

The isolated probe source now includes the display path from the same pinned Dinghy revision used for the IRQ HAL:

- `firmware/hal/fm1_lcd_hw.h`
- `firmware/src/lcd.c`
- `firmware/src/gfx.c`
- `firmware/gen/felucca_font.h`

The CI workflow fetches the exact Dinghy commit and records SHA-256 values for these four inputs. They are not copied into the Roland repository. The diagnostic uses a 240 × 16 pixel canvas, keeps all drawing in main context, and refreshes the screen at 250 ms intervals. No LCD call is made from ALNK0 or TIMER5. The probe initializes the display before enabling those interrupts.

The screen is intended to show closed-gate/early ALNK0 entries, post-publication entries, sentinel errors, IRQ-1 pending and entry snapshots, TIMER5 totals/overlap, invalid 8-bit/32-bit observations, mask-run count and duration, readiness state, and whether an early IRQ was observed. IRQ-1 is explicitly shown as NOT RUN until the callable test is invoked. Three-value rows display the low 24 bits of each value; single-value rows display all 32 bits.

**Compile/link evidence:** exact-head workflow [#52961845342](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52961845342) passed on source commit `c0d94bb20d29944d2e2750fb472ae63216048940`. The artifact [18329345232](https://api.github.com/repos/d5vnphr62h-lang/rs760-for-fm1/actions/artifacts/18329345232) was independently downloaded; ZIP SHA-256 is `713a077aa7f1da861ad65c64f180fcf8f0c3a19f4fd90436283220b3df864a1e`, ELF SHA-256 is `e4492e5a365b505f6a9b68c65888fbfbcea94e16021b3517321b7cceeedee59b`, and all 13 embedded manifest entries passed independent verification. The linked ELF has no undefined symbols. See the diagnostic compile/link report for exact section sizes and per-input Dinghy hashes.

This closes compile/link verification of the display-equipped isolated diagnostic only. It does not change G2 runtime acceptance. The probe has not been executed on the FM-1, IRQ-1 remains NOT RUN, and no flash is authorized or claimed.

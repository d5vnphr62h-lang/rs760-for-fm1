# S-760 sample-bank lifecycle

Status: implemented as a host-tested lifecycle module and PI32v2 compile probe.
Not yet wired into the live application audio callback. No physical FM-1 or
flash-read validation is claimed.

## Ownership model

`s760_sample_bank_t` owns nine aligned payload buffers and nine parsed sample
descriptors. Eight buffers can be resident in the runtime's eight sample slots;
one spare buffer is used for staging. The buffer index map is maintained by
`slot_buffer[8]` and `staging_buffer`.

A published descriptor points into its own bank buffer. Once published, both
the descriptor and its PCM bytes remain immutable while the runtime may hold
voice references. Replacing a slot does not copy PCM bytes: the new descriptor
is published by pointer under the runtime's IRQ-exclusion callback. If the
replaced slot was bank-owned, its old buffer becomes the next staging buffer.
If the old slot was externally owned, the manager selects another free buffer
on the next stage operation.

## Load and publish sequence

1. The main loop confirms audio DMA is stopped. This is stricter than checking
   that the voice count is zero: Dinghy flash reads mask interrupts in batches
   of up to 256 bytes, so staging while the audio DMA is active is prohibited.
2. `s760_fm1_slot_load_payload()` reads the Dinghy 12-byte outer record header,
   checks S-760 store magic and payload bounds, then calls `slot_load()` to
   perform the actual payload read and CRC32 validation.
3. `s760_sample_bank_stage()` loads into a spare buffer and parses the S7PG
   v1 header. A malformed record or page never becomes visible to the runtime.
4. `s760_sample_bank_publish()` asks the runtime to enter a short IRQ-masked
   section. Publication is refused unless the audio command queue is empty,
   the panic latch is clear, and the last ISR snapshot shows no active voice
   referencing the target slot.
5. The runtime pointer is swapped while the audio ISR is excluded. No PCM copy,
   flash operation, CRC, or parsing occurs in this critical section.

The runtime queue has one main-loop producer. The bank publication call must
run synchronously on that same main-loop call stack; do not add another
producer or invoke it from an ISR.

## Memory estimate

The PI32v2 compile-only pool probe reports 149,032 bytes for the bank plus
runtime objects. Dinghy's existing POOL baseline is 30,720 bytes. The projected
combined reservation is therefore 179,752 bytes of the 344,064-byte POOL
region (about 52.2%), leaving 164,312 bytes.

This is a budget estimate from separate compile/link evidence, not a final
integrated application ELF measurement. The live app does not yet allocate or
initialize the bank/runtime objects.

## Verification

- Host C99 lifecycle tests: pass.
- Host AddressSanitizer and UndefinedBehaviorSanitizer run: pass.
- PI32v2 sample-bank object compile: pass.
- PI32v2 Dinghy slot-loader adapter compile against pinned Dinghy 0.6.1:
  pass.
- PI32v2 bank/runtime pool reservation probe: 149,032 bytes.
- No sample was read from physical flash and no hardware audio test was run.

## Remaining integration gates

- Define a real app-level audio stop/restart lifecycle and prove it is safe
  around sample import.
- **Startup-order blocker confirmed:** pinned Dinghy 0.6.1 calls
  `fm1_audio_init()`, starts TIMER5, then calls `fm1_irq_enable_all()`, and
  only afterwards enters `app_main()`. Therefore runtime initialization in
  `app_main()` is too late; the ALNK0 ISR can run first. A fork-specific
  pre-IRQ initialization hook is required before runtime integration.
- Place the bank and runtime in the actual linker POOL section and rerun the
  complete app ELF memory audit. The current 148,520-byte figure is a
  compile-only reservation probe, not proof that the live app includes it.
- Add a bounded load/progress/error UI and test interrupted/corrupt slot cases
  against real Dinghy flash only after explicit hardware validation.
- Integrate the runtime into `app_audio()` only after ISR timing, stack use,
  buffer ownership and real-device audio continuity are measured.


## Pre-IRQ hook and DMA lifecycle audit — 26 Dec 2026

The pinned Dinghy startup order is now checked against the exact source:
`fm1_audio_init()`, `usb_start()`, `fm1_timer5_start()`, then
`fm1_irq_enable_all()`, followed by `app_main()`. Because
`fm1_audio_init()` attaches ALNK0 and starts the audio peripheral before
global IRQ enable, the interval immediately before `fm1_irq_enable_all()`
is the only straightforward application-owned pre-IRQ initialization point.

The repository now carries a minimal, reviewable patch at
`firmware/fm1/patches/dinghy-0.6.1-pre-irq-init.patch`. It adds
`S760_PRE_IRQ_INIT()` exactly once directly before global IRQ enable. The
PI32v2 workflow applies this patch to a temporary checkout of the exact pinned
Dinghy source. The S-760 app now supplies the hook implementation. Before global IRQ enable it
calls `s760_audio_runtime_init()` with the pinned 44.1 kHz output rate and
eight null sample slots. The workflow compiles and links the real runtime,
queue and PCM sources into the application ELF. The upstream source is not
changed in the repository and is not vendored.

This initializes runtime ownership only. The audio callback remains silent;
no sample bank is allocated, no flash is accessed, and no playback is enabled.

### DMA stop/restart finding

Pinned `fm1_audio_stop()` only clears `FM1_ALNK_CON0` bit `0x800` (DMA enable).
There is no matching resume helper. `fm1_audio_init()` reconfigures the codec,
ALNK0 registers, DMA address/length and interrupt attachment; it is not a
documented lightweight resume operation. The audio ISR also maintains the
`in_audio` state and acknowledges half-buffer events. Therefore a future
import lifecycle must not treat `fm1_audio_stop()` as a complete stop/restart
contract.

Before enabling staging in the app, a dedicated lifecycle must:
- exclude the ALNK0 ISR while stopping DMA and changing ownership;
- establish that DMA is actually quiescent before any flash read;
- define whether restart re-runs full `fm1_audio_init()` or uses a separately
  verified register-level resume sequence;
- clear/ack stale pending half-buffer state and ensure both halves are valid
  before IRQ delivery resumes;
- restore IRQ state without accidentally enabling unrelated interrupt sources;
- verify repeated stop/start and interrupted import on physical hardware.

Until those gates are met, `s760_sample_bank_stage()` remains host-tested and
target-compiled infrastructure only. It must not be called from the live app.

### Exact-head CI result for the pre-IRQ hook probe

At branch HEAD `2b82f9f12e8c1475e51358569d7607daf242242f`, the corrected PI32v2
compile workflow passed: [run 51946863871](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51946863871).
The host suite, deterministic benchmark and ASan/UBSan also passed:
[run 51946863961](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51946863961).
The first failed attempt at parent `ff69f64ba295da23355587f275dedeb55af2df64`
was caused by the generated unity wrapper missing its `<stdint.h>` include;
that wrapper include was added and the rerun passed.

The next workflow hardening adds a source-order assertion over the exact
pinned platform source: audio init, TIMER5 start, S-760 pre-IRQ hook, global
IRQ enable, then `app_main()`. This is a compile-time/source-order gate only;
it does not execute the hook or prove DMA quiescence on hardware.

### HAL stop/restart contract guard

The PI32v2 workflow now also checks the pinned `firmware/hal/fm1_audio.h`
implementation before compiling the hook probe. It asserts that
`fm1_audio_stop()` only clears ALNK0 DMA-enable bit `0x800`, that no
`fm1_audio_resume()` helper exists, and that `fm1_audio_init()` resets
ALNK0/CON2 state, reattaches the interrupt wrapper, and re-enables DMA.
If these pinned HAL semantics change, CI stops and requires a fresh lifecycle
audit rather than silently accepting the old assumptions.

This guard does not establish a DMA-idle handshake or prove codec restart
behavior. `fm1_irq_off()`/`fm1_irq_on()` are global CPU interrupt controls;
the latter executes `csync; sti` and does not restore an arbitrary prior ICFG
state. A production quiesce/restart adapter therefore still needs an explicit
single-core critical-section contract and a hardware-verified idle condition.


## Actual pre-IRQ runtime bootstrap — 26 Dec 2026

The former no-op hook marker has been replaced by a real call to
`s760_audio_runtime_init()` from the fork-specific hook inserted by the
tracked Dinghy patch immediately before `fm1_irq_enable_all()`. The app owns one static runtime object and an
eight-entry slot descriptor array initialized to null. The sample rate is
checked at compile time against the pinned Dinghy `FS=44100u` definition.

The target unity translation unit now includes the real
`s760_audio_cmd.c`, `s760_pcm.c` and `s760_audio_runtime.c` sources. The
full application ELF link therefore retains the runtime initialization path
rather than merely compiling a no-op hook. Initialization occurs after
`fm1_audio_init()` has set up DMA but while global CPU interrupts are still
disabled. It does not stop or restart DMA and does not touch flash.

`app_audio()` remains deliberately silent and does not call
`s760_audio_runtime_render()`. This change proves only target compile/link
integration and static startup ordering. It is not proof of runtime execution,
audio continuity, ISR timing, sample playback, or hardware safety. Sample-bank
staging remains disabled until a DMA-idle handshake and physical lifecycle
validation exist.


### Exact-head verification — 26 Dec 2026

At commit `48629153b9d0e8873c4cd179c6868007915015f0`, the PI32v2 workflow
applied the tracked patch to the pinned Dinghy 0.6.1 checkout, compiled the
real app/runtime unity translation unit, and linked the application ELF:
[run 51948599955](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51948599955)
SUCCESS. The app ELF audit reports RAM 17,828 / 98,304 B, POOL 30,720 /
344,064 B and RAMTEXT 2,948 / 24,576 B. No undefined symbols remained.

The host suite passed on the same runtime code at parent commit
`29962bfbde93ff1f6f4affc76a138d981b1e5cf6`:
[run 51948466773](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51948466773)
SUCCESS. The final follow-up commits only refined the platform patch and
workflow wrapper; they did not change host-tested runtime/app C code.

These remain compile/link and host-test results, not physical FM-1 execution.


## ISR pitch-step precomputation — 26 Dec 2026

The 256-frame Dinghy ALNK0 callback has a 5.805 ms block interval at 44.1 kHz.
A source audit found that the previous runtime dispatched Note On inside the
audio ISR by calling `s760_pcm_note_on_owned()`, which computed pitch step
using two 64-iteration restoring 64/32 division loops. This expensive,
input-dependent calculation is now performed by the single main-loop producer
when it enqueues Key On or MIDI Note On. The queue record carries the validated
Q32.32 step; the ISR dispatch uses `s760_pcm_note_on_owned_step()` and does
not call the pitch calculator.

The queue record is larger as a result. The PI32v2 pool audit was rerun against the larger record and the updated
memory figures are recorded in the exact-head verification section below. This change
does not establish total render WCET: the active-voice sample loop, interpolation,
envelope scaling, mixing and platform post-processing still require target
cycle measurements or a conservative instruction-level budget, followed by
physical FM-1 validation.


### Exact-head ISR-precomputation verification — 26 Dec 2026

At commit `c7edf5547643b1b72f6e874dbd68e5e81072c176`, host tests and PI32v2
compile/link both passed:
- Host, benchmark and sanitizers: [run 51952321213](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51952321213) SUCCESS.
- PI32v2 compile, app ELF link, target symbol and memory audits:
  [run 51952315851](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51952315851) SUCCESS.

The runtime command queue grows by 512 bytes because each 8-byte command
record now carries a Q32.32 pitch step. The app ELF RAM audit is
18,340 / 98,304 B (up from 17,828 B); POOL remains 30,720 / 344,064 B.
The separate bank+runtime pool reservation is 149,032 B, giving a projected
combined POOL use of 179,752 / 344,064 B (52.2%) and 164,312 B free.

The host benchmark's four-voice maximum case reports 0.022 ms maximum per
256-frame block on the CI host. This is a host-only regression indicator and
must not be extrapolated to PI32v2 timing. The 5.805 ms hardware block interval
still needs target cycle instrumentation and physical FM-1 validation.


## Bounded ISR command dispatch — 26 Dec 2026

The runtime now processes at most
`S760_AUDIO_RUNTIME_MAX_COMMANDS_PER_BLOCK = 16` queued commands per
256-frame audio block. Remaining commands stay in the SPSC queue for the next
block. A release-overflow panic is consumed only after the queue has drained,
so it remains ordered after all older queued commands and cannot be undone by
a later command from that same backlog. Host regression coverage verifies the
16-command limit and backlog drain over the following block.

This bounds command-dispatch count, not total ISR execution time. PCM rendering
still processes up to four voices across 256 frames, and the platform then
performs its own gain, USB-audio tap and output conversion. PI32v2 instruction
inspection and eventual physical timing measurement remain necessary.


### Exact-head bounded-ISR verification — 26 Dec 2026

At commit `d4bf0c451b06074ae5a4c6f4bdf49fe014254739`, the bounded command
drain and backlog regression passed on host, including ASan/UBSan and the
four-voice 256-frame benchmark:
[run 51952693358](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51952693358)
SUCCESS. The PI32v2 target compile, app ELF link, undefined-symbol check and
memory audit passed:
[run 51952700449](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51952700449)
SUCCESS.

The target disassembly confirms that `s760_audio_runtime_render()` dispatches
through `s760_pcm_note_on_owned_step()`, and its command loop stops after
16 records per block. The release-overflow panic is checked only once the
queue indices match. The PCM renderer has no external 64-bit divide/modulo
helper calls in the inspected target disassembly. This is static code evidence,
not a cycle count or proof that the ISR fits within 5.805 ms on hardware.

The CI-host four-voice benchmark reports a maximum of 0.023 ms per 256-frame
block; it is not representative of PI32v2 timing.

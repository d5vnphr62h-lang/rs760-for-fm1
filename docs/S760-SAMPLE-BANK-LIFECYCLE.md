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

The PI32v2 compile-only pool probe reports 148,520 bytes for the bank plus
runtime objects. Dinghy's existing POOL baseline is 30,720 bytes. The projected
combined reservation is therefore 179,240 bytes of the 344,064-byte POOL
region (about 52.1%), leaving 164,824 bytes.

This is a budget estimate from separate compile/link evidence, not a final
integrated application ELF measurement. The live app does not yet allocate or
initialize the bank/runtime objects.

## Verification

- Host C99 lifecycle tests: pass.
- Host AddressSanitizer and UndefinedBehaviorSanitizer run: pass.
- PI32v2 sample-bank object compile: pass.
- PI32v2 Dinghy slot-loader adapter compile against pinned Dinghy 0.6.1:
  pass.
- PI32v2 bank/runtime pool reservation probe: 148,520 bytes.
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


# G2 full FM-1 diagnostic integration assessment — 2026-12-31

## Status

**Not flashable.** The current Roland G2 probe is a standalone PI32v2 compile/link target. It is not a complete FM-1 application and does not produce an installable `.fwsc` package.

This assessment is deliberately isolated from PR #37, whose scope remains the paged-request contract and evidence. No firmware, package, storage map, or physical device has been changed.

## Exact inputs inspected

- Roland source branch: `docs/s760-page-request-pipeline-contract-2026-12-28`
- Roland head: `c4fcec7b9bee35f087bec2e3772765fde6e00edd`
- Standalone probe: `firmware/diagnostic/s760_g2_pi32v2_probe.c`
- Readiness helper: `firmware/common/s760_page_pipeline_ready.c`
- Dinghy display/platform source pinned by the compile workflow:
  `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`
- Dinghy build entry: `tools/build.py`
- Package builder: `tools/fm1pkg_make.py`
- Installer reference: `tools/fm1_install.py`

## Confirmed integration blockers

### 1. Duplicate startup and interrupt ownership

The standalone probe defines its own `fm1_cstart()`, `fm1_alnk0_irq()`, and `fm1_timer5_irq()`. Dinghy's `firmware/src/platform.c` already owns all three. Linking both implementations into a normal Dinghy build would create duplicate symbols or require replacing the platform startup path.

The safe integration point is the Dinghy application layer (`app_audio()` and `app_main()` in `firmware/src/dinghy.c`), with narrowly scoped instrumentation added to platform-owned ISR handlers only where needed. Do not link the standalone probe entry point into the full platform.

### 2. Main-loop service contract

Dinghy's `platform.c` calls `app_main()` after enabling interrupts. Its normal platform service loop is reached only after `app_main()` returns, which the app contract says it must not do. The app must call `platform_poll()` frequently. The current probe's infinite loop does not call it.

A full-platform diagnostic app therefore needs to retain regular platform servicing (watchdog, USB, OTA request servicing, MIDI/audio service) while drawing the diagnostic screen. It must not copy the standalone probe's busy-loop unchanged.

### 3. Audio path and output safety

Dinghy owns the ALNK0 buffer and applies master gain, USB-audio tapping and output conversion around `app_audio()`. The standalone probe owns a separate audio buffer and ISR. Integration must use the platform-owned callback and explicitly render silence for the diagnostic run. Do not initialize a second audio engine or second TIMER5 handler.

### 4. Flash/package requirements

The compile/link workflow downloads a pinned PI32v2 LLVM toolchain and pinned Dinghy display sources, but it does not build the complete Dinghy application, update loader, flash image, or `.fwsc` package.

Dinghy's full package builder additionally requires the JieLi AC79 SDK inputs (including `uboot.boot`, `cfg_tool.bin`, and `cfg/eq_cfg_hw.bin`). The packager creates the FM-1 flash image and update package. A valid package build must pin and verify the SDK revision and the SHA-256 of each required SDK input, then run Dinghy's complete checks and package/install-format tests.

The current ELF artifact must never be renamed or presented as a `.fwsc` file.

### 5. Storage and OTA boundaries

A normal Dinghy full-platform image includes its OTA/update service and storage implementation. This is not equivalent to the standalone probe's no-storage/no-OTA symbol closure. The diagnostic application must not call settings/blob/slot writes, and the package/update path must be audited separately to show exactly which staging and application ranges can be written. No physical user-data range may be guessed or repurposed.

## Required implementation sequence

1. Create a separate diagnostic application variant based on the pinned Dinghy platform. Keep the existing standalone probe as host/target compile evidence; do not link it as the firmware entry point.
2. Port only the readiness gate and required counters into the platform-owned audio callback and timer/audio ISR paths. Keep all display calls in main context.
3. Make the diagnostic app call `platform_poll()` on every bounded main-loop iteration. Keep audio output silent and do not invoke the IRQ-1 mask-window experiment automatically.
4. Add compile-time diagnostics identity (not a release identity), and ensure no settings/blob/slot write path is reachable from the diagnostic app.
5. Build the full app and update loader using a pinned, integrity-checked toolchain and AC79 SDK. Generate the FM-1 `.fwsc` package using the FM-1 board layout only.
6. Run upstream host tests, package parser/install-format tests, linker/memory checks, and independent package inspection. Record SHA-256 for the app, loader, package and all SDK/toolchain inputs.
7. Only after all checks pass, provide the package and a user-executable installation procedure. Hardware execution remains separate and must use muted/disconnected audio. Do not run the IRQ-1 masking test until the baseline diagnostic screen and normal platform servicing have been observed.

## Acceptance criteria before any flash

- Package identity and board target explicitly resolve to FM-1, not SMK-37.
- Complete app + loader + package build succeeds from pinned source and inputs.
- All package-format and safety checks pass; no missing or unverified SDK input.
- App and loader fit the FM-1 linker/flash limits.
- Diagnostic app does not invoke persistent settings/blob/slot writes.
- Audio callback emits silence and normal platform servicing remains active.
- SHA-256 values are independently recomputed from the exact downloadable artifact.
- Documentation distinguishes compile/link evidence, package evidence, and physical execution evidence.

## Decision

The next code change should be a dedicated platform-integrated diagnostic app variant, not a wrapper around the current standalone ELF. Until that exists and passes the acceptance criteria above, **no flashable firmware artifact exists**.

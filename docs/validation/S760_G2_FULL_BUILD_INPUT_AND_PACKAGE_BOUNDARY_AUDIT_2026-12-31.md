# G2 diagnostic full-build input and package boundary audit — 2026-12-31

## Purpose

This follow-up records the exact full-platform build inputs and package-generation constraints discovered while continuing the G2 diagnostic integration. It does not create or authorize a flashable package.

## Pinned upstream platform

- Repository: `zvenson/dinghy`
- Commit: `14cda7a85d867d9fce7fdc1359b811866cad360e`
- `firmware/src/dinghy.c` blob: `(see pinned source commit)`
- `firmware/src/platform.c` is included directly by `dinghy.c`; platform owns startup, audio buffer/ISR, TIMER5 ISR, USB, OTA, storage and watchdog servicing.
- Build entry point: `tools/build.py`.
- Package builder: `tools/fm1pkg_make.py`.
- Installer/parser reference: `tools/fm1_install.py`.
- Host validation entry: `tests/run_tests.sh`.

The diagnostic variant must be built as a source overlay against this exact commit. It must not be built by linking the standalone probe ELF or by replacing the platform-owned startup/ISR implementations.

## Full build requirements confirmed in upstream source

The upstream build is not just a PI32v2 compile. `tools/build.py` builds, in order:

1. The FM-1 update loader from `firmware/loader`.
2. The FM-1 app from `firmware/src/dinghy.c` and the platform/HAL.
3. Linker and ROM/MMIO checks.
4. The app flash image and update-loader container.
5. The encrypted FM-1 flash image and `.fwsc` package using `tools/fm1pkg_make.py`.

The build script accepts `DINGHY_DEFS`, so a compile-time diagnostic identity can be selected without changing the release/default app configuration. The package builder defaults to `--board fm1`; the diagnostic build must explicitly set and assert FM-1. SMK-37 must be rejected.

## SDK integrity pins

Upstream `tools/build.py` pins the expected SHA-256 values for the three required AC79 SDK inputs:

| SDK input | SHA-256 |
| --- | --- |
| `cpu/wl82/tools/uboot.boot` | `4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4` |
| `cpu/wl82/tools/cfg_tool.bin` | `276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b` |
| `cpu/wl82/tools/cfg/eq_cfg_hw.bin` | `41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d` |

Expected SDK checkout/tag in the upstream instructions: `AC79NN_SDK_V1.2.1_2023-12-13`. The build script warns on mismatches rather than failing, so the diagnostic workflow must promote all three checks to hard failures before packaging.

## Toolchain pin gap

The upstream `tools/get_toolchain.sh` downloads the current archive from `https://pkgman.jieliapp.com/s/linux-toolchain` and selects the newest extracted directory. That script itself is not immutable. Cross-project FM-1 build records identify a stable vendor archive and SHA-256:

- Archive: `jieli-linux-toolchains-20250324.1.tar.xz`
- URL: `https://jl-update.oss-cn-shenzhen.aliyuncs.com/jieli-linux-toolchains-20250324.1.tar.xz`
- SHA-256: `f686586bcfb45e0f0bb27fd2b39c7a7f313cb4f0e88a66a14da621ffa8225958`

This is the chosen reproducibility pin for the diagnostic workflow. It is independently recorded by FM-1 build documentation and vendor manifests; the workflow must download this versioned URL directly and fail on any digest mismatch. It must not use the moving short URL. The existing Roland standalone PI32v2 compiler pin must not be assumed interchangeable with Dinghy's complete JieLi toolchain.

## FM-1 package identity and layout

The package builder's FM-1 defaults are:

- Product identity prefix: `FM-1_99` (development identity is `FM-1_990`).
- App XIP entry: `0x02000120`.
- FM-1 app slot: `0x8DFBC`.
- FM-1 flash image size / PRCT boundary: `0x93000`.
- Update loader load address: `0x01C0A800`.
- The package builder includes an SDK SPL, an ISD/chip-key record, the app image, SDK config tool and EQ config, region descriptors, and the update loader.

These are package-format facts from the pinned upstream source, not a permission to alter or directly write any corresponding physical range. No range is to be repurposed for diagnostic data. No package is to be installed until its complete contents and update-loader write behavior have been independently inspected.

## Application-level integration constraints

The upstream platform calls `app_main()` after enabling interrupts. It owns `fm1_alnk0_irq()`, `fm1_timer5_irq()`, the audio buffer, gain/output conversion, USB audio tapping and `platform_poll()`.

The diagnostic application layer therefore must:

- Provide only the app callbacks expected by the platform.
- Render zero-valued stereo samples from `app_audio()`; no second audio buffer or ISR.
- Keep all LCD operations in the main loop.
- Call `platform_poll()` frequently on every bounded iteration.
- Avoid all settings/blob/slot save APIs and avoid the backup/restore flow.
- Keep the IRQ-1 mask-window experiment disabled.
- Use only statically allocated diagnostic state; the readiness gate must be zero-initialized before any interrupt can observe it.
- Instrument platform-owned TIMER5 counters through a narrow compile-time diagnostic hook, not a replacement ISR.

## Implemented diagnostic overlay (build pending)

The Roland work branch now contains:

- `firmware/diagnostic/s760_g2_diagnostic_app.inc`: application callbacks only; Dinghy retains platform ownership. The callback observes the readiness gate before accessing test state and always writes zero-valued stereo samples. The main loop calls `platform_poll()` continuously, publishes readiness after a five-second closed-gate observation window, and draws diagnostics in main context.
- `firmware/diagnostic/apply_dinghy_g2_overlay.py`: exact-anchor patcher that refuses to proceed unless each upstream insertion point occurs exactly once. It adds only a compile-time-gated TIMER5 total/during-audio counter hook and selects the diagnostic app implementation.
- `.github/workflows/s760-g2-full-fm1-diagnostic.yml`: a no-flash workflow that fetches the exact Dinghy commit, verifies the versioned toolchain archive and all three SDK file hashes, applies the overlay, and builds an FM-1 app/loader/package.

The workflow still needs a successful Actions run before any artifact can be accepted. A successful build alone will not count as physical execution evidence.

Before running a package build, the workflow must demonstrate:

1. Exact upstream commit and clean patch application.
2. Hard-failing SDK hashes and a pinned toolchain archive with independently checked digest.
3. FM-1-only board/product assertions.
4. Full upstream host tests and package/loader parser tests.
5. Diagnostic-specific static/build checks proving silent audio, no save/restore calls from the app layer, active platform polling, and no IRQ mask experiment invocation.
6. Independent inspection of app, loader, package identity, region table, checksums and SHA-256.

Until those gates pass, the existing standalone ELF remains compile/link evidence only. No `.fwsc` package exists and no physical flash has been performed.

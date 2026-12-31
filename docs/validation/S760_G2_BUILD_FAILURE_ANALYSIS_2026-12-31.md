# S-760 G2 diagnostic build failure analysis — 2026-12-31

## Run 1

- Workflow: `S760 G2 full FM-1 diagnostic package`
- Run: `52965479239`
- Source commit: `c3e5a4e2f632d45fca2bcbf365b6dfaa6a4e9b91`
- Result: failed during full app/package build, before host tests and artifact hashing.

## Passed stages

- Host dependencies installed.
- JieLi toolchain archive downloaded and SHA-256 verified:
  `f686586bcfb45e0f0bb27fd2b39c7a7f313cb4f0e88a66a14da621ffa8225958`.
- Dinghy source checked out at:
  `14cda7a85d867d9fce7fdc1359b811866cad360e`.
- AC79 SDK inputs all matched their pinned SHA-256 values:
  - `uboot.boot`: `4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4`
  - `cfg_tool.bin`: `276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b`
  - `cfg/eq_cfg_hw.bin`: `41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d`
- Diagnostic overlay applied.

## Exact failure

The linker reported:

```
undefined reference to 'lcd_mirror_px'
relocation truncated to fit: R_PI32V2_LONG_JUMP_23M2 against undefined symbol 'lcd_mirror_px'
build: pi32v2/bin/ld failed
```

Compiler diagnostics also identified the related missing internal helper `lcd_mirror_window`.

## Root cause

Pinned Dinghy `firmware/src/dinghy.c` defines `LCD_MIRROR` unconditionally before including `platform.c`. The diagnostic overlay excludes the original app body, including its `kit_mirror.h` implementation, but did not initially disable this optional mirror feature. Therefore `firmware/src/lcd.c` compiled mirror call sites with no matching function definitions.

This was a diagnostic-variant feature-selection defect, not a missing toolchain/SDK dependency and not a test-script assertion failure.

## Correction

Commit `41a20b99197217aa6ef7e814895c2598a8b0d1f5` changes the deterministic overlay patcher to wrap the upstream `LCD_MIRROR` definition in:

```c
#ifndef S760_DIAGNOSTIC_APP
#define LCD_MIRROR 1
#endif
```

This disables FM-1 Mirror only for the isolated diagnostic build. Normal Dinghy builds retain the original mirror behavior. The exact-anchor patcher still fails closed if the pinned upstream source differs.

## Re-run

- Workflow: `52965789132`
- Source commit: `41a20b99197217aa6ef7e814895c2598a8b0d1f5`
- Status at time of this report: in progress; the AC79 SDK fetch/verification stage had not yet completed.
- No successful full app/package build has yet been established.

## Safety state

No `.fwsc` package has been accepted or distributed. No physical flash has been performed. The standalone ELF remains non-flashable evidence only. PR #37 remains untouched and unmerged.

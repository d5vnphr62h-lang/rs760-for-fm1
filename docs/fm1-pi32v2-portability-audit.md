# FM-1 / PI32v2 target-portability audit

Date: 2026-12-21  
Scope: Roland S-760 PCM engine and candidate Dinghy platform only.  
Status: host-tested and PI32v2 app-ELF-linked with the open LLVM toolchain; **not** a vendor-toolchain firmware package, hardware test, or authorization to flash.

## Executive result

The portable PCM engine passes host CI and its production translation unit now compiles for PI32v2 without unresolved 64-bit divide/modulo helpers. The earlier signed Q32 interpolation `__divdi3` blocker was corrected and regression-tested. The PCM engine is **not yet integrated into the linked S-760 app ELF**; audio remains deliberately silent.

The initial app source inherited assumptions from an older Dinghy 0.3 snapshot. It has since been compiled and linked in a generated unity wrapper against the exact pinned Dinghy 0.6.1 platform source; this does not yet include the separate sample engine or storage/prefetch implementation.

## 1. Candidate platform revisions

| Candidate | Exact revision | Evidence / consequence |
|---|---|---|
| Existing app's referenced fork | `Wesleyx88/mvave-fm1-diy` main, `d44df7db09b98ccad2f1233b8f83f5f09c04829e` | README identifies status 0.3. This is the snapshot the existing hardware notes inspected. |
| Current upstream candidate | `zvenson/dinghy` main, `14cda7a85d867d9fce7fdc1359b811866cad360e` | README / changelog identify 0.6.1. Includes newer FM-1 panel initialization and expanded flash/storage handling. |

Do not treat these revisions as interchangeable without an API/source diff and a clean target build. The current app's API calls appear to overlap substantially, but the platform is a single-translation-unit build: `dinghy.c` includes `platform.c` first. The exact platform source and commit must be pinned in the repository before integration.

References:
- https://github.com/Wesleyx88/mvave-fm1-diy/commit/d44df7db09b98ccad2f1233b8f83f5f09c04829e
- https://github.com/zvenson/dinghy/commit/14cda7a85d867d9fce7fdc1359b811866cad360e
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/docs/API.md

## 2. Confirmed audio callback contract (Dinghy 0.3 and 0.6.1)

- `app_audio(int32_t *out, uint32_t n)` executes in the ALNK0 audio interrupt.
- `n` is 256 stereo frames at 44,100 Hz; nominal block period is about 5.8 ms.
- Output is interleaved L/R and zero-initialized; the app adds signed Q15 samples (approximately +/-32767).
- The callback must not perform flash access, display work, waits, or `platform_poll()`.
- The target notes recommend measuring with `fm1_ticks()` and keeping execution below half the nominal block budget (about 2.9 ms) to leave interrupt headroom.

The PCM renderer's 256-frame bound matches this nominal block size. It does **not** prove the renderer fits the deadline; worst-case target timing remains unmeasured.

## 3. Confirmed target compiler constraints

Dinghy `docs/RULES.md` documents:
- no `float` or `double` in target firmware;
- no 64-bit division or modulo: the target lacks the required `__udivdi3` helper;
- 64-bit multiplication is allowed;
- no flash, display, waits, or main-loop polling in the audio ISR;
- target build checks image/RAM/pool budgets and rejects unsafe calls from `.ram_text`.

Reference: https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/docs/RULES.md

### Production PCM source: concrete portability blockers

The current `firmware/common/s760_pcm.c` contains variable 64-bit arithmetic divisions/modulo, including:

1. `s760_pcm_pitch_step()`: `ratio / output_rate_hz`, `ratio % output_rate_hz`, `(remainder * source_rate_hz) / output_rate_hz`, and the overflow guard `UINT64_MAX / source_rate_hz`.
2. Release-step calculation: `((uint64_t)output_rate_hz * release_ms) / 1000u` and, more importantly, a 64-bit numerator divided by variable `total_frames`.

The constant-divisor cases may be strength-reduced by the compiler; that must be confirmed from target assembly. The variable 64-bit divisions/modulo are the definite source-level risk. Even if pitch calculation occurs outside the audio ISR, the target linker still has to resolve the helper.

**Required correction:** redesign these calculations so that all runtime division/modulo is 32-bit, or replace it with bounded fixed-point reciprocal/shift arithmetic. Preserve the existing overflow, endpoint, and tuning accuracy tests. Then run the exact PI32v2 build and inspect the map/disassembly for unresolved helper references. Host CI alone cannot close this gate.

The production source does not intentionally use floating point; the test harness uses host-only `double` math for tuning-error measurement and must remain excluded from the firmware image.

## 4. Flash compatibility and storage

### Old 0.3 fork

The inspected `platform.c` sets `flash_ok` only when JEDEC ID equals `0x856014`. It therefore does not accept the reported FM-1 `0xB36014` UC25HQ80 variant. Settings reads/writes are gated by `flash_ok`; this old fork is not a safe common baseline for both flash variants.

### Upstream 0.6.1 candidate

The current upstream FM-1 flash map explicitly accepts both `0x856014` and `0xB36014`. It also includes the newer FM-1 screen initialization path and an explicit storage layout:
- settings: one 4 KiB sector at `0xFC000`;
- blobs: eight 4 KiB sectors beginning at `0xF4000`;
- slots: eight slots, four 4 KiB sectors each, beginning at `0x97000`.

These ranges are platform-owned and guarded. They are **not** permission to allocate or erase sample storage without reviewing the exact flash map, updater staging area, other firmware data, and the selected unit's JEDEC ID.

References:
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/hal/fm1_flash_map.h
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/store.h

The current PCM engine requires a complete immutable resident PCM buffer for each active voice. The platform's 8 × 16 KiB slots are not a complete sample-bank solution for the inspected archive. A paging/cache/streaming design and flash-read timing analysis are still required; no flash reads belong in the audio ISR.

## 5. Reproducible target toolchain

The old fork README pins the JieLi SDK branch:
`AC79NN_SDK_V1.2.1_2023-12-13`

It requires JieLi's PI32v2 clang toolchain (Linux x86-64, or the documented Docker path). The exact compiler package checksum/version and the exact SDK commit must be recorded before a target build can be called reproducible.

Reference: https://github.com/Wesleyx88/mvave-fm1-diy/tree/d44df7db09b98ccad2f1233b8f83f5f09c04829e

## 6. Gate list before enabling PCM on hardware

1. Select and pin one Dinghy/Felucca base commit; do not combine source files from different revisions.
2. Port all production 64-bit variable division/modulo out of the PCM engine.
3. Build the full single-translation-unit firmware with the pinned PI32v2 toolchain and SDK.
4. Save the linker map, section report, disassembly, and exact toolchain/SDK identifiers.
5. Measure worst-case render time at 1, 2, 3, and 4 active voices, including release tails and loop boundaries.
6. Verify flash JEDEC handling and panel initialization on the actual FM-1 revision.
7. Design and test sample storage/prefetch outside the ISR; prove flash erase/write cannot occur while voices or release tails are active.
8. Only after review and separate explicit authorization may a firmware flash be considered.

No firmware was built or flashed as part of this audit. No merge or licence change is authorized by this document.


## 7. Follow-up: variable 64-bit division removed from PCM core

The source-level correction is now committed on the platform patch branch:

- `65a6de286deb7002a33f190640963896daef77f4` — replace variable 64-bit division/modulo in pitch-step calculation with a bounded 32-bit restoring divider and checked 64×32 multiplication; remove the variable 64-bit release-envelope division.
- `60e3c0117252e785eafd93c11f63796489b41f30` — add an extreme output-rate × release-duration regression case.
- `87eaaa7a402775fa88ace563787fb60f0170a646` — add the deterministic benchmark and PR validation trigger to this branch's host workflow.

GitHub Actions passed on exact head `87eaaa7a402775fa88ace563787fb60f0170a646`:
- strict C99 host tests;
- deterministic PCM host benchmark;
- AddressSanitizer / UndefinedBehaviorSanitizer.

Runs:
- push: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/50876819316
- pull request: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/50876827404

The new divider helper uses 32-bit remainder/divisor operations and 64-bit shifts; checked multiplication uses 64-bit multiplication and overflow checks. A deterministic arithmetic cross-check was also performed against exact integer division/multiplication over boundary values and 5,000 generated cases, with no mismatches.

**Updated target caveat:** the signed Q32 interpolation helper finding has been resolved. The PCM production object, pinned Dinghy platform object and S-760 app object now compile without unresolved 64-bit divide/modulo helpers. The S-760 UI/MIDI app also links against the pinned Dinghy startup/vector objects and `app.ld`; its linker map and memory-region report are recorded below. The portable PCM engine is still not linked into that app ELF. Runtime render timing, stack high-water, physical flash behavior and the vendor-toolchain `.fwsc` packaging remain open.


## 8. Dinghy 0.3 → 0.6.1 application API compatibility check

Compared the complete current application source `firmware/fm1/s760_fm1_app.c` with the pinned Dinghy 0.3 fork source at `Wesleyx88/mvave-fm1-diy@d44df7db09b98ccad2f1233b8f83f5f09c04829e` and upstream Dinghy 0.6.1 at `zvenson/dinghy@14cda7a85d867d9fce7fdc1359b811866cad360e`.

### Result: named application API is compatible

All application-facing names used by the S-760 UI/MIDI slice are present in both platform revisions:

- panel: `fm1_in`, `fm1_input_edges`, `fm1_enc_take`, `fm1_led_key`, `KEY_LED`;
- display: `lcd_fill`, `draw_text_box`, `FONT_S`, `FONT_L`, `RGB`, `C_BLACK`, `C_WHITE`;
- MIDI: `midi_get`, `midi_send`;
- lifecycle and settings: `platform_poll`, `settings_load`, `settings_save`, `fm1_ms`;
- callback contract: `app_audio(int32_t *, uint32_t)` and `app_main(void)`.

The FM-1 button IDs and key LED mapping remain the same. The encoder numeric IDs changed in 0.6.1 (the FM-1 `ENC_SELECT` is 0 in the old fork and 1 in 0.6.1; the later encoder IDs move accordingly). The S-760 app uses symbolic `ENC_*` names and the four knob IDs are contiguous in both versions, so it does not hard-code the old numeric mapping. No encoder compatibility shim is indicated.

The 0.6.1 settings API retains the `settings_load(void *, uint32_t)` / `settings_save(const void *, uint32_t)` contract and expands the available payload capacity. The current S-760 settings record is only four bytes. `midi_get` returns a nonzero source value (USB or TRS) for each message; the app's `while (midi_get(...))` loop is compatible with that contract. `midi_send` remains a main-loop API, and the current S-760 calls are made from the main loop.

### Integration consequence

At the application API level, Dinghy 0.6.1 is the preferred candidate and no compatibility shim is currently required for this app slice. This is **not** a drop-in firmware build result:

1. Dinghy is a single-translation-unit build. Its app translation unit includes `platform.c` first, then defines `app_audio()` and `app_main()`. The S-760 app source is written to be included after the platform declarations; it is not an independent linkable application binary.
2. The integration must replace the Dinghy demo app body, not compile a second competing `app_main()` / `app_audio()`.
3. A clean PI32v2 build is still required to detect compile-time issues, target-only compiler diagnostics, linker helpers, RAM/pool usage and image size.
4. The upstream revision and its GPL-3.0-only licensing must be reviewed as a project-level base decision before vendoring or copying platform code. This audit does not change or grant permission to change any licence.
5. The current app's `s760_voices_silent()` remains a placeholder that always returns true. It is safe only while `app_audio()` is deliberately silent. It must be replaced with real voice and release-tail accounting before PCM playback or sample storage writes are enabled.

References:
- https://github.com/Wesleyx88/mvave-fm1-diy/blob/d44df7db09b98ccad2f1233b8f83f5f09c04829e/firmware/src/platform.c
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/platform.c
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/docs/API.md

No platform source was vendored, no application source was changed, and no target build or flash was performed during this compatibility check.


## 9. FM-1 keyboard event correctness

A source review found that the original app polled only `fm1_in.notes` and inferred Note On from a held-state transition. That can miss a press/release occurring between main-loop passes. The platform exposes `fm1_input_note_edges()` specifically to retain key press edges between polls.

A second issue existed when the app forcibly released held notes before changing octave or Part: resetting the local held mask caused the still-physically-held key to be interpreted as a fresh press on the next loop pass, generating an unintended Note On on the new channel or octave.

The correction adds `firmware/common/s760_key_state.h`:
- consumes the platform's retained key press-edge mask and current 27-bit held mask;
- emits a balanced Note On/Note Off pair for a press+release between main-loop passes; emits Note Off before Note On when a held key is released and re-pressed between polls;
- tracks active notes separately from physically suppressed keys;
- after a forced release, suppresses still-held keys until their next physical release or a newly observed press edge; if release/re-press occurs between polls, retires the previous MIDI note before retriggering;
- preserves the physical key LEDs as a direct reflection of `fm1_in.notes`.

The helper is independent of platform hardware and has host tests for normal press/hold/release, missed-loop short taps, forced release while held, release/re-press between polls, 27-bit masking and null safety. The strict host test runner now executes both the PCM suite and the keyboard-state suite.

The old Dinghy 0.3 fork and upstream 0.6.1 both expose `fm1_input_note_edges()`; this correction does not introduce a new API-version dependency.

This remains a MIDI event correctness improvement only. It does not enable PCM audio, change sample storage, or authorize a hardware flash.


## 10. Reproducible compiler and SDK pins discovered (21 Dec 2026)

The current FM-1 developers' wiki publishes exact pins that were missing from the earlier audit. The moving `pkgman.jieliapp.com/s/linux-toolchain` URL in Dinghy's `get_toolchain.sh` must not be used as the provenance record.

### JieLi reference toolchain + SDK

| Component | Pin | SHA-256 / verification |
|---|---|---|
| Linux x86-64 PI32v2 toolchain | `jieli-linux-toolchains-20250324.1.tar.xz` (Clang 4.0.1) | `f686586bcfb45e0f0bb27fd2b39c7a7f313cb4f0e88a66a14da621ffa8225958` |
| SDK tag | `AC79NN_SDK_V1.2.1_2023-12-13` | pin exact tag checkout; verify the three files below |
| `cpu/wl82/tools/uboot.boot` | SDK file | `4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4` |
| `cfg_tool.bin` | SDK file | `276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b` |
| `cfg/eq_cfg_hw.bin` | SDK file | `41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d` |

Dinghy's `tools/build.py` already verifies these three SDK-file hashes before packaging. The official SDK tag and the three files are Apache-2.0 per the developers' wiki. The JieLi toolchain archive is a separate proprietary download; keep it local and do not upload it to this repository or a public artifact store.

### Open compiler alternative (recommended first target-validation candidate)

The open-source `pi32v2-llvm` project provides a PI32v2 Clang/LLD toolchain. The FM-1 community's m-bootloader build documentation pins release `pi32v2-23.1.7-2` and gives the Linux x86-64 archive hash:

- Release: `pi32v2-23.1.7-2`
- Archive: `pi32v2-llvm-23.1.7-2-linux-x64.tar.xz`
- SHA-256: `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257`
- Compiler source commit: `e6318516f9384e60024c474a8c4c35f8a9d741ae`
- ISA/drop-in source commit: `058b89bb835d12b194a9f13f51ec153c1d6cc24b`

The open toolchain follows the JieLi C ABI and has been used to build FM-1 firmware, including Felucca and SLOOP. Its runtime includes compiler-rt builtins. No PI32V2 Rust compiler is needed for this C-only firmware.

**Build integration detail:** Dinghy's current `tools/build.py` expects the JieLi directory layout (`JIELI_TOOLCHAIN/pi32v2/bin/clang`, `pi32v2/bin/ld`, `common/bin/objdump`, `common/bin/objcopy`). The raw open LLVM package has a different native `bin/` layout. The pinned `pi32v2-isa` repository provides `tools/dropin/make_dropin.sh` to generate the expected layout; it requires the open compiler binaries and the matching PI32v2 runtime archives. Do not simply symlink `ld.lld` and assume parity: verify the generated wrappers, compiler version, link map and disassembly.

A newer `pi32v2-23.1.8-1` release is also visible in current release indexes, but it is newer than the m-bootloader build pin and has not yet been established as the project baseline. Start with the independently documented `23.1.7-2` pin; then run a second comparative build with `23.1.8-1` if needed.

### Current execution environment

This paragraph records the initial 2026-12-21 environment snapshot and is superseded by the later GitHub Actions target work: the pinned open PI32v2 compiler now produces the Dinghy and S-760 app objects and a linked app ELF with linker-map/section evidence. The proprietary JieLi toolchain and AC79 SDK are still not installed in this execution path, so the official `build.py` packaging route and installable `.fwsc` output remain unverified.

Sources:
- https://fm1-dev.github.io/wiki/Getting-Started.html
- https://fm1-dev.github.io/wiki/Tools.html
- https://github.com/jvitkauskas/pi32v2-isa/blob/058b89bb835d12b194a9f13f51ec153c1d6cc24b/docs/TOOLCHAIN.md
- https://github.com/jvitkauskas/pi32v2-isa/blob/058b89bb835d12b194a9f13f51ec153c1d6cc24b/tools/dropin/make_dropin.sh
- https://github.com/jvitkauskas/m-bootloader


## 11. Sample archive capacity and storage decision

The extracted manifest was recovered from the user's Library and analyzed directly. Manifest SHA-256:
`636aedebddde8e8dcd6f4e0cd29aa482af3e5abcfd2b2a6dbce0b3d046db7d75`.

- 647 mono samples extracted; 0 skipped.
- Aggregate PCM payload: 55,857,472 bytes (53.27 MiB).
- At the provisional 44.1 kHz assumption, aggregate duration is about 633.3 seconds (10.56 minutes). The manifest explicitly says 44.1 kHz is a majority-based inference; no per-sample rate field is decoded.
- Two samples (indices 73 and 170) were clamped to allocated FAT-chain bytes because the declared parameter lengths exceeded their allocations.
- Partial→Sample mapping: 859 references, 647 unique samples, no invalid references. Performance→Patch remains undecoded.

The current Dinghy FM-1 storage API provides eight slots, four 4 KiB sectors each. With its 12-byte record header, the total payload across all eight slots is 130,976 bytes: about 1.49 seconds of 16-bit mono PCM or 5.94 seconds of theoretical 4-bit ADPCM at the provisional 44.1 kHz rate. The complete archive would still require about 13.32 MiB at a theoretical 4-bit ADPCM payload rate. The 336 KiB RAM pool cannot hold the full archive either.

**Architecture decision:** the complete archive must remain host-resident; the FM-1 can hold only a selected persistent working set and RAM page cache. The audio ISR must read only immutable, validated RAM pages. Sample page loading, CRC verification and transport belong in the main loop. Flash writes are permitted only when all voices and release tails are silent.

Important platform detail: the FM-1 flash map's broad data window is not the same as the app's store allow-list. The currently unassigned gap between the eight slots and OTA staging is not authorized storage; other firmware-family ports use the wider 0x97000..0xFBFFF data area. No new flash region is allocated in this change.

The app-facing midi_get() queue does not expose SysEx, but Dinghy 0.6.1 already contains a separate kit_backup.h SysEx protocol that reads/writes the platform's allowed storage regions through ota_frame_get(). It can support an offline, reboot-based sample-bank restore using a unique S-760 store magic and backup tag, with the host strictly restricted to the eight sample slots. This helper is GPL-3.0-only and has not been copied or integrated; use requires the pending platform/licence review. It does not provide live sample streaming during performance. USB Audio remains device-to-host recording, not host-to-device sample input.

See `docs/s760-sample-storage-design.md` for the detailed ADR, proposed page/cache flow, and acceptance tests.


## 12. Display DMA / MIDI servicing integration gate

The S-760 app currently performs a full 240×240 redraw whenever its single screen-dirty flag is set. Dinghy's API notes that screen DMA can occupy several milliseconds per strip and recommends defining `LCD_IDLE` before including `platform.c`, so the platform can service incoming MIDI while the LCD transfer waits.

The app file is included **after** the platform source in Dinghy's single-translation-unit model. Therefore this cannot be solved inside the app file alone: the final integration wrapper must declare and wire an `s760_lcd_idle()` callback before `#include "platform.c"`. That callback must be guarded so it drains the app's MIDI queue only during S-760-owned drawing, never recursively during update/crash screens. The MIDI queue drain logic should be shared with the normal main loop to avoid divergent parsing.

The current app source has not yet been placed into that wrapper and no display/MIDI stress test has been run. This remains a P1 integration gate before high-rate MIDI input is considered reliable during redraws. A later UI pass should also replace the unconditional full-screen redraw with bounded dirty-region updates.


## 13. App-level key/MIDI integration tests

Added `tests/s760_app_key_test.c`, which compiles the actual S-760 app source against a minimal FM-1 platform stub and exercises the static app key handlers. It verifies:
- a held key sends Note On and later Note Off on the captured channel;
- a press/release between main-loop passes sends a balanced pair;
- forced release before a Part/channel change sends Note Off on the old channel and does not retrigger while the physical key remains held;
- a new physical press after release uses the new channel;
- release/re-press between polls sends the old Note Off before the new Note On; a quick re-press/release between polls sends old Note Off, new Note On, then new Note Off.

The strict test runner now includes the PCM tests, pure key-state tests and app-level MIDI integration tests. CI run `50880888984` passed all three suites, the deterministic host benchmark, and ASan/UBSan for the PCM, key-state and app-level key tests. The first app-test run caught an unused mock-font constant under `-Werror`; that test fixture was corrected and the complete run then passed.

This validates host-side event sequencing only. It is not a Dinghy target compile, hardware key scan test, MIDI throughput test or audio test.


## 14. Existing Dinghy SysEx backup path — offline sample-bank option

A deeper source audit corrected the earlier assumption that all SysEx is only for M-UPGRADE. Dinghy 0.6.1 has a separate backup helper at `firmware/src/kit_backup.h`:
- USB SysEx frames are assembled by `usb.c` into the OTA frame queue;
- `backup_poll()` reads those frames through `ota_frame_get()`;
- the protocol uses `F0 7D tag0 tag1 cmd ... F7`, separate from the M-UPGRADE command `F0 22 24 35 7F F7`;
- commands support HELLO, 1–256-byte READ, 4 KiB ERASE, up-to-256-byte WRITE, and DONE/reboot;
- only the regions enumerated from `store.h` are accessible, and the flash driver applies its own allow-list.

This can support a **boot-time/offline sample bank restore** without changing the USB SysEx demultiplexer. The host tool must use a unique S-760 tag (candidate `S7`), and the platform store must use a unique `STORE_MAGIC` (candidate `0x30363753`, ASCII "S760" in little-endian). Host-side writes must be restricted to the eight sample-slot ranges; the generic backup helper can also reach settings and blobs. The slot image must contain the expected platform header (magic, length, CRC32) plus the S-760 sample-page payload.

The first ERASE calls `BACKUP_STOP()` and locks the restore path; the main loop must service only `backup_poll()` until DONE, then the firmware replies and reboots. The S-760 implementation must release active notes and stop all voices before this path is enabled.

The helper source is GPL-3.0-only. It has not been copied into this repository, and no licence change or code import is authorized. A base/licence decision is still required. This mechanism is **not live streaming**: the instrument is stopped during restore and restarts after DONE. A future live page stream into RAM remains a separate protocol and real-time engineering task.

References:
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/kit_backup.h
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/usb.c
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/ota.c


## 15. Host sample-slot packer and real-archive fixture

Added `tools/s760_sample_pack.py` and `tests/test_s760_sample_pack.py`. The packer is standard-library-only, takes the extracted manifest + WAV ZIP, and creates up to eight 16 KiB slot images with the platform's 12-byte record header (magic, length, CRC32) and a draft S7PG v1 PCM16 payload header. It rejects non-mono, non-PCM16, truncated and over-capacity samples. No sample data is committed.

A real-archive fixture was generated locally from the eight shortest samples (indices 537, 530, 153, 560, 157, 566, 556, 103): 54,700 bytes PCM, 55,052 bytes including page headers. The resulting `s760_demo_8_short_samples.s7bank` remains a local working artifact, not a GitHub file. It is not playback-ready until a matching firmware page parser and the offline slot restore integration exist.

CI run `50882273795` passed the strict C99 PCM, pure key-state and app-level MIDI tests, the Python sample packer tests, the deterministic benchmark, and ASan/UBSan for the C test suites.


## 16. Optional offline restore hooks in the S-760 app

The app now defines `S760_BACKUP_POLL()` as a no-op by default. A future, approved Dinghy integration wrapper may define it as `backup_poll()`; the app calls this hook before `platform_poll()` and skips all normal UI/MIDI work while the restore helper returns active. The app also provides `s760_backup_stop()` for Dinghy's `BACKUP_STOP()` hook. It releases active MIDI notes and suppresses still-held keys. Because `app_audio()` remains deliberately silent, the real PCM voice engine must be muted/stopped in this hook before any playback-enabled firmware uses flash restore.

CI run `50882931263` passed the updated app-level restore-stop test along with all host suites, benchmark and sanitizers. The helper itself remains unintegrated; no GPL-3.0-only code was copied, no new flash region was allocated and no firmware was flashed.


## 17. Existing companion player is not a SysEx uploader

The existing Library file `Roland_S760_FM1_Companion_Player_v1.html` is a standalone Web Audio sample player/library inspector. Its connection panel explicitly says it does not receive real FM-1 MIDI controls and does not write samples to the controller. It requests WebMIDI with `sysex:false`, and notes that iOS Chrome generally lacks WebMIDI support. It is not a host-side implementation of the Dinghy backup protocol.

A future sample-bank uploader must request SysEx access and be validated on the actual iPhone/iOS/browser path. If WebMIDI SysEx is unavailable, the host transfer needs a native CoreMIDI companion app or a separately tested Android/desktop host. Do not claim iPhone sample transfer from the current player.


## 18. LCD-idle MIDI burst validation and queue-overflow boundary (26 Dec 2026)

The app-level host test now fills its 64-entry **test fixture** receive queue and calls s760_lcd_idle(). It verifies that the callback drains all 64 queued test messages, records the final channel/note, and leaves screen_dirty set. The test is included in the exact-head CI validation:
- push run 51871210742: success;
- pull-request run 51871220042: success;
- tested commit: 8c7c00a8201f3ed69dab9cb1bb3428479248cab6.

**Important boundary:** 64 is only the capacity of the host test fixture. It is not asserted to be Dinghy's real MIDI queue capacity. The public Dinghy 0.6.1 API contract documents that USB-MIDI and FM-1 TRS MIDI IN share a queue, that midi_get() drains it, and that LCD_IDLE is repeatedly called while LCD DMA waits. It does not specify the queue depth, overflow policy, drop counter, or producer/consumer synchronization details. Therefore this test proves app callback drain behavior against a bounded mock, not platform queue overflow handling or losslessness under physical MIDI load.

**Next evidence required before a platform-overflow test can be specified:** inspect the exact pinned Dinghy 0.6.1 queue implementation (USB producer, TRS producer, ring indices, capacity, full-queue branch and synchronization). Then mirror those semantics in a host fixture or compile the real queue code under a host shim. Until then, do not claim a real queue-overflow test or MIDI-through-redraw stress validation. Physical USB/TRS MIDI traffic during LCD DMA remains a separate hardware test.

No platform source was copied or vendored, no queue implementation was changed, no licensing decision was made, and no firmware was flashed.


## 19. Dinghy 0.6.1 MIDI queue pressure model and host regression (26 Dec 2026)

Inspected the exact pinned upstream sources at zvenson/dinghy commit 14cda7a85d867d9fce7fdc1359b811866cad360e:
- firmware/src/usb.c: shared MIDI ring MQ=64; USB EP1 packet admission requires at least EP1_ROOM=16+8=24 free entries. If fewer than 24 are free, the OUT packet remains pending and the host is NAKed for retry. This reserves eight entries for the TRS producer.
- firmware/src/midi_uart.c: the TRS UART parser writes into the same ring while occupancy is below 64; when full, it increments um.drops (the incoming parsed message is dropped).
- firmware/src/platform.c: midi_get() consumes one entry from the shared ring. USB/TRS source is encoded in the packet cable field.
- docs/API.md: confirms USB-MIDI and TRS MIDI IN share the queue and app code should drain midi_get() until empty.

Added a host-side producer model in tests/s760_app_key_test.c. It exercises the documented source semantics: at occupancy 40 a 16-event USB packet is accepted; a subsequent USB packet is held when fewer than 24 entries remain; the TRS producer can fill the reserved eight slots; the next TRS message is dropped at full capacity; s760_lcd_idle() drains the shared queue; and the held USB packet can then be accepted on retry.

**Evidence boundary:** this is a host model transcribed from the pinned source, not a compilation of upstream platform.c / usb.c / midi_uart.c. It validates app callback behavior and the model's backpressure/drop expectations, but not target ISR interleavings, actual UART DMA timing, USB NAK timing, ring wraparound at uint32_t counter rollover, or physical MIDI traffic under LCD DMA. Upstream Dinghy source is GPL-3.0-only and was inspected only; no platform code was copied into the Roland repository. No licence decision, firmware flash or merge was made.


### Follow-up: queue-model fixture wraparound correction

The first CI attempt for the queue-pressure model failed in the app host test because the mock receive array used monotonically increasing indices without modulo wrap. The test intentionally drained 64 entries and then retried a held 16-event USB packet; the mock therefore asserted on index 64 even though the modeled ring should reuse freed slots. Corrected the fixture to use modulo-64 slot indexing and to assert occupancy (`write - read < 64`) before enqueue. This is a test-fixture correction, not a production app/platform change.

- Initial failing CI run: `51872774801` (strict C99/app integration test failed at mock queue insertion after drain; benchmark and sanitizers skipped).
- Corrective code commit: `a8b6b03b9da98aec89828033c048ac272a1cef1c`.
- Exact-head push CI run: `51872832818` — success; strict C99 tests, deterministic benchmark, ASan/UBSan all passed.

The queue-pressure regression now covers USB backpressure, TRS use of the reserved eight entries, one TRS drop at full capacity, LCD-idle draining, and successful retry of the held USB packet. It remains a host model based on the pinned upstream source, not a compiled target-platform integration test.


### Follow-up: uint32_t queue-counter rollover regression (26 Dec 2026)

Added `test_dinghy_queue_indices_wrap_uint32()` to the host app integration suite. The fixture starts with an empty ring whose read/write counters are both just below `UINT32_MAX`, enqueues 40 modeled TRS events across producer-counter rollover, verifies unsigned occupancy remains 40, drains through `s760_lcd_idle()`, then reuses wrapped slots with USB-model events and drains again.

This checks the test model's unsigned counter-difference arithmetic and modulo-64 slot reuse across a `uint32_t` rollover. It does **not** establish the real Dinghy implementation's atomicity, ISR interleavings, memory ordering, or behaviour under physical USB/TRS traffic. No upstream GPL platform code is copied or compiled by this fixture.

The exact-head CI result is pending at the time of this documentation update; record the run and result only after GitHub Actions completes.


### Follow-up: producer refill during queue drain (26 Dec 2026)

Added `test_dinghy_queue_producer_refills_during_drain()` to the host app integration fixture. It seeds 60 queued events, injects four deterministic producer events after successive consumer pops, and verifies that the drain loop consumes the refilled queue to empty.

Exact tested commit: `272debdf2a912ed564f63dc53bd338687306f95a`.

- push run [51875154244](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51875154244): success;
- pull-request run [51875161676](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51875161676): success;
- both runs passed strict C99 tests, deterministic host benchmark, and ASan/UBSan.

**Evidence boundary:** producer injection is deterministic and serialized inside the host mock `midi_get()`. It checks that the app's drain loop continues while the mocked queue is refilled; it does not simulate simultaneous ISR execution, prove atomicity or memory ordering, or validate physical USB/TRS traffic.

The pinned Dinghy 0.6.1 source audit was extended one step further. `platform.c` defines `RING_PUBLISH()` as an empty inline-assembly compiler memory clobber, and the shared queue indices `mi_w` / `mi_r` are declared `volatile uint32_t`. USB and TRS enqueue paths write the slot, execute `RING_PUBLISH()`, then increment `mi_w`; `midi_get()` reads the slot and increments `mi_r`. This is a source observation, not yet a complete concurrency proof. The remaining audit must establish the actual producer execution contexts and interrupt priorities, whether multiple producers can interleave, and the PI32v2 compiler's generated accesses/order. Do not equate the compiler barrier with a hardware fence or a general multi-producer lock-free guarantee.

Upstream source inspected (GPL-3.0-only; not copied):
- `platform.c`: `RING_PUBLISH`, `midi_get`;
- `usb.c`: USB producer, `MQ=64`, `EP1_ROOM=24`;
- `midi_uart.c`: TRS producer and drop path;
- `docs/API.md`: application drain and LCD_IDLE contract.

No platform code was copied or vendored, no licence decision was made, and no firmware was flashed.


### Follow-up: producer execution context confirmed from pinned source (26 Dec 2026)

Inspected the call sites in the exact Dinghy 0.6.1 source revision listed above:

- `usb.c` states that all USB SIE traffic is handled by `usb_poll()`, called from the TIMER5 ISR at 2 kHz; no separate USB IRQ is used for this path.
- `platform.c:fm1_timer5_irq()` calls `usb_poll()` and, when `FELUCCA_UART` is enabled, `uart_midi_poll()` sequentially in the same TIMER5 ISR context.
- `midi_uart.c` explicitly describes `uart_midi_poll()` as running in the same context as `usb_poll()`.
- The app consumes the queue through `midi_get()` from its main-loop drain; `LCD_IDLE` calls the same app drain during the platform's synchronous LCD DMA wait.

This establishes that the two source-level enqueue paths are serialized by their common TIMER5 ISR in the inspected implementation; they are not independent concurrently executing producer ISRs. The app/main-loop drain is the consumer. This is the intended single-producer/single-consumer topology, subject to confirming the exact interrupt nesting and compiler-generated accesses on the selected target.

The source still uses volatile 32-bit queue indices and an empty inline-assembly compiler memory clobber for `RING_PUBLISH()`. The barrier orders compiler-visible memory operations; it is not itself a hardware fence or a mutual-exclusion primitive. The remaining target-level questions are whether aligned 32-bit index loads/stores are single-copy atomic on the selected PI32v2 core, whether TIMER5 can ever be re-entered or nested in a way that violates the SPSC assumption, and whether the compiler emits the expected ordering around slot writes and index publication.

**Next validation:** inspect the TIMER5/audio interrupt priority and nesting path (including the `in_audio` / `owed` handling), inspect the actual PI32v2 assembly for queue producer/consumer operations when a toolchain is available, and then decide whether a host fixture that compiles the real queue implementation is practical. Do not add a generic multi-producer test: it would test a topology that this pinned source does not appear to use.

References:
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/platform.c
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/usb.c
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/midi_uart.c

No platform source was copied or vendored. No licence decision, firmware flash or merge was made.


### Follow-up: TIMER5 / ALNK0 interrupt relationship (26 Dec 2026)

Inspected the pinned Dinghy 0.6.1 HAL and ISR wrapper:

- `platform.c` attaches TIMER5 at priority 4 and ALNK0 audio at priority 3.
- `platform.c` explicitly documents TIMER5 as outranking the audio ISR and being able to nest during a render.
- `fm1_isr.S` uses separate wrappers for both handlers; each saves the interrupt frame, calls its C body, restores state, executes `csync`, then `rti`.
- `fm1_irq.h` encodes the configured priority in the per-IRQ ICFG nibble. The source comments establish the intended priority ordering; the exact hardware priority/pre-emption semantics should still be confirmed against the PI32v2/JieLi IRQ documentation or target behaviour.
- In the non-UAC build, TIMER5 continues to call `usb_poll()` and `uart_midi_poll()` even when it interrupted an audio render. In the UAC build, when `in_audio` is set, the timer services the UAC path as applicable and returns without clearing `owed`; deferred USB/TRS polling is therefore retained for a later TIMER5 pass.
- TIMER5's USB and TRS producer calls are sequential within one handler. ALNK0 does not enqueue to the MIDI input ring in the inspected code. The app/main-loop `midi_get()` path remains the consumer.

**Current source-level conclusion:** the pinned implementation is designed as a single TIMER5 producer context feeding a main-loop consumer, with TIMER5 allowed to preempt ALNK0. It is not a two-producer ring. The host producer-refill test is useful for drain-loop behaviour but does not model this interrupt topology.

**Remaining proof items:** confirm PI32v2 interrupt priority semantics and same-IRQ non-reentrancy from authoritative target documentation; inspect target disassembly for aligned 32-bit queue-index accesses and publication ordering; verify the compiler's treatment of volatile accesses and the empty-asm memory clobber. No target compiler or SDK was available in this execution, so no target assembly or link claim is made. Do not treat `volatile` or `RING_PUBLISH()` alone as a complete atomicity proof.

References:
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/src/platform.c
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/hal/fm1_irq.h
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/hal/fm1_isr.S
- https://github.com/zvenson/dinghy/blob/14cda7a85d867d9fce7fdc1359b811866cad360e/firmware/hal/fm1_audio.h

No platform source was copied or vendored. No licence decision, firmware flash or merge was made.


## 21. PI32v2 PCM object compile and signed interpolation helper correction (26 Dec 2026)

A pinned PI32v2 LLVM target workflow at `.github/workflows/s760-pi32v2-compile-smoke.yml` downloads release `pi32v2-23.1.7-2` and verifies SHA-256 `cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257`. It compiles the production PCM translation unit, the exact pinned Dinghy 0.6.1 unity platform translation unit, the actual ISR wrappers, and the S-760 app/platform unity wrapper; it then links the S-760 UI/MIDI app with upstream `crt0.S`, `fm1_vec.S`, `fm1_isr.S` and `app.ld`, and audits the linked section ranges. The PCM-only compile step supplies a minimal `string.h` declaration for its `memset` prototype; the S-760 app itself no longer depends on stdio/string libc.

### First target-object result: real blocker found

The first successful object compilation at workflow run [51876791226](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51876791226) produced an unresolved `__divdi3` reference. The retained disassembly located the call inside `s760_pcm_render`, at the signed Q32 interpolation expression:

`((int64_t)(b - a) * frac) / 4294967296`

Although the divisor is constant, the PI32v2 compiler emitted a 64-bit signed division helper. This was a real object-level portability finding, not a download or compiler setup failure. Earlier attempts failed first because the workflow initially searched only regular files for a toolchain executable symlink, then because the open package has no C library headers; both workflow setup issues were corrected before this result.

### Source correction and regression

- Commit `4502bd6d5d6b11d6d7a37f7715800b98817c5992`: replace the signed Q32 interpolation division with a bounded 64-bit multiply and sign-aware 32-bit shift logic that preserves C signed division's truncation toward zero.
- Commit `707ec016bf32ca6830db74cb87e14d9a4c20de6e`: add positive and negative half-fraction interpolation regression cases. They verify +2001 × 0.5 becomes +1000 and -2001 × 0.5 becomes -1000, preserving truncation toward zero.

### Exact-head validation

On exact code/test HEAD `707ec016bf32ca6830db74cb87e14d9a4c20de6e`:

- PI32v2 compile/object audit run [51876899875](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51876899875): **SUCCESS**. The production PCM translation unit compiled for AC791N, disassembly was captured, and no unresolved `__divdi3`, `__udivdi3`, `__moddi3` or `__umoddi3` reference remained.
- Host validation run [51876899920](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51876899920): **SUCCESS** — strict C99 tests, deterministic benchmark, ASan and UBSan.
- The equivalent push-triggered host run [51876897451](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51876897451) also completed successfully.

**Historical evidence boundary:** this particular run audited only the PCM production object. Subsequent runs compiled the exact Dinghy platform translation unit and ISR wrappers, audited the real MIDI queue code-generation, and linked the S-760 UI/MIDI app ELF with the upstream memory map; those later results are recorded below. No target runtime execution, ISR timing measurement or hardware test is claimed.

No Dinghy source was copied or vendored. No licence decision, firmware flash or merge was made. PR #2 remains Draft/open/unmerged.


### Follow-up: PI32v2 MIDI queue access compiler-lowering probe (26 Dec 2026)

A non-vendored probe was added at `tests/s760_midi_queue_target_probe.c`. It models only the access idiom found in pinned Dinghy 0.6.1 (`volatile uint32_t` read/write indices, a 64-entry `uint32_t` ring, the slot write before `RING_PUBLISH()`, and the consumer's slot read/index increment). It is deliberately not copied platform source and is not a substitute for compiling the complete Dinghy translation unit.

Workflow run [51881231609](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51881231609) completed **SUCCESS** using the pinned `pi32v2-23.1.7-2` AC791N compiler. The PCM production object also compiled and retained its no-64-bit-divide/modulo-helper result. The queue probe compiled with no undefined symbols and no `__atomic` / `__sync` runtime helpers.

The emitted queue-probe assembly shows:
- 32-bit loads of the producer and consumer indices;
- the 64-slot index reduced to a `& 0x3F` mask;
- one 32-bit packet store before the producer index increment;
- a single 32-bit memory read-modify-write for the producer index increment;
- a 32-bit packet load before the consumer index increment;
- a single 32-bit memory read-modify-write for the consumer index increment;
- no emitted instruction for `RING_PUBLISH()`, consistent with its definition as an empty inline-assembly compiler memory clobber.

This is evidence of how the pinned compiler lowers this isolated access pattern. It does **not** establish that the real Dinghy translation unit has identical code generation, that aligned 32-bit accesses are single-copy atomic on the silicon, that same-priority TIMER5 cannot re-enter, or that the empty compiler barrier is a hardware memory fence. The source-level SPSC topology and the TIMER5-over-ALNK0 nesting design remain as previously documented; exact hardware priority semantics and actual platform-object disassembly remain open.

No Dinghy source was copied or vendored. No licence decision, firmware flash or merge was made.


### Source-comment consistency note

The pinned `usb.c` file-level prologue says the MIDI input ring is drained by the audio ISR and the MIDI output ring is filled by the audio ISR. Both descriptions are stale relative to the implementation/call sites:

- MIDI input: USB and TRS producers run from TIMER5; `platform.c:midi_get()` advances `mi_r`, and the S-760 app drains it from the main loop (also synchronously through `LCD_IDLE` during redraw).
- MIDI output: `platform.c:midi_send()` is explicitly main-loop-only and calls `usb.c:midi_out_event()`; `usb_poll()` in TIMER5 consumes the output ring. The `midi_out_event()` comment saying "from the audio ISR" and the consumer comment saying the audio ISR can preempt it are stale.

Use the function bodies and actual call sites, not those comments, to establish SPSC ownership. No upstream source was changed.

### Exact pinned platform-object and ISR-wrapper compile

Workflow run [51883044714](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883044714) completed **SUCCESS** using the pinned open PI32v2 LLVM 23.1.7-2 compiler. It fetched and verified exact upstream Dinghy commit `14cda7a85d867d9fce7fdc1359b811866cad360e`, then compiled the complete `firmware/src/dinghy.c` translation unit (which includes `platform.c`, USB, UART MIDI and the app) and the actual `firmware/hal/fm1_isr.S` wrappers for `-mcpu=ac791n -Os`. It retained the target object, symbol table, undefined-symbol list and disassembly as artifact [17886865668](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883044714/artifacts/17886865668).

The object symbol table and disassembly identify:
- `fm1_timer5_irq`, `usb_poll`, `fm1_alnk0_irq`, `midi_poll`, and `midi_send` as separate target functions;
- `midi_in_q`, `mi_w`, `mi_r`, `midi_out_q`, `mo_w`, and `mo_r` as distinct queue/index storage;
- USB MIDI input writes the input slot before advancing `mi_w`; the TRS parser runs in the same TIMER5 ISR context;
- `midi_poll` reads the input slot before advancing `mi_r`;
- `midi_send` writes the output slot before advancing `mo_w`;
- `usb_poll` reads the output slot before advancing `mo_r`;
- both ISR wrappers save `psr/rets/reti` and `r3-r0`, call the corresponding C ISR, restore state, execute `csync`, then `rti`.

This confirms the actual code-generation shape for the pinned upstream translation unit under this open compiler, rather than only the isolated ring probe. The Dinghy object has only the expected unresolved startup/linker symbols (`_bss_*`, `_data_*`, `_pool_*`, `_rt_*`, stack bounds, `fm1_fatal_stubs`, `isr_alnk0`, `isr_timer5`); the current workflow now also rejects divide/modulo and atomic runtime helpers in that object.

### Interrupt-priority interpretation

The pinned Dinghy HAL assigns ALNK0 priority 3 and TIMER5 priority 4. JieLi's AC79 SDK documentation states that interrupt priorities 1–7 are ordered with larger values having higher priority, and repeats that rule in the `request_irq` API reference. Thus TIMER5 > ALNK0 is consistent with the platform's stated nesting design: TIMER5 can preempt the audio render. The open RTICX PI32v2 runtime documentation independently describes the controller as deferring equal/lower-priority interrupts while higher-priority interrupts may nest.

**Evidence boundary:** the official SDK documentation establishes priority ordering; the pinned source establishes the configured values; the target object establishes the emitted C/ISR-wrapper code. The app ELF link is now separately documented below. This is not proof of every silicon corner case under interrupt load, nor a measurement of worst-case nested ISR latency. The compiler barrier emits no hardware instruction; do not describe it as a hardware memory fence. A silicon timing/atomicity test remains separate.


### S-760 app/platform integration compile and freestanding formatting

The actual `firmware/fm1/s760_fm1_app.c` was next compiled in a generated unity wrapper that includes the exact pinned Dinghy `platform.c` first and the S-760 app second, with the app's `LCD_IDLE` callback wired. The first compile exposed a real link dependency: `snprintf` was unresolved because the Dinghy base intentionally supplies no libc. The initial attempt also caught a prototype mismatch between a generic `size_t` string-header stub and Dinghy's freestanding `unsigned` memory routines; the final app no longer depends on that header.

Correction:
- Added `firmware/fm1/s760_format.h`, a bounded formatter for only the app's required `%u`, `%d`, `%c`, `%%`, `+` and zero-padding/width formats.
- Replaced all app `snprintf` calls with `s760_format` and removed `stdio.h`.
- Removed the app's `string.h` dependency and replaced its one `memset` use with a small local zeroing loop.
- Added `tests/s760_format_test.c` for field widths, signs, character output, literal percent and destination truncation; included it in `tests/run_s760_pcm_tests.sh`.

Exact validation at workflow head `598435a7700e191489522c9847949963a00a13e8`:
- PI32v2 target app/platform compile and undefined-symbol gate: [run 51883589342](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883589342) **SUCCESS**.
- Host strict C99, benchmark, ASan/UBSan and formatter regression: [run 51883589417](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883589417) **SUCCESS**.
- Retained target evidence: artifact [17886319866](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883589342/artifacts/17886319866).

The S-760 app/platform object has no unresolved `snprintf`, 64-bit divide/modulo or atomic runtime helper. Before linking, its remaining undefined names were only expected linker/startup symbols (`_bss_*`, `_data_*`, `_pool_*`, `_rt_*`, stack bounds, `fm1_fatal_stubs`, `isr_alnk0`, `isr_timer5`). The following section supersedes this compile-only milestone with the linked ELF and memory-region audit.


### S-760 app ELF link and first linker-region budget — 26 Dec 2026

The compile-only app object was advanced to a real application ELF link using the pinned Dinghy 0.6.1 startup and linker inputs:
- upstream `firmware/crt0.S`, `firmware/hal/fm1_vec.S`, and `firmware/hal/fm1_isr.S`;
- the generated unity translation unit containing pinned `platform.c` followed by the S-760 app;
- upstream `firmware/app.ld`;
- open PI32v2 LLVM 23.1.7-2, AC791N target.

Push workflow run [51883820362](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883820362) and PR validation [51883824869](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883824869) completed **SUCCESS**. The final linked ELF has no undefined symbols. A linker map, section table, ELF, symbols and disassembly are retained in artifact [17886322828](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883820362/artifacts/17886322828).

The new CI memory-region gate parses the linked section table and rejects any region overflow. Measured current S-760 UI/MIDI app image:

| Region | Used | Budget | Utilization |
|---|---:|---:|---:|
| XIP image extent | 32,708 B | 581,564 B | 5.62% |
| RAM (.data + alignment + .bss) | 16,900 B | 98,304 B | 17.19% |
| RAMTEXT | 2,948 B | 24,576 B | 12.00% |
| POOL | 30,720 B | 344,064 B | 8.93% |

Sections: `.text` 29,752 B; `.ram_text` 2,948 B; `.data` 8 B; `.bss` 16,868 B; `.pool` 30,720 B; `.noinit` 76 B. Linker-reserved stacks are 24,320 B user stack and 7,936 B supervisor stack, each preceded by a 256-byte guard band.

**Scope boundary:** this is a successful link of the current S-760 UI/MIDI app slice against the pinned Dinghy platform and memory map. Its `app_audio()` remains deliberately silent; the separately compiled portable PCM engine is not yet integrated into this linked app, and the sample storage/prefetch layer is not present. The link uses the open PI32v2 LLVM package, not the proprietary JieLi toolchain used by upstream `build.py`; it does not produce the installable `.fwsc` package (which also needs the vendor SDK/boot assets). No firmware was flashed. Stack high-water, nested ISR worst-case latency and physical hardware behavior remain unmeasured.

Host validation at the same linked-image HEAD: [run 51883824846](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51883824846) **SUCCESS** (strict C99, deterministic benchmark, ASan/UBSan and formatter regression).


### PCM engine target-link probe and pre-integration concurrency gate — 26 Dec 2026

A separate non-executed target link probe was added at `tests/s760_pcm_link_probe.c`. It retains the PCM engine's `init`, ownership-aware Note On, render, handle-based Note Off and active-voice APIs in a dedicated ELF linked with the pinned Dinghy platform and `app.ld`. The probe function is retained by the linker but is **never called by the S-760 app**.

- PI32v2 push link and memory gate: [run 51884153878](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884153878) **SUCCESS**.
- Host regression suite: [run 51884137828](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884137828) **SUCCESS**.
- PCM link-probe ELF, map, symbol table and disassembly: artifact [17887545086](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884153878/artifacts/17887545086).

The linked probe has no undefined symbols. Its XIP image extent is 34,932 B versus 32,708 B for the UI/MIDI-only app ELF; RAM, RAMTEXT and POOL remain 16,900 B, 2,948 B and 30,720 B respectively. The target link therefore confirms that the current PCM engine APIs can resolve against the pinned Dinghy platform runtime and fit the present linker regions. It does **not** establish that the engine is integrated into the live app or that rendering meets the real-time budget.

### PCM integration must remain audio-ISR-owned

The pinned `platform.c` startup order is material: it calls `fm1_audio_init()`, starts TIMER5, enables interrupts, and only then calls `app_main()`. The audio ISR can therefore execute before the app's main-loop initialization code. Do not initialize a mutable PCM engine for the first time in `app_main()`; use static initialization or a one-time initialization owned by the first audio callback.

The PCM engine API mutates voice state in `note_on_owned`, `note_off_handle`, `all_notes_off` and `render`. It is not a main-loop/audio-ISR concurrent API. Before live integration:
1. Make the audio ISR the sole owner of `s760_pcm_engine_t` and per-key voice handles.
2. Send Note On/Off, channel panic and key-release commands from the main loop through a bounded SPSC command queue; the audio ISR drains it at block start.
3. Publish a compact aligned 32-bit active-voice snapshot (and, later, active sample-slot mask) from the audio ISR. Do not call `s760_pcm_active_voices()` concurrently from the main loop while the ISR mutates the engine.
4. Keep each sample descriptor and backing PCM buffer immutable/pinned while any voice or queued command can reference it. Cache eviction must wait for both active voices and pending references to clear.
5. Replace the current `s760_voices_silent() { return 1; }` placeholder with a gate requiring zero active/releasing voices and an empty command queue before flash erase or backup writes.
6. Measure worst-case 1–4 voice render time and nested TIMER5/ALNK0 stack use before enabling audible playback.

The current S-760 app still has a silent `app_audio()`; the separate PCM link probe is compile/link evidence only. No PCM note commands, sample buffers or audio rendering have been activated in the firmware app.


### Bounded main-loop → audio-ISR SPSC command queue — 26 Dec 2026

A standalone queue primitive was added without wiring it into live audio:
- `firmware/common/s760_audio_cmd.h` / `.c`: fixed 64-entry ring, 8-byte command records, aligned 32-bit monotonic read/write indices, compiler publication barriers, dropped-command counter and a release-overflow panic latch.
- `tests/s760_audio_cmd_test.c`: FIFO/payload, empty/full, release-overflow panic, index wraparound and invalid-argument tests. The panic latch is consumed **after** draining the queued commands so the resulting all-notes-off is applied last.
- `tests/s760_audio_cmd_link_probe.c`: retains the queue API in the separate target link-probe ELF; it is not called by the S-760 app.

Validation:
- Host strict C99, benchmark and ASan/UBSan: [run 51884541080](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884541080) **SUCCESS**.
- PI32v2 target object and PCM+queue link/memory gate: [run 51884554767](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884554767) **SUCCESS**.
- Retained target object, queue disassembly, ELF, linker map and symbols: artifact [17886578024](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884554767/artifacts/17886578024).

The target queue object has no undefined symbols. Disassembly shows the 8-byte slot written before the 32-bit write-index store; the consumer copies the slot before advancing the read index. The empty compiler barriers emit no hardware instructions and are not hardware fences.

The PCM+queue link-probe ELF uses 17,428 B RAM (including 528 B for the queue), 30,720 B POOL, 2,948 B RAMTEXT and a 35,252 B XIP image extent. All regions remain within the pinned Dinghy linker-script budgets.

This queue is a tested building block only. It is not yet connected to `app_audio()`, local-key routing, MIDI receive routing or sample-slot ownership. The app remains silent. The audio ISR must own the PCM engine and key voice handles; main-loop code must only enqueue commands. The app's flash-write silence gate remains a placeholder until active-voice snapshots, queue-empty checks and sample-buffer pinning are implemented.


Exact current PR HEAD `6fc874c73b42c26702b7d4d3c155d0e5809680b6` was revalidated after the audit-document update: PI32v2 target workflow [run 51884651017](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884651017) **SUCCESS** and host workflow [run 51884651020](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51884651020) **SUCCESS**. The target code/queue disassembly evidence is from code HEAD `ee53cef7e11c0f0582ef7641f0e814c294fff9fb`; the later change to `6fc...` was documentation only.


### S7PG v1 page parser, Dinghy slot-load chain and 8-slot RAM budget — 26 Dec 2026

The sample packer/firmware boundary now has a strict C parser:
- `firmware/common/s760_sample_page.[ch]` parses the 44-byte `S7PG` v1 header and mono PCM16-LE payload.
- It requires the exact 16,372-byte maximum payload boundary from Dinghy's 16 KiB slot minus the 12-byte outer record; `pcm_bytes == frames * 2), nonzero sample rate/frame count, valid root key, exact v1 flags and a 2-byte-aligned PCM pointer.
- The five raw 24.8 start/sustain/release fields are preserved and range-checked against the sample frame count. They are **not** translated into active PCM loop points; the resulting `s760_pcm_sample_t` has looping disabled until Roland loop-mode semantics are resolved.
- `tools/s760_sample_pack.py` now applies the same raw loop-field bounds, with regression tests for negative and beyond-end values.
- The packer and target wrapper agree on S-760 `STORE_MAGIC = 0x30363753`; this overrides Dinghy's generic default and keeps the S-760 slot records distinct.

The target link-probe wrapper now retains a non-executed outer-to-inner load path: read the 12-byte record header with Dinghy `st_read()`, validate `SLOT_MAGIC ^ STORE_MAGIC` and payload length, call Dinghy `slot_load()` (including its CRC32 verification), then call `s760_sample_page_parse()`. The function is linked but never invoked; no flash was read or written during this validation.

Eight aligned payload buffers were added to the separate link-probe ELF in `.pool`:
- Per slot: 16,372 B.
- Eight slots: 130,976 B (127.9 KiB).
- Existing Dinghy pool: 30,720 B.
- Combined pool use: 161,696 / 344,064 B (47.0%), leaving 182,368 B.

Exact-head target and host validation on `af009676569b05f7018cb754e5855121cea0e2f6`:
- PI32v2 target link, outer slot-load chain, parser/PCM/queue link and memory-region gate: [run 51885357811](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51885357811) **SUCCESS**.
- Host strict C99, sample-page parser tests, sample-packer tests, benchmark, ASan/UBSan: [run 51885361991](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51885361991) **SUCCESS**.
- PR target validation: [run 51885362000](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51885362000) **SUCCESS**.

The combined PCM/queue/page-parser/slot-loader probe ELF has no undefined symbols and fits: RAM 17,428 B, POOL 161,696 B, RAMTEXT 2,948 B, XIP extent 35,852 B. The eight buffers are only present in the audit ELF; they are not yet part of the live S-760 app. The live app remains silent, and sample-slot selection, real buffer publication/pinning, cache eviction, audio command dispatch and playback remain unimplemented.


Exact current PR HEAD `1b4bd80c13fcbb86fc842522be90ee382b41fc59` was revalidated after the audit-document update: PI32v2 slot-load/PCM/parser/queue link and memory gate [run 51885461642](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51885461642) **SUCCESS**; host parser/packer/PCM/queue suite with benchmark and ASan/UBSan [run 51885461664](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51885461664) **SUCCESS**. The target log confirms `s760_slot_load_link_probe`, the eight `.pool` buffers and the 161,696 B POOL budget in the linked probe ELF.

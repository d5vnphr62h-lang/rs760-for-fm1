# FM-1 hardware audit and S-760 firmware integration

Date: 2026-12-20

Status: research-backed implementation constraints; first application slice committed separately. No firmware was built or flashed.

## 1. Confirmed FM-1 hardware envelope

| Area | Finding | S-760 consequence |
|---|---|---|
| SoC | JieLi AC791N / WL82 family, 32-bit PI32v2, dual core | Use the FM-1 toolchain/base firmware; do not assume a generic ARM SDK. |
| CPU | 360 MHz under V15 bootloader; V16 bootloader has been measured handing off at 320 MHz | Budget DSP against the lower 320 MHz case. |
| SRAM | 578 KB stated by SDK; common firmware RAM window 512 KB; no external RAM | A full 24-voice multi-sample sampler is not a realistic RAM-resident design. Stream/segment sample data and use compact voice state. |
| Flash | 1 MiB SPI NOR; at least two JEDEC IDs seen: Puya `856014` and UC25HQ80 `B36014` | Must support both flash IDs and preserve the update/settings/data sectors. Do not assume one flash vendor. |
| Display | 240×240 ST7789-class colour TFT, RGB565, SPI1 | The UI can use the full square panel; this is not the S-760's 160×64 monochrome LCD. |
| Panel input | 27 note keys (F3–G5), 14 buttons, 7 rotary encoders, MASTER pot | Keep all 27 keys as musical input. Encoders are relative, not absolute. |
| Encoder push | No push switches on the seven encoders | Do not implement push-to-confirm. Use SEL and physical buttons. |
| Audio | Stereo ALNK0/I2S-style DMA output, typically 44,117.6 Hz; community bases commonly render 128 or 256-frame blocks | Audio callback has a hard deadline; keep display, storage and MIDI parsing out of the audio interrupt. |
| USB | Device-mode USB; USB-MIDI and USB audio are available in open firmware bases | USB-MIDI is the first reliable host link. |
| MIDI DIN | TRS MIDI input via UART is documented; output support depends on firmware/board routing | Do not promise DIN MIDI OUT until verified on the selected base. |
| Bluetooth | Bluetooth 5.0 hardware; BLE MIDI support depends on firmware stack and RAM | Treat BLE MIDI as a later optional transport, not a prerequisite for the first sampler build. |

Sources:
- FM-1 Developers' Wiki, Hardware Overview: https://fm1-dev.github.io/wiki/Hardware-Overview.html
- Display: https://fm1-dev.github.io/wiki/Display.html
- Controls: https://fm1-dev.github.io/wiki/Controls.html
- Audio Output: https://fm1-dev.github.io/wiki/Audio-Output.html
- M-VAVE FM1 Open source and SDK overview: https://github.com/m-vave/fm1_open
- Official FM1 Open forum announcement and build requirements: https://forum.m-vave.com/topic/4

The community wiki is an independent reverse-engineering reference, not a manufacturer guarantee. Values marked as measured or disputed in that wiki must remain tagged as such in engineering decisions.

## 2. Important screen and control details

- Display is 240×240 RGB565. The green/black S-760 visual language is a software palette over a colour panel.
- The panel is driven over write-only SPI1. Avoid full-screen redraws at high frequency; redraw changed regions and keep waveform views paged/low-rate.
- Newer units may require the full M-VAVE ST7789 initialization table. A short generic ST7789 init can produce washed-out colours or a blank panel. Some units with the newer UC25HQ80 flash use the newer panel, but the two are not perfectly correlated.
- The seven encoders are quadrature/relative; no push switch is present. Encoder detent decoding differs across units/base implementations, so use the selected base's tested driver.
- The 27-note keyboard is F3 to G5. There are no independent velocity sensors in the key switches; community firmware can estimate velocity/pressure on some keys using ADC/LED-line techniques, but that is optional, uneven across the range and not a baseline guarantee.
- Button matrix scan and LED multiplexing share hardware. Do not bypass the base firmware's panel driver or scan timing.
- The MASTER control is an ADC pot, not one of the seven encoders.

## 3. Firmware base decision

The first application slice in `firmware/fm1/s760_fm1_app.c` targets the small application contract documented by the Dinghy/Felucca-family platform API:

https://github.com/Wesleyx88/mvave-fm1-diy/blob/main/docs/API.md

That API exposes:
- `fm1_in.notes` for the held 27-key bitmask;
- `fm1_input_edges()` for button press/release edges;
- `fm1_enc_take()` for relative encoder detents;
- `lcd_fill()`, `draw_text_box()`, and the 240×240 RGB drawing API;
- `midi_get()` / `midi_send()`;
- `settings_load()` / `settings_save()`;
- `app_main()` and `app_audio()` callbacks.

This is a concrete app-level implementation target, not a claim that the current S-760 repository already contains the Dinghy platform. The platform source, build scripts, toolchain and its licensing obligations still need to be integrated deliberately. The official M-VAVE FM1 Open project is another possible base, but its firmware build requires the matching source+SDK kit and JieLi PI32v2 Windows toolchain; its underlying sound engine is a binary SDK. We should not mix base-firmware APIs or copy platform code between projects without a licensing and compatibility review.

## 4. First code slice: what is implemented

File: `firmware/fm1/s760_fm1_app.c`

Implemented in this slice:
- S-760 mode state: Performance, Patch, Partial, Sample, Disk, System.
- Initial Performance Part table with 32 Part entries, each with MIDI channel, Patch assignment, output, level, pan and enable flag.
- Placeholder Patch/Partial/Sample object records to establish the type boundaries.
- S-760 green/charcoal palette on the actual RGB565 display.
- Performance Play screen and clearly labelled placeholder pages for Patch, Partial, Sample, Disk and System.
- 27 physical keys remain musical input; note-on/off is sent on MIDI channel 1, with octave transpose applied only to the audition note.
- Seven relative encoders are consumed using the platform API; SELECT changes Part, PRESETS changes Patch, four knobs edit visible Part/Partial values.
- HOME, EDIT, SEL, ENV, LFO, GLO, FX, SAVE and OCT± have initial functions.
- USB-MIDI input is monitored without echoing received notes back out.
- Small settings record persists octave, selected Part and master setting through the platform settings API.

Not implemented yet:
- PCM sample playback, sample decoding, loop interpolation, voice stealing and envelopes in the audio callback.
- Roland SMT crossfade/mix processing, TVF, TVA, LFO DSP and key/velocity zone selection.
- Real 32-Part polyphony; S-760's 24-voice figure is a reference target, not yet an FM-1 capacity claim.
- Disk/Volume object persistence, sample bank import/export and storage allocator.
- BLE MIDI and bidirectional USB/BLE ownership/echo policy beyond the current monitor-only MIDI input.
- Full S-760 Patch/Partial/Sample editor and waveform rendering.
- Audio callback performance measurement, host tests, target build and hardware verification.

The current `app_audio()` callback is intentionally silent. This prevents a placeholder oscillator from being misrepresented as the S-760 sampler. The first implementation milestone is UI/control/MIDI bring-up; the next milestone must be the sample voice engine and storage path.

## 5. Memory and DSP strategy

S-760 reference architecture can expose up to four mono samples (or two stereo pairs) in a Partial and a 24-voice reference polyphony. FM-1's SRAM is far smaller than a workstation sampler's sample memory. Therefore:

1. Keep sample audio out of the main SRAM pool where possible; use flash/host-backed sample storage and bounded streaming/cache windows.
2. Keep voice state compact: sample cursor, loop state, pitch increment, envelope state, filter state and object indices.
3. Render in the platform's actual audio block size and measure worst-case time. Do not assume the block size across different bases.
4. Prioritize a smaller number of clean voices with correct note lifecycle over a nominal 24-voice count.
5. Add SMT, interpolation and filters incrementally, each with host tests and worst-case cycle measurements.
6. Never erase/write flash from the audio callback. Settings and sample-bank writes must be scheduled outside real-time rendering.
7. Do not assume a microSD slot. The standard FM-1 has no user SD slot; any storage expansion is a separate hardware modification and is not part of this design.

## 6. Controls policy for the S-760 adaptation

| FM-1 control | First mapping |
|---|---|
| 27 keys | Always musical note input; audition selected Part/Patch/Partial |
| HOME | Performance Play |
| EDIT | Cycle S-760 operating mode in this first navigation slice |
| SEL | Select next Part (temporary; later becomes contextual confirm/focus) |
| SELECT encoder | Select Part |
| PRESETS encoder | Select Patch |
| KNOB1–KNOB4 | Edit four visible values for the active page |
| ENV | Partial / envelope context |
| LFO | Partial / LFO context |
| GLO | System |
| SAVE | Explicit settings save only in this first slice; object save comes later |
| OCT− / OCT+ | Transpose audition keyboard, never key-zone data |
| FX | Reserved utility route; no fake effects engine is created |
| ALGORITHM encoder | Reserved until a real S-760 operation is assigned |
| ARP / SEQ / PLAY / REC | Not assigned to core S-760 sampler functions in this first slice |

## 7. Build and safety gates

Before calling this a firmware build:
- Select and pin one base firmware revision and its exact platform API.
- Integrate the app file into that base's application entry point.
- Resolve the repository's existing license with the platform's GPL/MPL and any binary SDK exceptions; do not change the repository licence without approval.
- Build for both V15 and V16 bootloader handoff assumptions where supported; at minimum budget for the V16 320 MHz clock.
- Verify flash IDs `856014` and `B36014`, update staging, settings sector and sample-data boundaries.
- Run host tests and static/build checks.
- Verify screen initialization on both early and newer FM-1 panels.
- Verify key note-on/off, MIDI channel, encoder direction, settings save and watchdog behavior.
- Measure audio worst-case execution time before enabling sample playback.
- Only after a reviewed build and explicit authorization should a physical flash be considered.

No merge to `main`, no firmware flashing and no licence change are part of this work.

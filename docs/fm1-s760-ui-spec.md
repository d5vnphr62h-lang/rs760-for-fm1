# FM-1 / Roland S-760 user-interface specification

Status: initial design proposal; no firmware or hardware changes.

## Design objective

The FM-1 display and physical controls are the primary instrument interface. The browser webplayer is a companion/control surface and test harness. Both must present the same S-760 object model and parameter state.

The UI must feel like a compact, modernized S-760 operating environment, not a generic synth dashboard. Preserve the Roland hierarchy:

`Volume → Performance → Patch → Partial → Sample`

Keep the original S-760's six operating domains recognizable:
- Performance
- Patch
- Partial
- Sample
- Disk
- System

The FM-1's physical constraints take precedence over copying the S-760 rack unit's 160×64 LCD.

## Evidence and reference images

The original S-760 front panel establishes the visual vocabulary: black chassis, white legends, green monochrome LCD, dedicated mode labels, six function keys, central Value/Menu encoder, navigation and command keys.

Reference images (external links; do not copy image binaries into this repository without permission):
- S-760 front panel and LCD: https://cdn.syntaur.com/images/models/rolands760/S760b.jpg
- S-760 control panel close-up: https://medias.audiofanzine.com/images/normal/roland-s-760-5371889.jpg
- S-760 Performance screen: https://medias.audiofanzine.com/images/normal/roland-s-760-6753694.jpeg
- Roland Owner's Manual: https://static.roland.com/assets/media/pdf/S-760_OM.pdf
- Official technical specifications: https://support.roland.com/hc/en-us/articles/201947519-S-760-Technical-Specifications

## Visual language

- FM-1 hardware shell: charcoal / near-black, white labels, restrained grey separators.
- Screen: S-760-inspired dark field with a muted green/amber monochrome information palette as an optional theme; maintain high contrast and avoid decorative gradients.
- Use compact typography, fixed alignment, clear selection cursor and page title.
- Distinguish editable values from status, navigation and read-only information.
- Use bars, small tables and compact envelope/zone graphics only where they communicate real S-760 parameters.
- Do not use a permanently visible diagnostics panel over the playable keyboard.
- Avoid tiny text that becomes illegible on the physical display. Webplayer may scale the same information architecture, not invent extra functions.

## Screen composition proposal

Target: the FM-1's small display, treated as a constrained viewport. Confirm the exact panel resolution, safe area, orientation and pixel density from the device SDK before implementation.

A screen is divided into five stable regions:

1. **Header (about 12%)** — current mode, object name/ID, modified marker and MIDI/audio status.
2. **Context path (about 10%)** — compact hierarchy breadcrumb, e.g. `VOL 01 > PERF 03 > PART 01 > PATCH 12`.
3. **Main work area (about 55%)** — mode-specific data, parameter list, key-zone view, SMT, waveform/loop or Part table.
4. **Value/focus strip (about 10%)** — selected parameter, current value and encoder action.
5. **Soft-action footer (about 13%)** — up to three context actions, mapped to physical controls where possible.

The percentages are layout guidance, not fixed pixel requirements. The renderer must adapt to the actual display geometry and font metrics.

## Primary home / Performance Play page

The default screen should be Performance Play, reflecting the S-760's live operating model.

Show:
- Performance name and number.
- Selected Part (1–32 in the reference model).
- MIDI channel and receive state.
- Assigned Patch name/number.
- Part level, pan and output assignment.
- Compact activity/voice indicator.
- Current selection/focus and available actions.

Do not attempt to show all 32 Parts simultaneously on the small screen. Show one selected Part with a compact neighboring-Part overview or a paged list. The webplayer can show a larger 32-Part overview while retaining the same selected Part and values.

Suggested compact layout:

```
PERFORM 03  LIVE  MIDI IN
VOL 01 > PERF 03
PART 01 / CH 01
PATCH 012  Bass Pick
LEV 108   PAN C   OUT A
[Part activity / voice meter]
PART-  SELECT  PATCH  EDIT
```

## Mode navigation

The S-760's six modes remain the top-level navigation model. Use the FM-1's physical controls to enter and move between them; the display always identifies the active mode.

| S-760 mode | FM-1 navigation proposal | Main screen purpose |
|---|---|---|
| Performance | PRESETS or SELECT short-press/context menu | Select Performance; edit Parts, MIDI channels, level, pan, output and EQ |
| Patch | EDIT, with mode selection | Patch composition, Partial key zones/splits and controller response |
| Partial | ENV / LFO / ALGORITHM context pages | SMT, sample balance, TVF, TVA, envelopes and LFO |
| Sample | EDIT context page from Partial/SMT | Sample selection, start/end, loop, root key, tuning and waveform |
| Disk | SAVE and PRESETS context | Volume/object load-save, import/export and storage status |
| System | GLO | MIDI, audio, display, connectivity, resource and system settings |

This is a proposed FM-1 mapping, not a claim that the original FM-1 labels are equivalent to Roland's controls. Exact button events and long-press behavior must be confirmed from the FM-1 SDK/firmware before binding.

## Physical control policy

### Piano keys

All 27 physical piano keys are always musical input. Never repurpose them as menu shortcuts, soft keys, numeric entry or navigation controls. In edit modes they audition the current sound/selected Partial using the appropriate MIDI channel. UI navigation must not steal Note On/Off events.

### FM-1 buttons

| Physical control | Proposed S-760-oriented role |
|---|---|
| HOME | Return to Performance Play / safe home page |
| SEL | Confirm or focus the highlighted object/field |
| SELECT encoder | Move cursor/object selection; press to confirm if hardware supports it |
| EDIT | Enter contextual edit page for selected object |
| GLO | Open System/global settings |
| SAVE | Save working buffer/object; require confirmation for destructive overwrite |
| PRESETS | Select Performance/Patch preset context; label must reflect current selection level |
| MASTER encoder | Master output level only; do not overload with data selection |
| KNOB1–KNOB4 | Adjust the four visible/assigned parameters; screen labels must always show mapping and values |
| ENV | Jump to TVA/TVF envelope page for selected Partial |
| LFO | Jump to Partial LFO page |
| ALGORITHM | Context action for SMT/Partial structure only if supported by the hardware control event; otherwise use it as an edit-page selector |
| FX | Open output/EQ or effect-related page only if an implemented S-760-equivalent function exists; do not invent an FX engine |
| OCT-/OCT+ | Transpose audition keyboard; must not silently alter Patch key zones |
| ARP / SEQ | Reserved for later optional FM-1 utilities; not part of core S-760 emulation unless explicitly enabled as auxiliary functions |
| PLAY/STOP | Start/stop audition or sequencer only when that function is active; never interrupt normal sampler note handling |

Short-press, long-press, encoder push and button combinations remain provisional until confirmed against the official FM-1 SDK and physical behavior.

## Mode-specific screen content

### Performance
- Performance selector and 32-Part model.
- Selected Part, MIDI channel, Patch assignment, level, pan, output.
- Performance EQ/output routing and MIDI receive filters.
- Live activity and MIDI monitor entry.

### Patch
- Patch name and number.
- Key-zone/split map across the 27-key audition range, with clear indication that this is a preview of the full MIDI key range if the engine supports more than 27 notes.
- Partial assignments per zone.
- Velocity ranges and controller response.
- Selected zone editing.

### Partial
- Partial identity and parent Patch/zone.
- Sample Mix Table with up to four mono sample slots (or two stereo sample pairs, subject to engine implementation).
- Per-slot sample, level, balance/pan and velocity selection/crossfade.
- TVF, TVA, envelopes and LFO pages.
- A compact signal-flow indicator.

### Sample
- Sample name and metadata.
- Waveform overview where feasible.
- Start/end and loop start/end markers.
- Loop mode, original key, fine tune, playback rate and memory use.
- Audition action that does not consume or repurpose the 27 keys.

### Disk / Volume
- Current Volume and storage backend.
- Object list with hierarchy and reference counts.
- Load/save/import/export status.
- No SD-card assumption: storage must target the actual FM-1 internal memory and/or supported host storage abstraction.

### System
- MIDI input/output and channel filters.
- USB/BLE connection status and bidirectional event counters.
- Audio output, master level and sample-rate/resource information.
- Display and control calibration.
- Diagnostics must be collapsible and must never obscure the keyboard in the webplayer.

## Encoder and parameter-edit interaction

- One selected field at a time; the screen must show its full label and value.
- Encoder rotation changes the focused value with defined step sizes and bounds.
- Encoder press toggles focus/confirm only if supported by the device.
- KNOB1–KNOB4 map to the four most relevant visible parameters on the current page; their assignments are printed on-screen.
- Parameter changes update the same canonical engine state used by the webplayer and firmware.
- Provide undo/revert or an explicit working-buffer model before committing changes.
- SAVE commits; it must not silently overwrite protected factory slots or unrelated objects.

## Webplayer relationship

The webplayer mirrors the FM-1 display and hardware layout:
- Same six modes, hierarchy breadcrumb, selected object and parameter names.
- Same 27-note musical keyboard, always musical input.
- Same encoder/button semantics and context labels.
- Same MIDI event model, ownership, echo prevention and resynchronization.
- USB/BLE bidirectional transport is feature-detected; browser limitations on iOS must not be hidden or worked around with fictitious Web MIDI support.
- Web-only expanded views (e.g. 32-Part overview or detailed waveform) are permitted as secondary panels, but they must reflect the same engine state and never redefine the instrument model.

## Implementation stages and acceptance tests

1. Confirm FM-1 display geometry, SDK button identifiers, encoder events, key scan and available framebuffer/UI APIs.
2. Build static screen renderer and navigation state machine before implementing detailed editing.
3. Implement Performance Play as the first fully functional screen.
4. Add Patch and Partial navigation and read-only object graph display.
5. Add editing controls with bounds, dirty state, undo/revert and save protection.
6. Add Sample waveform/loop pages after sample storage and playback are stable.
7. Mirror all pages in the webplayer.
8. Test hardware-to-screen and screen-to-engine state consistency.

Acceptance:
- Every page shows the current S-760 mode and object path.
- All 27 keys always send musical Note On/Off and velocity events.
- No menu navigation steals, duplicates or leaves stuck notes.
- Every physical encoder/button action has visible feedback.
- Every visible parameter maps to a real engine parameter; no decorative or fictitious controls.
- The webplayer and firmware show matching values and selection state.
- Performance, Patch, Partial and Sample navigation preserve object references.
- Diagnostics never block the playable keyboard.
- No flash operation is part of this design task.

## Open hardware questions

- Exact physical display resolution, orientation and safe-area dimensions.
- Available framebuffer, color depth and rendering APIs.
- Actual hardware event identifiers for every key, button and encoder.
- Whether encoders have push events and whether buttons support reliable long-press.
- Available RAM/flash budget after firmware and sample engine allocation.
- Whether USB host/device and BLE MIDI can operate simultaneously on this firmware target.

These must be answered from the FM-1 SDK and firmware source, not guessed from product photographs.


## Historical S-760 display palette (approved design direction)

### Historical basis

Roland specifies the S-760's built-in display as a 160×64 backlit LCD. Period product photographs and contemporary reviews show a green-tinted illuminated monochrome display on the black front panel. The original interface is fundamentally a compact text/graphics instrument display, not a modern full-colour GUI. The palette below is a modernized interpretation of that historical LCD and chassis, not a claim that the original panel used these exact RGB values.

References:
- Roland official specifications (160×64 backlit LCD): https://support.roland.com/hc/en-us/articles/201947519-S-760-Technical-Specifications
- Contemporary Electronic Musician review describing the green backlit LCD: https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1994/Electronic-Musician-1994-07.pdf#page=116
- Roland S-760 historical advertising photograph showing green display: https://www.worldradiohistory.com/Archive-All-Audio/Mix-Magazine/90s/95/Mix%201995-01.pdf#page=36
- S-760 hardware / LCD replacement notes describing the original greenish hue: https://llamamusic.com/s50s550/sinfo.html

### Decision: classic green phosphor / LCD on charcoal

Use a restrained green monochrome palette inspired by the original backlit LCD, surrounded by the S-760's black hardware. Avoid mint green, turquoise, neon cyberpunk green, gradients and multicolour dashboard styling.

| Token | Hex | Purpose |
|---|---|---|
| `s760-shell` | `#111412` | FM-1 chassis / outer bezel, near-black charcoal |
| `s760-screen-bg` | `#07130D` | Main display background, deep green-black |
| `s760-screen` | `#10251A` | Subtle screen field / inactive area |
| `s760-primary` | `#A8C9A0` | Primary LCD text and active graphics, muted phosphor green |
| `s760-bright` | `#D5E8C9` | Selected item, cursor and critical values |
| `s760-dim` | `#64836A` | Secondary labels, inactive grid and separators |
| `s760-grid` | `#294332` | Waveform grid, key-zone divisions and table rules |
| `s760-warning` | `#D6B66C` | Warnings / unsaved changes only; muted amber, used sparingly |
| `s760-error` | `#D98278` | Error / invalid state only |
| `s760-panel-label` | `#E0E3DC` | Physical-style white/grey legends on charcoal |
| `s760-control` | `#292E2B` | Knobs, buttons and inactive controls |

The dominant screen combination is `#07130D` background with `#A8C9A0` text. Use `#D5E8C9` only for the current cursor, selected row, active Part, key-zone focus or primary value.

### Semantic colour rules

- **Green** means normal/active instrument data, selected sound path, active Part or valid parameter.
- **Bright pale green** means current focus or selected/editable value.
- **Dim green** means inactive labels, secondary metadata and disabled controls.
- **Amber** means unsaved/dirty state, caution or an operation requiring confirmation. It is not a general accent.
- **Muted red** means error or invalid operation only.
- Do not use colour alone to communicate state; pair it with labels, symbols or cursor shape for visibility and colour-vision accessibility.
- Waveforms and envelopes use primary green; loop markers and selection windows use bright green; grid and inactive regions use dim green.
- Key-zone maps use green outlines and labels, not a rainbow of zone colours. Distinguish zones by boundary lines, labels and selected-state inversion.
- Performance Part activity uses a small monochrome meter; no decorative LED rainbow.

### Webplayer and physical screen consistency

The webplayer should reproduce the same palette and contrast relationships as the FM-1 screen. The webplayer may use larger typography and more whitespace, but must not switch to a different visual identity. The physical FM-1 chassis remains charcoal/black with white legends; the display remains green monochrome-inspired.

Provide one optional high-contrast accessibility setting that brightens text and separators without changing semantic colours. Do not provide multiple competing themes in the first implementation.

### Palette acceptance checks

- Main text remains readable at the actual FM-1 viewing size and brightness.
- Selected row/cursor is immediately distinguishable from ordinary text.
- Warnings and errors remain rare and semantically consistent.
- Waveform, loop points, envelopes and key zones remain distinguishable without relying on hue alone.
- The webplayer screenshot and physical display use the same token values.
- No mint green, turquoise accent, purple, blue or decorative gradient is introduced into the classic S-760 theme.

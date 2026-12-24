# FM-1 Control Assignment & S-760 Menu Architecture

**Status:** Proposed control/UI contract — pending physical MIDI trace verification  
**Project:** Roland S-760 × M-VAVE FM-1  
**Target branch:** `work/s760-midi-autolearn-alpha-0.1`  
**Parent specification:** `docs/MIDI_LEARNING_SPEC.md`  
**Hardware rule:** 27 piano keys remain musical Note On/Off input only.

## 1. Design objective

Use the FM-1's complete non-piano control surface to expose a practical subset of Roland S-760 functionality, with context-sensitive layers for deeper editing. The design must not require the FM-1 microcontroller to run the S-760 sampler DSP, decode sample banks, render waveforms, or perform expensive parameter calculations.

The browser/webplayer is the S-760 host and owns object state, parameter interpretation, audio DSP, sample decoding, menus, undo/redo and persistence. The FM-1 firmware should remain a small deterministic controller/transport/display layer.

This document assigns **logical functions** to the controls shown in the current Alpha chassis layout. The physical MIDI identity and exact firmware behavior of each control remain unverified until hardware traces are captured.

## 2. Current control inventory in the Alpha chassis

The current web layout declares:
- Left encoder bank: MASTER, SELECT, BANK, PART (4 knobs).
- Right encoder bank: KNOB 1–4 (4 knobs).
- Function plate: F1–F12 (12 non-piano function keys).
- OCTAVE − / + buttons.
- 27 piano keys, reserved entirely for musical input.

This is a logical UI inventory, not proof that all physical firmware versions emit independent MIDI messages for every item. The profile must be built from observed messages.

## 3. Global control philosophy

### 3.1 Eight knobs

Give every knob a stable global identity and a context-dependent parameter target:

| Control | Global role | Default behavior |
|---|---|---|
| MASTER | Output level | S-760 master/output level in the webplayer; never change browser/system volume |
| SELECT | Focus / cursor | Select current row, object or parameter |
| BANK | Bank/object navigation | Change Volume, Performance, Patch, Partial or Sample list according to current menu |
| PART | Part/zone selection | Select Performance part or Patch key-zone/Partial context |
| KNOB 1 | Edit A | Primary parameter for current page |
| KNOB 2 | Edit B | Secondary parameter for current page |
| KNOB 3 | Edit C | Third parameter for current page |
| KNOB 4 | Edit D | Fourth parameter for current page |

The four right-hand edit knobs are page-scoped and must show their current assignment in the display at all times. Do not rely on the user remembering a hidden layer.

### 3.2 Function keys

F1–F12 are context-sensitive soft-function keys. Their labels must be rendered on screen and must correspond to the current page. No key may silently perform a destructive action. Destructive or data-changing commands require a confirmation step.

### 3.3 Octave buttons

OCTAVE − / + shift the musical keybed by semitones in octave increments (default ±12 semitones), without changing the 27-key musical-input role. Display the active transpose. A long-press may be used for a separately documented coarse navigation shortcut only if hardware traces confirm press duration can be distinguished reliably; otherwise do not add long-press behavior.

### 3.4 Encoder resolution and acceleration

- Absolute encoders: use the reported value as an absolute position and apply a page-defined scaling curve.
- Relative encoders: use only the verified relative encoding (two's complement, sign/magnitude or other documented format).
- Do not infer the encoding from a single event.
- Provide coarse/fine adjustment through a verified modifier or a UI setting; do not steal piano keys.
- Use parameter-specific ranges, units, step sizes and clamping. No generic 0–127 mapping for every S-760 parameter.
- Prevent parameter jumps when an absolute control is first touched: pickup/soft-takeover is required when the physical position differs from the stored parameter.

## 4. Global navigation and menu model

The main menu follows the S-760 object hierarchy:

`VOLUME → PERFORMANCE → PATCH → PARTIAL → SAMPLE`

A second top-level System area contains MIDI, audio, display, controller and diagnostics settings. The menu must not pretend that all S-760 editing functions already exist in the Alpha engine. Each item has a capability state: Implemented, Planned, Metadata-only, Unsupported.

### 4.1 Main pages

1. **PERFORMANCE** — active Performance, part selection, Patch assignment, MIDI channel, level, pan, output, tuning, voice monitor.
2. **PATCH** — key zones, Partial assignments, program number, priority, octave/tuning, global offsets, controller routing.
3. **PARTIAL** — Sample Mix Table, pitch, TVF, TVA, envelopes, LFO, velocity and controller modulation.
4. **SAMPLE** — sample selection, original key, rate/length, start/end, loop, direction, playback mode and offline sample operations.
5. **DISK / VOLUME** — Volume/Performance browser, object graph, soundbank import and metadata validation.
6. **SYSTEM** — MIDI, FM-1 profile, channels, audio engine, voice limits, display, diagnostics and resource status.

### 4.2 Context and selection

The display always shows:
- current object path (e.g. VOL 01 > PERF 02 > PATCH 04 > PARTIAL 07 > SAMPLE 021);
- current edit target and value;
- active knob assignments;
- current page and page capability state;
- dirty/unsaved indicator;
- source profile and MIDI connection state when relevant.

Changing the selected object must not silently change the object being edited. SELECT confirms focus; BANK and PART move within the current object level.

## 5. Control assignment by page

The tables below are the intended control map. These are S-760-domain assignments; the actual physical CC/note identities must be attached later by the verified FM-1 firmware profile.

### 5.1 PERFORMANCE page

**Knobs**
- MASTER: master/output level.
- SELECT: select active Performance part.
- BANK: select Performance within current Volume.
- PART: select Patch assignment/part row.
- KNOB 1: selected part level.
- KNOB 2: selected part pan.
- KNOB 3: selected part coarse/fine tuning (page toggle; default coarse, press/select to fine).
- KNOB 4: MIDI channel for selected part (Omni/1–16 where supported).

**F1–F12**
- F1: Previous Performance.
- F2: Next Performance.
- F3: Previous part.
- F4: Next part.
- F5: Select Patch.
- F6: Part MIDI/channel settings.
- F7: Output assignment.
- F8: Part transpose/tune.
- F9: Performance EQ.
- F10: Voice/polyphony monitor.
- F11: Save working Performance (confirmation; host-side save only).
- F12: Back to main page / close overlay.

### 5.2 PATCH page

**Knobs**
- MASTER: master/output level (monitoring convenience; does not alter Patch data).
- SELECT: select key-zone row.
- BANK: select Patch in current Performance/Volume.
- PART: select Partial assigned to focused zone.
- KNOB 1: Patch level.
- KNOB 2: Patch pan.
- KNOB 3: cutoff offset.
- KNOB 4: resonance offset.

**F1–F12**
- F1: Previous Patch.
- F2: Next Patch.
- F3: Previous key zone.
- F4: Next key zone.
- F5: Edit key range (low/high note values; piano keys remain playable and must not be used as range-entry controls).
- F6: Partial assignment.
- F7: Patch pitch / octave.
- F8: Attack offset.
- F9: Release offset.
- F10: Velocity sensitivity offset.
- F11: Controller routing / Patch Control.
- F12: Back.

Patch-level controller routing must be able to target the S-760 functions documented for Patch Control: pitch, TVF, TVA, LFO rate and LFO modulation depths. The webplayer must not claim exact parity until those controls are implemented and tested.

### 5.3 PARTIAL page

**Knobs**
- MASTER: master/output level (monitoring convenience).
- SELECT: select Partial parameter group.
- BANK: select Partial within focused Patch zone.
- PART: select Sample Mix Table slot (1–4 mono slots or supported stereo-pair representation).
- KNOB 1: pitch coarse/fine (toggle or subpage).
- KNOB 2: TVF cutoff.
- KNOB 3: TVF resonance.
- KNOB 4: TVA level.

**F1–F12**
- F1: Pitch page (key follow, coarse tune, fine tune).
- F2: TVF page (LPF/BPF/HPF/off, cutoff, resonance).
- F3: TVF envelope.
- F4: TVA envelope.
- F5: LFO page (waveform, rate, delay, phase where supported).
- F6: Pitch modulation depth.
- F7: TVF modulation depth.
- F8: TVA modulation depth.
- F9: Velocity response (TVF/TVA curves and sensitivity).
- F10: Sample Mix Table.
- F11: Output/pan/sample balance.
- F12: Back.

The S-760 Partial level is the shared synthesis context for samples in that Partial. The menu must distinguish shared Partial parameters from per-sample SMT parameters.

### 5.4 SAMPLE page

**Knobs**
- MASTER: master/output level (monitoring convenience).
- SELECT: select sample parameter group.
- BANK: select Sample from the current soundbank.
- PART: select SMT sample slot (when entered from Partial) or sample-list row (when in Sample browser).
- KNOB 1: Original Key.
- KNOB 2: Start point.
- KNOB 3: End point.
- KNOB 4: Loop point / loop length (context submode).

**F1–F12**
- F1: Sample browser.
- F2: Original Key / root key.
- F3: Start / End markers.
- F4: Loop settings (mode, start, end, release behavior).
- F5: Playback direction/mode.
- F6: Waveform view (host-rendered; not firmware-rendered).
- F7: Audition selected sample.
- F8: Sample information (rate, frames, duration, channels).
- F9: Recover/undo last supported destructive operation.
- F10: Offline processing tools (only where implemented).
- F11: Replace/relink sample (confirmation).
- F12: Back.

Sample editing operations such as truncation, loop smoothing, time-stretch, filtering, bit conversion, normalize, combine and splice are offline host operations. They must not run in the FM-1 firmware and must not be exposed as active commands until implemented with safe source preservation and undo.

### 5.5 DISK / VOLUME page

**Knobs**
- MASTER: master/output level.
- SELECT: focus object list.
- BANK: Volume selection.
- PART: Performance selection.
- KNOB 1: scroll object list.
- KNOB 2: filter/sort mode.
- KNOB 3: preview gain.
- KNOB 4: import/validation detail selection.

**F1–F12**
- F1: Volume list.
- F2: Performance list.
- F3: Patch list.
- F4: Partial list.
- F5: Sample list.
- F6: Soundbank ZIP import.
- F7: Validate metadata/object graph.
- F8: Relink missing samples.
- F9: Refresh index.
- F10: Source/integrity report.
- F11: Eject/unload working bank (confirmation; release voices first).
- F12: Back.

Never expose write-back to original disk images or source archives in this menu. Work on a host-side working copy and preserve imported source data.

### 5.6 SYSTEM page

**Knobs**
- MASTER: webplayer output level.
- SELECT: select setting row.
- BANK: select System subsection.
- PART: select MIDI endpoint/profile row.
- KNOB 1: input channel (Omni/1–16).
- KNOB 2: output channel (Off/1–16).
- KNOB 3: voice limit (within host-engine and device budget).
- KNOB 4: display brightness/contrast only if the physical firmware exposes a verified setting; otherwise assign diagnostics scroll.

**F1–F12**
- F1: MIDI input.
- F2: MIDI output.
- F3: Input channel.
- F4: Output channel.
- F5: FM-1 profile and firmware identity.
- F6: MIDI Learn / CC inventory.
- F7: Audio engine status.
- F8: Voice and CPU budget.
- F9: Diagnostics / event log.
- F10: Controller calibration / pickup.
- F11: Reset user mappings (confirmation; never reset verified profiles).
- F12: Back.

## 6. Quick Edit — high-value live performance layer

Provide a dedicated Quick Edit overlay reachable from PERFORMANCE without changing object hierarchy. It exposes the parameters most useful while playing:

- Partial selector;
- Pitch Key Follow;
- Sample Coarse Tune;
- Sample Fine Tune;
- TVF Filter Mode;
- TVF Cutoff;
- TVF Resonance;
- TVA Level;
- TVA Release / Envelope Time 4;
- TVA Velocity Curve;
- Sample Original Key;
- Loop Mode / Edit Point / Loop Lock.

The existing S-760 Quick Edit documentation describes this compact set. Bind the four edit knobs to the currently focused four parameters and page through parameter groups with F1–F12. No hidden or destructive edits.

## 7. Menu interaction and safety

- SELECT changes focus; a short press confirms; a long press must only be used if the physical control reports reliable press duration.
- BANK changes the current object list or page subsection.
- PART selects the current part/zone/SMT slot.
- F12 returns one level; repeated F12 must not discard dirty changes without confirmation.
- F11 is reserved for the page's principal commit/save/apply operation and always requires confirmation if it overwrites user data.
- F9 is reserved for context-specific utility/undo where defined; avoid assigning the same destructive meaning globally.
- All edits update a working buffer first. Explicit Save/Apply is required for persistent host-side state.
- Maintain undo/redo history in the webplayer, not on the FM-1 MCU.
- If an edit target is unsupported, show it as unavailable rather than accepting a control movement with no effect.

## 8. Firmware compute and memory budget

### 8.1 Hard architectural boundary

The FM-1 firmware is a controller and transport bridge, not the S-760 DSP engine.

**Firmware may do:**
- scan/read physical controls using existing platform drivers;
- debounce buttons;
- read encoders and normalize deltas;
- encode/decode small MIDI messages;
- maintain a small bounded event queue;
- send key, encoder and function events over USB MIDI or BLE MIDI;
- receive limited feedback messages for display/LED state if supported;
- expose a small status/diagnostic state machine.

**Firmware must not do:**
- decode WAV/ZIP/CD-ROM data;
- decompress or parse large soundbank/object graphs;
- run sample playback, interpolation, resampling, filters, envelopes, LFO or voice allocation;
- render waveforms or complex menus;
- allocate memory dynamically in an audio/control callback;
- perform filesystem operations or flash writes during real-time control processing;
- duplicate the webplayer's parameter model.

### 8.2 Bounded event path

Recommended firmware event path:

`GPIO/Encoder Scan → Debounce/Delta → Fixed MIDI Event → Bounded Queue → USB/BLE Transport`

Requirements:
- fixed-size event structures;
- fixed-capacity ring buffer;
- no heap allocation in the scan, MIDI or audio callback;
- explicit queue overflow counter and deterministic drop policy;
- timestamps only if a low-cost monotonic tick already exists;
- no blocking waits in time-critical paths;
- no unbounded retry loops;
- rate-limit display/feedback updates;
- coalesce high-rate encoder CC movement where safe, but never coalesce Note On/Off;
- preserve ordering for button press/release and note events;
- do not let diagnostics starve musical events.

### 8.3 MCU cost targets

These are proposed acceptance targets, not claims about measured FM-1 resources:
- O(1) processing per control event;
- no floating-point DSP in the firmware control path;
- no dynamic allocation after initialization;
- bounded queue and bounded parser state;
- no large lookup tables;
- small profile-independent firmware code;
- all semantic mapping tables live in the webplayer/profile data;
- firmware changes must be measured against the actual MCU clock, RAM and flash map before acceptance.

Do not choose numeric RAM/CPU budgets until the exact FM-1 firmware target, MCU, linker map and available memory are verified.

### 8.4 Webplayer budget

The webplayer owns heavier work but must still be bounded:
- lazy-load and decode only samples needed for current audition/playback;
- cap active voices according to measured mobile performance;
- avoid decoding the full soundbank on startup;
- perform waveform rendering and offline sample processing outside real-time audio callbacks;
- keep the audio callback allocation-free;
- use typed arrays and preallocated workspaces for DSP;
- use worker threads for non-real-time decompression/indexing when available;
- make advanced editing features capability-gated until engine implementation and performance tests pass.

## 9. Capability levels

Every menu item and parameter must carry one status:

- **LIVE:** implemented and tested in the current webplayer engine.
- **METADATA:** object data exists, but live editing/playback semantics are not implemented.
- **PLANNED:** documented target, not yet implemented.
- **UNSUPPORTED:** outside current engine/platform capability.

The UI must never make PLANNED or METADATA controls look like fully functional LIVE controls. A control movement on an unavailable parameter must not mutate hidden state.

## 10. Verification and acceptance tests

### Hardware discovery
- Capture raw USB MIDI trace for every non-piano control.
- Capture BLE trace separately.
- Repeat on each firmware version being claimed.
- Verify message type, channel, CC/note number, value range, relative/absolute behavior, press/release and repeat rate.
- Verify that all 27 keys remain Note On/Off and are never intercepted by menu shortcuts.

### Control mapping
- Every physical knob and non-piano button has exactly one stable source identity per verified profile.
- Context layers change targets but not physical source identity.
- Absolute controls pass pickup tests; relative controls pass direction/step tests.
- Unknown controls stay unknown.
- Conflicts and duplicate events are visible.

### Firmware
- No heap allocation in real-time callbacks.
- Queue capacity and overflow behavior tested.
- Encoder burst test does not drop Note On/Off.
- USB/BLE disconnect releases state safely.
- Firmware CPU/RAM measured on the exact target build.
- No firmware flash until user explicitly authorizes it.

### Webplayer
- Every page's knob labels update on context change.
- Every function key has a visible label and tested action.
- Dirty-state, undo and confirmation behavior verified.
- Capability states prevent unsupported parameter mutation.
- Host audio tests and mobile performance tests pass independently.

## 11. Implementation order

1. **Freeze the control inventory** from source UI and physical trace capture.
2. Implement the context/parameter descriptor model in the webplayer.
3. Implement menu navigation and visible knob/function-key labels.
4. Connect only currently implemented S-760 parameters.
5. Add Quick Edit.
6. Add deeper Patch/Partial/Sample pages behind capability flags.
7. Capture FM-1 USB/BLE traces for each firmware version.
8. Add exact verified profile maps.
9. Measure firmware event-path CPU/RAM and queue behavior.
10. Run browser, CI and physical hardware acceptance separately.

## 12. Open hardware facts

The following must be confirmed before assigning actual MIDI message numbers:
- exact physical control inventory and number of detents/buttons;
- whether MASTER/SELECT/BANK/PART are encoders, potentiometers, push encoders or a mixture;
- whether right-side KNOB 1–4 have push switches;
- whether F1–F12 are physical switches and how they report press/release;
- octave button MIDI behavior;
- exact USB/BLE port identity and firmware-version fingerprints;
- whether the display/LED feedback protocol is writable and documented.

Until those facts are measured, this specification defines logical S-760 function assignment and menu behavior, not a verified FM-1 firmware map.

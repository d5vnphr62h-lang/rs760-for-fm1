# Roland S-760 reference architecture and FM-1 project definition

## Project objective

Build a Roland S-760-inspired sampler instrument for the M-VAVE FM-1. The target is the S-760 as a complete instrument and modular sound architecture, not a WAV player or a sample-conversion utility.

The sound character must come from the interaction of sample playback, Partial synthesis functions, Patch key mapping and controller response, Performance-level multitimbral routing, output processing, MIDI behavior, and the S-760-style operating model.

This document distinguishes:
- **Roland-documented**: stated in the Roland Owner's Manual or Roland supplemental documentation.
- **Project interpretation**: how the documented behavior should shape this implementation.
- **Unverified hardware detail**: electronic circuit or DSP implementation details not established by the available documentation.

## Reference documents

1. Roland, *S-760 Owner's Manual* (Basic Operation and Advanced Operation), official PDF: https://static.roland.com/assets/media/pdf/S-760_OM.pdf
2. Roland, *S-760 Technical Specifications*: https://support.roland.com/hc/en-us/articles/201947519-S-760-Technical-Specifications
3. Roland U.S., *S-760 Supplemental Manual*, SN29 (1995): https://llamamusic.com/s50s550/Roland_S-760_Supplemental_Manual.pdf
4. *The Roland S-760 Demystified*, SN42 (1996), supplementary educational notes: https://www.sgroup.ca/archive/docs/S760_Demystified.pdf

The Owner's Manual explicitly separates Basic and Advanced Operation and includes chapters for sound organization/audio signal flow, MIDI sound selection, Patch editing, Partial editing, Sample editing, Performance EQ, MIDI Filter, Module Monitor, and parameter relationships.

## The instrument's object model

The S-760 sound-data hierarchy is:

`Volume → Performance → Patch → Partial → Sample`

Roland documentation describes the levels as follows:

- **Volume**: a container/collection of Performances. The S-760 holds one Volume in internal memory at a time.
- **Performance**: multitimbral arrangement of Patches. Each Performance has 32 Parts assigning MIDI channel, output, and pan to a Patch. Up to 64 Performances.
- **Patch**: a playable instrument/key layout. It defines Partial key zones and controller response. Up to 128 Patches.
- **Partial**: synthesis/playback layer. It combines up to four mono samples or two stereo samples in the Sample Mix Table, with shared filter, amplifier, envelope, and LFO settings. Up to 255 Partials.
- **Sample**: waveform asset with sample-level editing such as start/end, loop, original key, tuning and playback-related data. Up to 512 Samples.

These are documented capacity figures, not FM-1 implementation limits. The FM-1 target may require different resource limits, but the object semantics and relationships should be retained.

## Functional modules to implement

### 1. Sample module
Responsibilities:
- waveform data and playback;
- start/end and truncation;
- loop start/end and loop mode;
- original key and fine tuning;
- sample playback-rate/pitch tracking;
- sample metadata and provenance.

The S-760 supports 16-bit linear data and the sampling frequencies listed in Roland's specification (48, 44.1, 32, 24, 22.05 and 16 kHz). The specification lists 24-voice maximum polyphony and 24-bit linear internal processing. These are reference targets; the FM-1 implementation must be benchmarked rather than assumed to match them.

### 2. Partial module
Responsibilities:
- Sample Mix Table (SMT): combine up to four mono or two stereo samples;
- velocity switching and crossfade behavior;
- sample balance, level and pan;
- TVF (Time Variant Filter);
- TVA (Time Variant Amplifier);
- envelope behavior for filter and amplifier;
- LFO modulation of pitch, TVF and TVA.

A Partial's samples share the Partial's filter, envelope and LFO settings. This is a defining part of the S-760 architecture and must not be replaced by independent per-WAV playback channels.

### 3. Patch module
Responsibilities:
- assemble multiple Partials into an instrument;
- key-zone/split assignment for each Partial;
- velocity and controller response;
- pitch-bend range and controller routing;
- modulation wheel, aftertouch and Control Change mappings;
- Patch-level level and performance behavior.

A Patch is not just a preset label. It defines how Partials are mapped and controlled across the keyboard.

### 4. Performance module
Responsibilities:
- up to 32 Parts in the S-760 reference model;
- assign Patches to Parts;
- MIDI receive channel per Part;
- Part level, pan and output assignment;
- multitimbral playback and MIDI filtering;
- Program Change selection and control-channel behavior.

### 5. Output and EQ module
Responsibilities:
- stereo main outputs and four individual outputs as reference routing;
- Performance EQ settings associated with output jacks;
- output selection and panning;
- master and part/patch/partial/sample gain staging.

Roland's technical specification lists eight 2-band EQ instances. Do not silently reinterpret that as a modern arbitrary multi-band EQ.

### 6. MIDI and controller module
Responsibilities:
- Note On/Off, velocity and channel routing;
- Program Change for Patch/Performance/Volume selection as documented;
- Pitch Bend, Modulation CC, Hold, Aftertouch and other configured CC;
- per-Performance MIDI reception filters;
- controller-to-Patch and controller-to-Partial modulation;
- MIDI monitor and module-monitor diagnostics.

The manual documents MIDI filters and controller mappings as functional parts of sound generation, not merely connectivity.

### 7. System, storage and user-interface module
Responsibilities:
- six operating modes documented by the manual;
- sound-data management and hierarchical save/load;
- Volume IDs and object naming;
- storage abstraction;
- startup/configuration state;
- display pages and context-sensitive editing;
- status/diagnostics equivalent to the S-760 Module Monitor and MIDI Monitor.

The original S-760 has a 160 × 64 LCD and optional monitor/mouse workflow through OP-760-01. The FM-1 UI must adapt this operating model to its own screen and controls; it should not imitate the original display dimensions.

## Signal and control flow

Conceptual audio path:

`MIDI / local controls → Performance Part → Patch key-zone selection → Partial SMT → Sample playback → Partial TVF/TVA/LFO → Patch/Part level and pan → Performance EQ/output routing → master output`

The precise order of individual gain and processing stages must be checked against the Owner's Manual's signal-flow diagram and validated by listening/tests. Treat the above as the project's functional routing model, not a claim about undocumented internal DSP ordering.

Control path:
- MIDI input is filtered and assigned at Performance/Part level.
- Patch maps notes to Partial key zones and defines controller response.
- Partial applies velocity/sample selection and modulation.
- MIDI monitor and module monitor expose routing/engine state for diagnosis.

## FM-1 implementation principles

1. Implement the S-760 object model before building a large sample library.
2. Keep Sample, Partial, Patch, Performance and Volume as distinct data types with explicit references.
3. Build the DSP as independent functional modules with stable interfaces and test vectors.
4. Implement a minimal end-to-end voice path early: MIDI note → Part → Patch → Partial → Sample → TVF/TVA → output.
5. Add SMT multi-sample behavior, velocity zones, crossfades and modulation without flattening the hierarchy.
6. Implement multitimbral Performance routing and controller filters.
7. Make the UI expose the same conceptual modes and edit levels, adapted to FM-1 constraints.
8. Treat archive extraction as an input pipeline to the Sample layer only; it must never define the whole product architecture.
9. Preserve provenance and rights metadata. Do not publish copyrighted sample binaries without permission.
10. Do not flash hardware or change licensing without explicit user approval.

## Phased roadmap

### Phase A — reference specification
- Build a parameter inventory from the Owner's Manual.
- Extract the S-760 signal-flow and mode/page model.
- Define schemas for Volume, Performance, Patch, Partial and Sample.
- Map each documented parameter to its owning level.

### Phase B — core engine skeleton
- Implement object graph, validation and serialization.
- Implement voice allocation and MIDI Part routing.
- Implement Sample playback with original-key and loop semantics.
- Add a minimal test instrument and deterministic render tests.

### Phase C — Partial synthesis
- SMT selection, velocity layers and crossfades.
- TVF, TVA and their envelopes.
- LFO pitch/filter/amplifier modulation.
- Partial-level test vectors and parameter-boundary tests.

### Phase D — Patch and Performance
- Key zones, splits and controller mappings.
- 32-Part Performance model and MIDI filters.
- Program Change selection and multitimbral output routing.
- MIDI/module monitor.

### Phase E — system/UI
- FM-1-oriented modes, pages, parameter editing and status feedback.
- Save/load and protected working-buffer workflow.
- Validate that physical FM-1 display feedback corresponds to the web/engine state.

### Phase F — sound-library integration
- Decode S-760 images and reconstruct the hierarchy.
- Map verified metadata to the Sample/Partial/Patch/Performance model.
- Compare selected instruments against a real S-760 or trusted reference renders.
- Keep sample import separate from engine correctness.

### Phase G — FM-1 and DAW integration
- Validate physical FM-1 control path and MIDI feedback.
- Test USB/BLE constraints on the target iPhone workflow.
- Establish GarageBand integration only after stable standalone instrument behavior.

## Explicit non-goals

- A flat WAV browser/player as the main product.
- Treating all samples as independent instruments.
- Assuming the extracted L-Series archive is a complete instrument bank.
- Claiming bit-identical S-760 emulation without measured comparison.
- Reproducing undocumented Roland circuit details by guesswork.

## Acceptance criteria

The project is recognizably S-760-derived when:
- its object graph follows Volume/Performance/Patch/Partial/Sample;
- a Patch uses Partial key zones and a Partial can combine multiple Samples;
- Partial TVF/TVA/envelopes/LFO act on its sample mix;
- Performances route multiple Parts on MIDI channels with per-Part output/pan;
- MIDI filters and controller mappings change sound behavior;
- the FM-1 UI exposes the architecture rather than hiding it behind a sample list;
- test instruments can be loaded, edited, saved and recalled without breaking references.

# Architecture consistency audit — S-760 for FM-1

Date: 2026-12-21
Scope: reference architecture, PCM P0/P1 contract, FM-1 hardware audit and first UI/MIDI scaffold.
Status: review findings and resolution decisions; not a claim that the listed implementation work is complete.

## Executive finding

The top-level model is coherent: Volume → Performance → Patch → Partial → Sample. The main risks are at boundaries between object ownership, MIDI routing, sample memory, voice rendering and hardware output. Several implementation scaffolds are narrower than the target architecture. They must remain explicitly provisional.

## Findings

### A1 — Pitch contract contradicts implementation

The P0 documentation promises ±60 semitones, inclusive. The current `s760_pcm_pitch_step()` rejects any octave count >= 4, so valid ±48 and ±60 semitone cases are rejected. The first-order fine-tune factor (578 ppm per cent) is also only an approximation and has no measured maximum-error report.

Decision:
- P1 must support -60..+60 inclusive and reject -61/+61.
- Replace the first-order cents approximation with a bounded integer method.
- Report maximum measured absolute cents error over every integer cent from -100 to +100, including the worst input.
- Keep pitch-step calculation outside the render loop.

### A2 — Voice ownership is below the multitimbral contract

P0 Note Off is keyed only by note number and currently releases every matching active voice. A Performance can route multiple Parts and MIDI channels, so this is not safe.

Decision:
- Store MIDI channel and a monotonically increasing Note On sequence in each voice.
- Channel/note Note Off releases exactly one unreleased matching voice, oldest first (FIFO).
- Provide a generation-aware handle API for exact activation ownership.
- A stolen/reused slot invalidates its previous handle immediately.
- Provide channel-scoped All Notes Off and a separately named all-engine panic if needed.
- Use wrap-safe age comparison with its stated half-range precondition.

### A3 — Partial SMT representation is incomplete

The reference model permits up to four mono samples or two stereo sample pairs per Partial, with shared Partial processing. The app scaffold currently has four sample IDs but no explicit channel-pair metadata or mix semantics. The PCM core currently renders one mono sample per voice.

Decision:
- Keep Sample objects distinct from Partial SMT slot records.
- Define slot role (mono, stereo-left, stereo-right), level/balance, key/velocity selection and crossfade semantics before implementing SMT DSP.
- Do not interpret four sample IDs as proof of a functioning four-source SMT.
- Shared TVF/TVA/envelope/LFO processing belongs after SMT combination at Partial level, unless Roland documentation establishes a specific exception.

### A4 — Patch scaffold cannot express the target graph

The reference Patch model maps key zones and controller response to Partials. The current app scaffold stores only two Partial indices. This is a temporary UI scaffold, not a sufficient object schema.

Decision:
- Replace fixed `partial_a/partial_b` with a bounded collection of explicit Patch zone/Partial assignments.
- Each assignment must define key and velocity bounds and a Partial reference.
- Validate non-overlap/priority behavior explicitly; do not assume the S-760's exact overlap rule until confirmed from the manual.
- Keep the FM-1 resource limit configurable and separate from Roland's 255-Partial reference capacity.

### A5 — Performance MIDI route is described but not implemented

The app creates 32 Part entries, but incoming MIDI is currently monitored only. It is not routed through channel filtering, Part selection, Patch zone resolution and voice creation. Multiple Parts may be assigned the same MIDI channel by default (the scaffold initializes channels with i modulo 16), but the dispatch/stacking policy is not defined.

Decision:
- Define whether one input channel may address multiple enabled Parts; preserve this as an explicit routing policy rather than an accidental consequence of duplicate channel values.
- The router must resolve MIDI input → matching Part(s) → Patch zone(s) → Partial(s) → Sample voice(s).
- Track voice handles per originating event/Part to prevent unrelated Note Off and stale release events.
- Keep echo suppression and MIDI thru policy separate from internal instrument playback.
- Local FM-1 keys remain musical input; no key is repurposed for navigation.

### A6 — Sample memory contract conflicts with hardware storage strategy

P0 requires a complete resident immutable PCM buffer for the lifetime of each voice. The hardware audit correctly notes that the FM-1 SRAM cannot hold a workstation-scale sample bank and proposes flash-backed storage/streaming/cache windows. These are compatible only if the renderer consumes pinned resident cache pages rather than arbitrary flash or filesystem pointers.

Decision:
- Add a Sample Storage/Streaming layer between persistent sample objects and PCM rendering.
- Voice start must pin the required sample window(s); cache eviction cannot invalidate active voice reads.
- The render callback may only read prevalidated resident memory and must never decode files, access filesystem structures, erase/write flash, block or wait.
- Define loop-boundary prefetch and cache-miss behavior before enabling streaming voices.
- Keep the existing resident-buffer PCM core as a host-testable playback primitive, not as the complete storage architecture.

### A7 — Output routing is underspecified

The S-760 reference model has stereo main output plus four individual outputs. The app scaffold currently exposes only two output choices and the PCM core writes one stereo bus.

Decision:
- Separate logical output assignment from physical FM-1 output capability.
- Model the S-760 routing semantics in the object layer, but expose only outputs actually supported by the selected FM-1 base.
- Add a deterministic downmix/fallback policy for unsupported individual outputs; never silently label a single stereo bus as six physical outputs.
- Confirm master gain ownership: the physical MASTER ADC/platform output stage owns final master scaling; do not duplicate/persist a software master setting unless the selected base contract explicitly requires it.

### A8 — Polyphony and resource claims need tiering

24 voices is a Roland reference specification, not an FM-1 performance guarantee. P0 defaults to four voices; host benchmark results cannot establish target callback feasibility.

Decision:
- Distinguish Roland reference capacity, configured engine maximum, and measured FM-1 supported voice count.
- Benchmark 0/1/2/4/8 voices on host for regression comparison only.
- Target acceptance requires pinned base firmware/SDK, target build, linker map, callback instrumentation and concurrent UI/MIDI stress.
- Do not promise 24-voice operation without measured evidence.

### A9 — Object hierarchy terminology needs one canonical form

The reference instrument hierarchy is Volume → Performance → Patch → Partial → Sample. The media-decoding document adds Disk image before Volume. These are not competing instrument hierarchies: Disk image is a container/source layer, not an instrument object.

Decision:
- Use `Disk image → Volume → Performance → Patch → Partial → Sample` only when describing media/container traversal.
- Use `Volume → Performance → Patch → Partial → Sample` for the instrument object graph and UI breadcrumb.
- Preserve the archive-specific S-550 Patch → S-760 Partial and S-550 Tone → S-760 Sample mapping only for the documented archive; do not generalize it.

### A10 — Temporary app state must not be mistaken for persistent instrument data

The current app persists only a small settings record (octave and selected Part). Object edits and sample payloads are not yet serialized. The UI dirty flag therefore does not imply that a full Patch/Partial/Sample graph can be saved.

Decision:
- Keep settings persistence and instrument-object persistence as separate stores and transactions.
- Add object-graph validation and reference-safe serialization before enabling object SAVE.
- UI labels must distinguish settings save, object save and sample-bank import/export.

## Canonical layered architecture

1. **Media/container layer** — disk image identification and filesystem parsing.
2. **Volume/object store** — Volume, Performance, Patch, Partial and Sample records with validated references.
3. **Sample storage/cache** — persistent sample bytes, decoding, prefetch, resident pinned windows and cache lifetime.
4. **MIDI/event router** — source, timestamp, channel, Part ownership, Note On sequence, voice handles, echo prevention and resynchronization.
5. **Instrument resolver** — Performance Part → Patch zones → Partial selection → SMT selection.
6. **DSP voice engine** — sample playback, pitch, loop, TVA/envelopes, TVF and modulation.
7. **Partial/Part/output mixer** — SMT mixing, Partial processing, Patch/Part gain and pan, output routing and EQ.
8. **Platform adapter** — selected FM-1 base callbacks, controls, display, MIDI transport, storage and physical audio output.
9. **UI/diagnostics** — six operating modes, contextual editing, MIDI/module monitor and explicit save/import status.

The real-time callback boundary must remain narrow: read pinned resident audio and precomputed voice state, render the bounded block, write the output buffer. No file parsing, allocation, display, MIDI polling, flash operation or blocking synchronization belongs there.

## Current implementation status

- Reference hierarchy and phased roadmap: documented.
- First FM-1 UI/control scaffold: documented; not a complete instrument.
- PCM P0 resident mono voice primitive: implemented in source; P1 requirements remain outstanding.
- Voice ownership API, accurate fine tuning, pitch endpoint correction and benchmark: contract documented; implementation/results pending.
- Sample decoder, persistent object store, streaming/cache, SMT, TVF/TVA/LFO, full MIDI Part routing, output/EQ routing: not implemented.
- Exact FM-1 base/SDK pin, target build, linker map, callback timing and hardware verification: not complete.

## Governance

No merge to main, firmware flash or licence change is authorized by this audit. No target-performance or hardware-success claim is made.

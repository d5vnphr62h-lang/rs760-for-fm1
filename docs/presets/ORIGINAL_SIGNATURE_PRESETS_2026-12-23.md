# Original S-760 signature preset designs

Date: 2026-12-23  
Status: sound-design specification / implementation backlog  
Repository: `d5vnphr62h-lang/rs760-for-fm1`  
Branch: `work/s760-original-signature-presets-2026-12-23`

## 1. Purpose and rights boundary

Define three original, playable sound-design targets for the Roland S-760 × M-VAVE FM-1 project:

1. **Revolution 760**
2. **Run in Black**
3. **We Run Free**

These are original project preset names and original sound designs. They refer only to broad musical attributes (groove, orchestral impact, spacious choir/string texture) associated with the user's listening references. They must not reproduce a commercial master, isolated recording, recognisable melody, lyric, score, or proprietary sample-library content.

A preset name does not make copied audio or a derivative recording rights-free. Do not extract, embed, redistribute, or commit audio from the referenced recordings. Use only:
- newly synthesised or recorded project-owned source material;
- user-supplied audio where the user confirms the right to use it; or
- samples with documented licences that permit the intended use and redistribution.

Keep sample payloads out of Git unless the owner explicitly approves a rights-cleared asset and its licence/provenance record.

## 2. Implementation status and constraints

This document is a design target, not a claim that the presets are already playable. At this checkpoint:
- the repository contains a bounded PCM/sample-page validation slice, not a complete S-760 voice renderer;
- the FM-1 app remains a silent UI/MIDI bring-up slice;
- the S7PG page format still needs a matching firmware parser;
- actual TVF, TVA, LFO, SMT mixing, voice/release-tail accounting, sample cache and target audio timing are not yet qualified.

Therefore all parameter values below are **proposed sound-design starting points**, not verified Roland factory values or confirmed FM-1 control ranges. Map them to actual engine parameters only after the relevant DSP modules and schema exist. Do not create fake fields in a production preset file to imply unsupported functionality.

Preserve the S-760 hierarchy:

`Volume → Performance → Patch → Partial → Sample`

The 27 FM-1 keys remain musical Note On/Off inputs. No preset may repurpose them as navigation controls.

## 3. Shared preset authoring contract

Each finished preset must ship with:
- a Volume/Performance/Patch/Partial object graph and stable IDs;
- a parameter manifest identifying each value's owning level;
- sample provenance records (creator/source, licence, checksum, sample rate, bit depth, channel count, root key, frame count and loop metadata);
- a documented key/velocity range and MIDI channel plan;
- a dry, repeatable audition render or capture;
- host-side tests for object references, parameter bounds, sample boundaries and loop validity;
- a target qualification record before any claim of FM-1 hardware support.

Prefer short, original mono PCM16 source assets for the first bounded renderer. Do not assume the eventual FM-1 engine can render multiple Partials, stereo SMT pairs, filters or long release tails until measured.

## 4. Preset A — Revolution 760

### Musical intent

A tight, funky electronic groove with a prominent filter movement. The result should feel rhythmic and playable, not like a copied loop from a commercial track.

### Proposed object graph

- **Performance:** `REV760_PERF`
  - Part 1 → `REV760_KIT` (percussive voice group)
  - Part 2 → `REV760_BASS` (monophonic or low-poly bass patch)
  - Part 3 → `REV760_CHORD` (short chord stab)
- **Patches:** `REV760_KIT`, `REV760_BASS`, `REV760_CHORD`
- **Partials:** separate percussive, bass and chord layers; keep each Partial's SMT explicit.

### Source-material plan

Create original one-shots rather than a fixed song loop:
- dry kick and snare/clap-like transient;
- closed/open high-frequency percussion;
- a short original bass waveform or pluck;
- a short chord stab rendered from an original oscillator stack.

For initial FM-1 storage experiments, prioritise the smallest one-shots. A full multi-bar loop is not a suitable first internal-flash fixture.

### Proposed synthesis targets

| Parameter | Starting target | Notes |
|---|---:|---|
| Bass amp attack | 0–5 ms | Fast transient |
| Bass decay | 120–260 ms | Tight, adjustable |
| Bass sustain | 0–25% | Pluck-oriented |
| Bass release | 40–100 ms | Avoid clicks |
| Chord amp attack | 2–15 ms | Slightly softened |
| Chord decay | 180–450 ms | Short stab |
| Low-pass cutoff | 700 Hz–4.5 kHz sweep | Proposed audible range, not a calibrated Roland scale |
| Resonance | 20–55% | Keep stable; test for self-oscillation if supported |
| LFO | Off by default | Optional subtle filter movement |

### Performance controls

- Encoder/CC 1: filter cutoff (if verified controller mapping exists).
- Encoder/CC 2: resonance (bounded safe range).
- Encoder/CC 3: bass decay.
- Encoder/CC 4: chord level.
- Any physical control mapping must be discovered from verified FM-1 firmware/MIDI captures; do not assume these CC assignments are stock V16 behaviour.

### Acceptance

- Kick/snare/percussion one-shots trigger without stuck notes.
- Bass remains intelligible across the supported key range.
- Filter sweep is smooth and does not create runaway output.
- Groove is composed from original source material; no recognisable source recording or melody is embedded.

## 5. Preset B — Run in Black

### Musical intent

A dark, high-impact hybrid orchestral/electronic patch: low foundation, sharp cinematic hits and controlled upper-mid presence. It should work as a playable instrument, not a fixed transcription of a film cue.

### Proposed object graph

- **Performance:** `RUNBLACK_PERF`
  - Part 1 → `RUNBLACK_LOW` (low impact/bass)
  - Part 2 → `RUNBLACK_HIT` (short orchestral-style hit)
  - Part 3 → `RUNBLACK_PULSE` (restrained electronic pulse)
- **Patches:** `RUNBLACK_LOW`, `RUNBLACK_HIT`, `RUNBLACK_PULSE`
- **Partials:** keep transient and sustained layers separate so their envelopes can be balanced independently.

### Source-material plan

Use original synthesised/recorded building blocks:
- low sine/triangle-based impact with a short pitch drop;
- original noise/transient layer;
- brass-like oscillator stack or user-owned/licensed short ensemble sample;
- restrained synthetic pulse for rhythmic definition.

Do not sample or recreate a recognisable motif from the film score.

### Proposed synthesis targets

| Parameter | Starting target | Notes |
|---|---:|---|
| Low layer attack | 0–8 ms | Firm onset |
| Low layer decay | 250–700 ms | Controlled weight |
| Hit transient attack | 0–3 ms | Sharp |
| Hit body decay | 350–900 ms | Depends on source |
| Hit release | 100–350 ms | Prevent overlapping mud |
| Pulse gate | 1/8 or 1/16 note | Tempo-synchronised only if clock support is implemented |
| Filter | Low-pass or band-pass, restrained resonance | Avoid harshness |

### Performance controls

- Hit/body balance.
- Low-layer level.
- Pulse depth/rate.
- Global release trim.

All mappings remain logical targets until the MIDI/controller layer is verified.

### Acceptance

- Transient remains distinct from low-frequency body.
- Repeated notes do not accumulate uncontrolled release tails.
- Peak level remains bounded when Parts are layered.
- No copied score, recording, or recognisable melodic phrase is used.

## 6. Preset C — We Run Free

### Musical intent

A spacious, emotional sustained texture combining choir-like vowel colour and string-like motion. The design should evoke openness and lift without copying the Gladiator score, melody, arrangement or recording.

### Proposed object graph

- **Performance:** `WERUNFREE_PERF`
  - Part 1 → `WERUNFREE_STRINGS`
  - Part 2 → `WERUNFREE_VOICE`
  - Part 3 → `WERUNFREE_AIR` (optional soft texture; disable if resource budget is exceeded)
- **Patches:** one playable Patch per layer, with key zones or Part-level layering as supported.
- **Partials:** sustained and attack components remain separate; no assumption that stereo SMT is available in the first renderer.

### Source-material plan

- Original, gently evolving string-like pad from synthesis or user-owned/licensed recordings.
- Original formant/vowel-like choir texture generated from oscillators/noise/formant filtering, or rights-cleared samples.
- Optional soft noise/air layer at low level.

For a first bounded sample, use a short seamless sustain loop with a separately controlled release. Do not load a long soundtrack excerpt to simulate a pad.

### Proposed synthesis targets

| Parameter | Starting target | Notes |
|---|---:|---|
| Amp attack | 450–1,800 ms | Slow fade-in |
| Amp sustain | 70–100% | Sustained body |
| Amp release | 900–3,000 ms | Requires real voice-tail accounting |
| Filter cutoff | 1.2–6 kHz | Adjust to source brightness |
| Filter modulation | Very slow, low depth | Avoid obvious cyclic wobble |
| LFO rate | 0.08–0.35 Hz | Proposed range |
| LFO depth | 1–8% | Subtle evolution |

### Performance controls

- Layer balance (strings ↔ voice).
- Attack time.
- Release time.
- Slow modulation depth.
- Master level trim.

### Acceptance

- Loop transition is inaudible at the supported playback rate and pitch range.
- Note Off releases naturally and every voice eventually reaches silence.
- Repeated chords do not exhaust the measured voice budget.
- The result is an original sustained texture, not a sound-alike transcription of a specific cue.

## 7. Build order and gates

### Stage 1 — metadata only

- Add these three preset definitions as reviewable design metadata.
- Validate IDs, hierarchy references, ranges and required provenance fields.
- Do not package copyrighted or placeholder audio.

### Stage 2 — host audition assets

- Generate or record original short PCM16 mono source assets outside the repository.
- Record checksums and provenance in a local manifest.
- Audition and tune on the browser/host path once a functioning renderer is available.
- Keep generated sample payloads out of Git unless separately approved.

### Stage 3 — engine integration

Proceed only when the relevant capabilities are implemented and tested:
- PCM voice renderer and real active-voice/release-tail counter;
- bounded sample parser and storage/page-cache path;
- TVA envelope;
- TVF/filter and modulation;
- required SMT/Partial mixing;
- deterministic voice stealing and note ownership.

### Stage 4 — FM-1 qualification

- Build against the pinned target SDK with strict warnings.
- Capture linker map, RAM/stack headroom and worst-case audio-block timing.
- Test MIDI, display and audio concurrently.
- Confirm all controller mappings from raw hardware captures.
- No firmware flash or hardware write without explicit owner approval.

## 8. Current next actions

1. Define a machine-readable, versioned preset metadata schema without claiming unsupported runtime fields.
2. Add schema validation and tests for these three design records.
3. Build the first original Revolution 760 source set as local audition assets after the host renderer is available.
4. Implement and measure the actual audio path before committing to FM-1-specific parameter values.
5. Keep the three presets independent from the S-760 archive extraction/licensing work.

## 9. Owner approval boundaries

This specification authorises design/documentation work only. It does not authorise:
- copying audio from commercial recordings or proprietary sample libraries;
- committing sample payloads or changing licences;
- merging pull requests;
- flashing firmware or writing hardware storage;
- changing FM-1 stock key or controller mappings without evidence.

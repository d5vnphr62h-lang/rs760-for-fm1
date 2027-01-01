# S-760 Partial SMT semantics — evidence and decode gap

Date: 2027-01-01  
Tracking: [Issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42)  
Primary source: [Roland S-760 Owner's Manual — Advanced Operation](https://static.roland.com/assets/media/pdf/S-760_OM.pdf), Partial Mode, Partial SMT, pp. 3-24–3-27 (PDF pages approximately 48–51).

## Confirmed by the official manual

The Partial Sample Mix Table (SMT) is not merely an ordered list of sample references. It defines how up to four Sample components are combined and controlled within one Partial.

The manual establishes the following behavior:

1. **Four components:** a Partial may assign up to four Samples to components 1–4. A component may be Off.
2. **Stereo pairing:** stereo samples are automatically assigned to components 1+2 or 3+4. The manual's Set Stereo/Mono command also explains that two mono Samples can be combined into one stereo Sample, and vice versa.
3. **Per-component controls:** each component has Sample Pan, Sample Level, Velocity Low Point, Velocity High Point, Fade Width Low and Fade Width High.
4. **Velocity-dependent behavior:** the SMT supports layering, velocity switching, velocity mixing and velocity crossfade. Velocity ranges and fade widths determine whether multiple components sound simultaneously and how their levels change with playing velocity.
5. **Alternative controller source:** SMT can be controlled either by velocity or by a selected Patch MIDI controller source; both control methods cannot be active simultaneously.
6. **Shared Partial processing:** the manual describes the TVF and TVA as common processing applied to the Samples combined through the SMT. Partial synthesis also includes LFO and envelope behavior.

The Roland manual is the primary authority for these semantics. The secondary article [The Roland S-760 Demystified](https://cdn.roland.com/assets/media/pdf/S760_Demystified.pdf) independently describes combining up to four mono or two stereo Samples and crossfading them within a Partial.

## What our ISO decoder currently establishes

The current parser is `tools/s760_cdrom_graph.py`. It reads 128-byte Partial parameter records and extracts Sample references from offsets 16, 32, 48 and 64.

The resulting metadata graph therefore preserves the four component Sample identities and explicit empty slots, but does **not** yet decode the associated component controls. The committed object-graph reconstruction records 1,504 slot positions: 614 active Sample references and 890 explicit empty slots.

This distinction is important: the graph is structurally complete for Sample references, but it is not yet a complete SMT parameter decoder.

## Independent format cross-check

The independent [bmxcode/samplerdisc Roland S7xx format notes](https://github.com/bmxcode/samplerdisc/blob/main/docs/formats/roland-s7xx.md) independently document the four 16-byte Partial component slots and identify `0x7F` as a stereo-side marker in Sample names, followed by `L` or `R`. That is a useful candidate for pairing stereo Sample identities. It must still be checked against the exact source ISO used by this project and against the WAV extraction naming/index before enabling automatic stereo pairing.

This cross-check does not provide the missing offsets for the per-component SMT pan/level/velocity/fade controls.

## Required next investigation

- Obtain the original ISO bytes in a reproducible local/CI fixture or an authorized extraction artifact.
- Map each component's pan, level, velocity low/high and fade low/high fields to byte offsets and encodings in the 128-byte Partial record.
- Map Partial SMT velocity-control enable and controller selection/sensitivity fields.
- Determine how stereo Sample pairs are identified in the Sample records and confirm that the relevant CD-ROM assets actually form pairs.
- Create raw-byte fixtures for Off, one to four active components, stereo pairs (1+2 and 3+4), velocity split, overlapping velocity mix and crossfade.
- Compare decoded parameter values with manual ranges and, where possible, known S-760 display values or hardware captures.
- Only then implement a deterministic SMT resolver/mixer in the browser and mirror the documented contract in firmware tests.

## Implementation boundary

Until the raw parameter map is established, the WebPlayer must continue to label its current behavior as first-non-empty-slot audition. It must not claim authentic SMT layering, velocity switching, crossfade, component panning or stereo-pair playback.

The browser implementation is a companion/acceptance harness, not proof of firmware parity. Keep the shared Sample identity contract, but validate the DSP and memory behavior independently in firmware.

## Relevant code and evidence

- Parser: `tools/s760_cdrom_graph.py`
- Object graph: `web/data/s760-cdrom-graph.json.gz.b64`
- Existing reconstruction: `docs/s760-cdrom/object-graph-reconstruction.md`
- PCM bank/import tracking: [Issue #40](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/40)
- SMT semantics and raw-byte mapping: [Issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42)

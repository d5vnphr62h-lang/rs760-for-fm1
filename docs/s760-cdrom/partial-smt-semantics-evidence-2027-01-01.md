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

## Independent raw-parameter layout cross-check

The independent [ConvertWithMoss S7xx reader](https://github.com/git-moss/ConvertWithMoss/blob/90b1a6c1dca116326d48b82754ca2b2aa72d3a6e/src/main/java/de/mossgrabers/convertwithmoss/format/roland/s7xx/S770Partial.java) reads each Partial component as an 11-byte structure at the start of each 16-byte slot. Its matching [image writer](https://github.com/git-moss/ConvertWithMoss/blob/90b1a6c1dca116326d48b82754ca2b2aa72d3a6e/src/main/java/de/mossgrabers/convertwithmoss/format/roland/s7xx/S770ImageWriter.java) writes the same fields and ranges. This independently agrees with our already-decoded Sample-index offsets.

| Relative byte | Field | Encoding / documented range |
|---:|---|---|
| +0..1 | Sample index | u16 LE; `0xFFFF` = Off |
| +2 | Pitch key-follow | signed 8-bit; ConvertWithMoss documents -16..+16 (value/8) |
| +3 | Sample level | u8, 0..127 |
| +4 | Sample pan | s8; -32..+32, 33=Random, 34=Key+, 35=Key- |
| +5 | Coarse tune | s8 semitones, -48..+48 |
| +6 | Fine tune | s8 cents, -50..+50 |
| +7 | SMT velocity lower | u8, 0..127 |
| +8 | SMT lower fade width | u8, 0..127 |
| +9 | SMT velocity upper | u8, 0..127 |
| +10 | SMT upper fade width | u8, 0..127 |
| +11..15 | Reserved / other Partial fields | Not part of this 11-byte component payload; interpretation depends on slot position |

The four component bases in a 128-byte Partial record are `0x10`, `0x20`, `0x30` and `0x40` (decimal 16, 32, 48, 64). The 11-byte payload is followed by five bytes before the next component base; those intervening bytes are not to be treated as part of the component. The intervening bytes are position-dependent rather than one generic reserved area: `0x1B` is skipped, `0x1C`–`0x1F` hold output assignment/stereo-mix/Partial-level fields, `0x2B` is skipped, `0x2C`–`0x2F` hold global Partial pan/coarse tune/fine tune/breath control, and `0x3B`–`0x3F` are skipped. The TVF section begins at `0x4B`, TVA at `0x60` and LFO at `0x70`.

This is strong independent S7xx implementation evidence, not yet a byte-for-byte verification against our specific `CDROM2.iso` (SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`). The raw ISO is not present in the accessible repository/library snapshot. Do not mark the CDROM2 values hardware-validated or source-cross-checked until the same records are decoded from that exact image and compared with this parser.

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

## Decoder implementation status (1 Jan 2027)

A separate raw-field decoder has been added to `tools/s760_cdrom_graph.py` on the follow-up branch. Full graph output now includes all four `sample_components` with the fields above. The existing compact browser graph deliberately remains unchanged: `compact()` still exports only `sample_slots` until the component data has been verified against the exact ISO and its runtime contract is reviewed.

Synthetic tests were added for signed pitch/pan/tune values, level, velocity boundaries and fades, Off slots, the 16-byte stride and 11-byte payload boundary. These tests are added but have not yet been executed in CI or against the original ISO. This decoder is metadata-only; it does not change browser playback or firmware DSP.

The new parser intentionally stops at the four SMT component payloads for this change. It does not yet decode the global Partial fields or TVF/TVA/LFO sections, and it does not interpret velocity curves, crossfade law, stereo pairing, or sample DSP.


## Full 128-byte Partial layout from independent S7xx reader/writer

The fixed 128-byte record layout is now mapped beyond the SMT slots. Offsets below are relative to the beginning of a Partial parameter record (after the 16-byte name).

| Offset | Size | Section / fields |
|---:|---:|---|
| 0x00–0x0F | 16 | Partial name |
| 0x10–0x1A | 11 | SMT component 1 |
| 0x1B | 1 | Skip / pad |
| 0x1C–0x1F | 4 | Output assign 8, stereo mix level, Partial level, output assign 6 |
| 0x20–0x2A | 11 | SMT component 2 |
| 0x2B | 1 | Skip / pad |
| 0x2C–0x2F | 4 | Global Partial pan, coarse tune, fine tune, breath control |
| 0x30–0x3A | 11 | SMT component 3 |
| 0x3B–0x3F | 5 | Skip / pad |
| 0x40–0x4A | 11 | SMT component 4 |
| 0x4B–0x5F | 21 | TVF |
| 0x60–0x6F | 16 | TVA |
| 0x70–0x78 | 9 | LFO |
| 0x79–0x7F | 7 | Trailing pad |

TVF field order: filter mode, cutoff, resonance, velocity-curve type, cutoff/time/envelope velocity sensitivities, four envelope levels, four envelope times, TVF envelope depth, pitch-envelope depth, key-follow point, envelope-time key follow, envelope-depth key follow, cutoff key follow.

TVA field order: velocity-curve type and ratio, time-velocity sensitivity, four envelope levels, four envelope times, one skipped byte, key-follow point, signed envelope-time key follow, one skipped byte, signed level key follow.

LFO field order: waveform, rate, key sync, delay, delay key follow, detune, signed pitch depth, signed TVF depth, signed TVA depth.

The metadata-only decoder now exports these fields in each full-graph Partial record. It still leaves the compact browser graph unchanged. This means the raw record is now structurally represented in the diagnostic output, but no S-760 runtime playback behavior is inferred or implemented from the decoded fields yet.

The layout is derived from the independent ConvertWithMoss S7xx reader and matching writer at commit 90b1a6c1dca116326d48b82754ca2b2aa72d3a6e. It remains subject to byte-for-byte comparison with this project's exact CDROM2.iso before declaring source-image validation complete.


## Source verification and decoder status correction (1 Jan 2027)

The earlier statements in this document that the exact ISO was unavailable, that component controls were not decoded, and that TVF/TVA/LFO sections were not decoded are superseded by the follow-up work on this branch.

The supplied `S760CD(3).zip` contains `CDROM2.iso` with SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`, an exact match to the recorded project source. Independent structural revalidation against that exact image confirms the directory/object graph, names, references and counts. See [source-image verification](source-image-verification-2027-01-01.md).

The follow-up parser now decodes the four SMT component payloads and the global Partial, TVF, TVA and LFO sections into the full diagnostic graph. The compact browser graph remains unchanged. The source values are available for inspection, but this does not establish hardware/display correctness or justify runtime playback behavior.

Raw values in the exact ISO include component Pan value 37 in `CRY:Oyster Shell`, component 2. The currently recorded independent mapping does not explain 37. TVF filter-mode raw value 255 also occurs frequently. Preserve both raw values; do not silently normalize them. See [raw-value observations](partial-raw-value-observations-2027-01-01.md).

The synthetic tests in this PR have still not been executed in CI or locally in this work session. No test pass is claimed. The ZIP binary itself has not been uploaded as a GitHub Release Asset; only source identity and audit documentation have been committed.

# Audit: S-760 L-Series extracted WAV archive

## Input archive

- Uploaded filename: `S760_L-Series_Extracted_WAVs(1).zip`
- ZIP size: 45,405,088 bytes
- ZIP SHA-256: `c80866504be2fee74574b4642f70de2e0a9b7e7e11d1dbe99ae8d2a9eae163a0`
- ZIP integrity test: passed; no corrupt member reported.
- Contents: 653 files; 64? No — 647 WAV files, 3 binary parameter/data files, one JSON manifest, one CSV index, and one README. (The archive has 653 files total.)

## Source identity and filesystem claims

The embedded README identifies the source as `S-760_RSB_L701_thru_L711.iso`, with filesystem signature `S770 MR25A` and volume label `ID0:Formatted`.

The archive manifest reports one filesystem volume with:
- 32 Performance directory records;
- 159 Patch directory records;
- 593 Partial directory records;
- 647 Sample directory records.

These are directory-record counts from the supplied extraction manifest. The README explicitly says Performance/Patch relationships are not yet decoded. Therefore this archive is not yet a complete reconstructed instrument bank.

## WAV validation

All 647 WAV files were opened and checked:
- PCM, signed 16-bit little-endian;
- mono;
- 44,100 Hz in the WAV headers;
- no WAV parsing failures.

The manifest and CSV describe 647 samples, with 647 unique WAV filenames and 647 unique disc names. Every WAV's decoded PCM payload SHA-256 was recalculated and matched its `sample_index.csv` value (647/647 matches).

Important qualification: the README says 44,100 Hz was assigned based on published format research as a measured inference, not decoded from a sample-rate field. Hardware verification remains necessary.

## Metadata and hierarchy

The archive includes:
- `manifest.json`;
- `sample_index.csv`;
- `volume_performance_patch.bin` (819,200 bytes);
- `partial_params.bin` (524,288 bytes);
- `sample_params.bin` (31,056 bytes).

The manifest reports 593 Partial records with 859 sample-slot references, covering all 647 unique samples and zero invalid sample references. This supports a Partial → Sample mapping in this extraction.

The Performance → Patch relationships are explicitly still undecoded. The presence of `volume_performance_patch.bin` does not mean those records have already been interpreted.

The CSV retains original key MIDI values, raw loop-mode values, sustain/release loop addresses, cluster information, frame counts, and PCM hashes. Loop-mode semantics have not been fully established; loop chunks were not inserted into WAV files.

## Extraction warnings

Two sample payloads were clamped to their FAT allocation boundaries because the declared parameter lengths exceeded their allocated chains:
- sample index 73: `MLT:Na SteelDrm`, declared 132,360 bytes versus 119,808 allocated;
- sample index 170: `PFM:MiniSteelDrm`, declared 132,360 bytes versus 119,808 allocated.

The extraction README says the PCM output was safely clamped rather than omitted. These two samples require special review against the original image and hardware.

## Current conclusion

This archive is substantially more informative than a flat WAV dump. It provides a verified sample export, a sample index, a Partial → Sample map, and raw parameter blocks that may allow further reverse engineering.

It does **not** yet provide a fully decoded Volume → Performance → Patch → Partial → Sample graph. The next parser task is to decode and validate the Volume/Performance/Patch records in `volume_performance_patch.bin`, then connect those records to the already-described Partial/Sample data.

## Rights and distribution

The archive was supplied by the user for project analysis. No licence or redistribution permission was established by this inspection. Do not copy the WAV files or raw parameter binaries into this public repository. This report records technical findings only.

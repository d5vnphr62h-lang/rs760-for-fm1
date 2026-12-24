# S-760 CD-ROM object-graph reconstruction

Date: 2026-12-22. Source: `CDROM2.iso` from `S760CD.zip`. Metadata only; no PCM is included.

## Result

The complete Volume → Performance → Patch → Partial → Sample graph was decoded directly from the ISO parameter regions. The source SHA-256 was recomputed and matches the extraction baseline:

`1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`

## Parameter layout decoded from this image

All block numbers use 512-byte sectors. Each parameter-record name was checked against its matching directory entry.

| Object | Base block | Record stride | Relationship field |
|---|---:|---:|---|
| Volume | 2156 | 256 bytes | u16 LE Performance ordinals at +32, terminated by FFFF |
| Performance | 2220 | 512 bytes | 32 u16 LE Patch ordinals at +0x100 |
| Patch | 2732 | 512 bytes | 88 u16 LE Partial ordinals at +0x100; key positions 21–108 |
| Partial | 3756 | 128 bytes | Four SMT slots at +16, +32, +48, +64; first u16 is Sample ordinal or FFFF |
| Sample | 4780 | 48 bytes | Parameter name cross-check; cluster allocation remains in Sample directory |

The directory-record 16-bit identity at bytes 22–23 is preserved separately from the zero-based directory ordinal. Relationship references resolve against directory ordinals, not that opaque identity field.

## Validation

| Relationship | Active references | Invalid |
|---|---:|---:|
| Volume → Performance | 10 | 0 |
| Performance → Patch | 93 | 0 |
| Patch key → Partial | 6,790 | 0 |
| Partial → Sample | 614 | 0 |

All 10 Performances, 93 Patches, 376 Partials and 562 Samples are referenced. Orphan counts are zero at every level. All 1,051 parameter-record names match their directory names. Directory next/previous links are reciprocal and each class list covers every record.

The 6,790 Patch → Partial count represents key assignments, not 6,790 distinct Partials. The distinct Partial count is 376. Adjacent keys mapped to the same Partial are run-length encoded by the parser.

Each Partial has exactly four SMT sample slots. Of the 1,504 total slot positions, 614 contain valid Sample references and 890 are explicit `null` values. Those nulls are intentional unused slots, not missing graph data; every one of the 376 Partials has at least one active Sample reference.

## Runtime graph

The browser asset `web/data/s760-cdrom-graph.json.gz.b64` is a compact gzip-compressed JSON projection of this decoded graph. It retains all 10 Volumes, 10 Performances, 93 Patches, 376 Partials and 562 Samples, including the complete 88-key Patch keymaps and all four Partial sample slots. It contains no PCM.

The player only responds to the FM-1-inspired 27-key window, MIDI 60–86, but retains the original full key map in its data model. It resolves the selected Volume, Performance and Part to a Patch, then maps a pressed note to its Partial and first non-empty Sample slot. Other active Partial slots are not yet mixed or interpreted as stereo.

The extracted WAV naming convention is matched by sample ordinal plus a sanitized sample name, e.g. `001_K4_K4-BassDrum1.wav`. Users must select their local extracted WAV files; the browser decodes them locally. No sample audio is committed.

## Reproduction

The metadata-only decoder is `tools/s760_cdrom_graph.py`:

```sh
python tools/s760_cdrom_graph.py CDROM2.iso -o object-graph-full.json
python tools/s760_cdrom_graph.py CDROM2.iso --compact -o docs/s760-cdrom/object-graph.json
python -m unittest discover -s tests -p 'test_s760_cdrom_graph.py' -v
npm run test:web
```

The parser uses mmap and does not extract PCM. Tests use synthetic fixtures and the committed runtime graph is separately decompressed and validated by the Node test suite.

## Evidence boundary

Established from this image: directory/parameter locations and strides, object names, all four relationship layers, and zero invalid or orphan references.

Not established: hardware playback fidelity, full semantics of non-reference parameter bytes, sample-rate-code mapping, de-emphasis, stereo playback, loop/release behavior, or TVF/TVA/LFO DSP. Those remain separate investigations. The independent MR25A reference is bmxcode/samplerdisc, `docs/formats/roland-s7xx.md`; this project's Performance → Patch and Patch → Partial maps were decoded from this ISO's bytes rather than inferred from names.

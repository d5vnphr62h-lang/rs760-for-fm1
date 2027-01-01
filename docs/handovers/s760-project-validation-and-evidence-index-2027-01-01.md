# S-760 project validation and evidence index — 2027-01-01

**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Date:** 2027-01-01  
**Scope:** CD-ROM source, PCM extraction, Sample identity, SMT metadata, WebPlayer host tests and FM-1 surface layout.  
**Safety boundary:** no PR was merged, no firmware was flashed, and no deployment was performed as part of this validation.

This document is the consolidated index of the evidence produced on 1 January 2027. Detailed implementation notes remain in the relevant PR branches; this index records the cross-PR test matrix, source checksums, findings, and acceptance gaps so the evidence is not confined to chat.

## 1. Source artifacts and checksums

| Artifact | Size | SHA-256 | Status |
|---|---:|---|---|
| Original upload `S760CD(3).zip` | 42,681,636 bytes | `678be7c5e02c42f3c86555f7f8ea0b2061c9bc462a1dceb946bc65bba27ab912` | Verified locally |
| Extracted source `CDROM2.iso` | 606,709,760 bytes | `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618` | Matches expected source hash |
| Generated `S760CD_WAV-bank.zip` | 41,109,210 bytes | `7a52796ea6de1037a3cd078c7f7258f758a7cea0a7c3f6d3f4b66a046120a9f7` | Verified locally |

The two ZIP hashes were rechecked from the active local files. The generated WAV archive is a local working artifact. It is not committed to Git because it contains extracted Sample audio. The connected GitHub integration has no binary Release Asset upload action; therefore, this repository records the artifact checksum and extraction procedure but does not claim the ZIP itself is attached to a GitHub Release.

## 2. CD-ROM structural audit

The exact `CDROM2.iso` image was independently parsed and its object graph checked.

| Object | Count |
|---|---:|
| Volumes | 10 |
| Performances | 10 |
| Patches | 93 |
| Partials | 376 |
| Samples | 562 |

Directory linked lists were checked for valid head/tail pointers, reciprocal links, cycles and complete traversal. Directory and parameter record names were compared. All reference ranges were valid:

- Volume → Performance: 10 edges.
- Performance → Patch: 93 assignments.
- Patch → Partial: 6,790 key assignments.
- 376 distinct Partial records referenced.
- Partial → Sample: 614 component references.
- 562 distinct Samples referenced.
- 1,504 SMT component slots in total; 890 empty.

No orphaned Performance, Patch, Partial or Sample objects were found. This was an independent structural audit against the exact ISO; it is not represented as a run of the repository parser unless separately stated in the parser's own CI evidence.

## 3. PCM extraction audit

The reproducible extractor is `tools/s760_cdrom_extract.py`; its synthetic tests are in `tests/test_s760_cdrom_extract.py`. The detailed extraction record is `docs/s760-cdrom/pcm-extraction-and-wav-bank-validation-2027-01-01.md`.

Results against the exact ISO:

- 562 numbered mono PCM16_LE WAV files.
- 55,553,192 PCM bytes / 27,776,596 frames.
- 6,100 allocated clusters traversed.
- 562/562 FAT chains matched declared cluster lengths and valid end markers.
- Zero shared clusters.
- Zero payloads clamped to allocation.
- Zero PCM hash mismatches when all WAVs were re-read against the manifest.
- ZIP CRC check passed; archive contains the 562 WAVs and `manifest.json`.

Important format/identity findings:

1. Sample directory block 1644 supplies authoritative Sample names and allocation metadata.
2. The 48-byte Sample parameter records at block 4780 are paired to directory entries by array position. Parameter-record names can be stale and are not the join key.
3. Directory entry field +22 is a separate `directory_id` (64–625 in this image), not the zero-based Sample ordinal.
4. FAT block 1028 is followed for exactly the declared cluster count; all chains in this image terminate correctly and are non-overlapping.
5. The PCM extent uses the maximum of the 24.8 end-address fields at parameter offsets +24, +28 and +32, shifted right by eight and bounded by allocated cluster bytes.
6. Sample payload is signed 16-bit little-endian mono PCM.

**Sample-rate caveat:** the 48-byte Sample parameter record has no sample-rate field. WAV output is 44,100 Hz by explicit assumption, recorded as `sample_rate_is_assumed: true` in the manifest. This is not a value read from the ISO and is not hardware-confirmed for every Sample.

## 4. Partial SMT / stereo findings

The Sample directory contains 44 `0x7F L/R` marker entries, forming 22 exact same-stem L/R pairs. All 22 pairs are referenced by Partial records, with 35 Partial/pair occurrences across the 376 Partials.

Component placements:

| Component positions | Occurrences |
|---|---:|
| 1+2 (either order) | 22 |
| 3+4 | 8 |
| 1+3 | 4 |
| 2+4 | 1 |
| **Total** | **35** |

Every occurrence has exactly one L and one R Sample with opposite hard-pan values. 33 have L=-32/R=+32; two have the reverse orientation. Five occurrences use non-adjacent slots. Raw 128-byte Partial records show that all five have full velocity range 1–127, zero fade widths, level 127, zero coarse/fine tune, and opposite hard pans. This rules out a velocity split or fade boundary as the explanation for these five cases, but does not explain why the slots are non-adjacent when the Roland manual describes automatic adjacent stereo assignment to 1+2 or 3+4.

Affected layouts:
- `VL :AcoSynLD`: component 1=L, component 3=R.
- `VL :ResoSQR`: two pairs, components 1+3 and 2+4.
- `VL :Moby`: component 1=L, component 3=R.
- `VL :Macro`: component 1=L, component 3=R.

Do not normalize or rewrite these slot positions. Preserve all four raw component slots and each Sample's exact identity/pan. The discrepancy remains open under [issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42). Detailed evidence: `docs/s760-cdrom/stereo-sample-pair-observations-2027-01-01.md` on PR #45.

## 5. Host CI matrix

All listed runs completed successfully at the recorded heads. These are host-side tests, not hardware acceptance.

| PR | Scope | Python tests | WebPlayer tests | Additional host checks | Actions |
|---|---|---:|---:|---|---|
| #41 | CD-ROM WAV-bank import and playback-source isolation | 45 | 38 | PCM/key-state/app-key C tests, sample-packer, benchmark, ASan/UBSan; S-7 SysEx C and 20 Python protocol tests | [latest run 53210588887](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53210588887) |
| #43 | Roland SMT semantics documentation | 39 | 36 | Same PCM/SysEx host suites and sanitizers | [run 53207221673](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53207221673) |
| #44 | Literal FM-1 physical surface layout | 45 | 40 | Same PCM/SysEx host suites and sanitizers | [run 53210467492 — latest merged-base validation](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53210467492) |
| #45 | Raw Partial SMT parameter decoder | 43 | 36 | Same PCM/SysEx host suites and sanitizers | [run 53208252689](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53208252689) |

For PR #41, the 45 Python tests include six new extractor tests: WAV/manifest output, stale parameter-name handling, bounded extraction, FAT chain early termination, FAT chain overrun, and invalid-image rejection. The 38 WebPlayer tests include the current engine/audio/object-graph/FM-1 surface test set.

The workflows run synthetic fixtures in CI. The proprietary ISO and extracted audio payload are not placed in CI; the exact-image extraction audit was run locally and checksummed separately.

## 6. PR and branch inventory

| PR | Subject | State at this record | Review boundary |
|---|---|---|---|
| [#41](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/41) | CD-ROM WAV-bank import | Open, Draft, unmerged | Includes extractor, import UX, source evidence |
| [#43](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/43) | Roland Partial SMT semantics | Open, Draft, unmerged | Manual + independent byte-map documentation |
| [#44](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/44) | Literal FM-1 physical surface layout | Open, Draft, unmerged | Browser UI geometry and control semantics only |
| [#45](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/45) | Raw Partial SMT decoder | Open, Draft, unmerged | Metadata decoder; no DSP runtime claim |

PR #44's branch had diverged from its PR #41 base. A two-parent merge commit (`8b27bc41885f7a3f6fdf0f73fb991ee3f81539d5`) was added to preserve both histories and incorporate the latest PR #41 base. Fresh full host validation [run #53210467492](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53210467492) then completed successfully on that merged head: 45 Python tests, 40 WebPlayer tests, 5 PCM-host Python tests, 20 S-7 SysEx Python tests, both C host suites, benchmark and sanitizers all passed.

## 7. FM-1 physical surface evidence and limitations

The WebPlayer surface now models the physical FM-1 control positions and labels:

- Left 2×2 encoder block: MASTER / SELECT over PRESETS / ALGORITHM.
- OCT− / OCT+ block below the left encoders.
- Central 240×240 display area.
- Four horizontal right-side encoders KNOB1–KNOB4.
- Function matrix, exactly two rows by six columns:
  - FX, SEL, ENV, LFO, EDIT, GLO
  - HOME, SAVE, ARP, SEQ, PLAY/STOP, REC
- 27 key pads: 11 upper combo pads and 16 lower piano pads.

This is a WebPlayer layout and local browser adapter. It does not establish that physical FM-1 USB/BLE button/encoder events are already mapped to these application actions. Source-level tests are not physical touch/MIDI tests.

The twelve function labels do not imply all corresponding S-760 features exist. FX, ENV, LFO, ARP, SEQ, REC and SAVE have documented unavailable/limited behavior; PLAY/STOP currently stops voices; EDIT is navigation, not a full editor. The FM-1 upper combo legends do not mean the S-760 WebPlayer implements the FM-1's internal FM-synth editing functions.

## 8. Outstanding acceptance and implementation work

1. **iPhone CD-ROM bank acceptance:** import the extracted 562-WAV bank in iOS Safari, select a known Performance/Patch and record actual Sample coverage and audible playback.
2. **Sample-rate evidence:** establish the source/hardware Sample rate before treating the 44.1 kHz assumption as authoritative.
3. **Full SMT runtime:** implement all four component slots, per-component level/pan/tune, velocity ranges/fades, and common Partial TVF/TVA behavior. The decoder is metadata-only.
4. **Stereo semantics:** explain the five non-adjacent pairs with further evidence or hardware comparison. Do not infer a new rule from the current observations.
5. **Loop/root-key runtime:** manifest retains raw loop and original key metadata; importer/runtime does not yet implement original loop playback or complete root-key behavior.
6. **Physical FM-1 acceptance:** test actual button/encoder events, USB/BLE transport, touch target geometry and iPhone Safari behavior on hardware.
7. **GitHub binary asset:** if a hosted archive is required, manually upload the verified ZIP as a Release asset; the current connector cannot perform that binary upload.

The user previously confirmed that a single imported WAV audibly plays on iPhone. That is a baseline for standalone WAV audition only; it is not evidence that the full 562-Sample CD-ROM bank or all SMT modes work.

## 9. Change-control record

No PR has been merged. No firmware was flashed or changed. No deployment was performed. No licenses were changed. The external source repository remains read-only reference material. All new code and findings remain on the respective review branches until the owner authorizes integration.

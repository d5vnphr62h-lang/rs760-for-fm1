# CDROM2 stereo Sample-pair observations

Date: 2027-01-01  
Source: verified `CDROM2.iso`, SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`  
Related: [Issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42), [Roland S-760 Owner's Manual, Partial SMT](https://static.roland.com/assets/media/pdf/S-760_OM.pdf#page=48)

## Source-image inventory

The Sample directory contains 44 names with the `0x7F` marker followed by `L` or `R`. These form 22 exact same-stem L/R pairs. This agrees with the Roland manual's Set Stereo/Mono description: Set Stereo creates a stereo Sample from two mono Samples and appends `-L/-R` (represented here by the `0x7F L/R` marker).

All 22 pairs are referenced by Partial records. Across the 376 Partials, there are 35 Partial/pair occurrences.

## Component placement and pan

| L/R component positions | Occurrences |
|---|---:|
| Component 1 + 2 (either order) | 22 |
| Component 3 + 4 | 8 |
| Component 1 + 3 | 4 |
| Component 2 + 4 | 1 |
| **Total** | **35** |

Every one of the 35 occurrences contains exactly one L sample and one R sample. Their component Pan values are hard-panned in opposite directions: 33 occurrences have L=-32/R=+32; two occurrences have L=+32/R=-32.

The five non-adjacent placements are:
- `VL :AcoSynLD`, Partial `VL :AcoSynLD`: L in component 1, R in component 3.
- `VL :ResoSQR L`, Partial `VL :ResoSQR`: L in component 1, R in component 3.
- `VL :ResoSQR A`, Partial `VL :ResoSQR`: L in component 2, R in component 4.
- `VL :Moby`, Partial `VL :Moby`: L in component 1, R in component 3.
- `VL :Macro`, Partial `VL :Macro`: L in component 1, R in component 3.

The two reversed pan orientations occur in Partial `K4 :K4-BlueEyes3`: one pair occupies components 3+4 and the other components 1+2, with L=+32/R=-32 for both. Preserve the observed data rather than correcting the apparent orientation.

## Evidence boundary / open question

The Roland manual states that stereo Samples are automatically assigned to components 1 and 2, or components 3 and 4, when selected from the indicated starting component. The exact CDROM2 data mostly matches those adjacent placements, but five Partial/pair occurrences use non-adjacent component positions (1+3 or 2+4). The raw bytes and the independent S7xx reader establish the slot order, and the per-component hard pans are consistent with L/R channel assignment; however, the reason for the five non-adjacent layouts is not yet established.

Do not rewrite or normalize these five placements. Next validation should inspect the actual WAV extraction/sample assets and, if possible, compare the affected Partials on S-760 hardware. Until then, the metadata graph should preserve the four slot positions and each Sample's exact identity/pan value. No stereo runtime behavior is implemented by this analysis.


## Raw component-control cross-check for the five non-adjacent uses

The five non-adjacent placements were re-read from the exact source image's 128-byte Partial records. In all five pair occurrences:
- both Samples have full velocity range 1–127;
- both fade widths are zero;
- both component levels are 127;
- coarse and fine tune are zero;
- the two components are hard-panned in opposite directions (L=-32/R=+32).

The affected layouts are:
- `VL :AcoSynLD`: component 1 = L, component 3 = R; components 2 and 4 are empty.
- `VL :ResoSQR`: two full-range stereo pairs occupy components 1+3 (the `L` pair) and 2+4 (the `A` pair); all four components are active.
- `VL :Moby`: component 1 = L, component 3 = R; components 2 and 4 are empty.
- `VL :Macro`: component 1 = L, component 3 = R; components 2 and 4 are empty.

This rules out a velocity split or fade boundary as the explanation for these particular placements. It does **not** establish why the pairs occupy 1+3 / 2+4 while the Roland manual describes automatic stereo assignment to 1+2 or 3+4. Preserve all four raw component positions and per-component pan values. Do not normalize these records or infer a new stereo pairing rule from five observations alone.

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

The two reversed pan orientations occur in the K4 BlueEyes family in Partial `K4 :Dble HelixB`: the L/R component positions are reversed relative to the usual pan values. Preserve the observed data rather than correcting the apparent orientation.

## Evidence boundary / open question

The Roland manual states that stereo Samples are automatically assigned to components 1 and 2, or components 3 and 4, when selected from the indicated starting component. The exact CDROM2 data mostly matches those adjacent placements, but five Partial/pair occurrences use non-adjacent component positions (1+3 or 2+4). The raw bytes and the independent S7xx reader establish the slot order, and the per-component hard pans are consistent with L/R channel assignment; however, the reason for the five non-adjacent layouts is not yet established.

Do not rewrite or normalize these five placements. Next validation should inspect the actual WAV extraction/sample assets and, if possible, compare the affected Partials on S-760 hardware. Until then, the metadata graph should preserve the four slot positions and each Sample's exact identity/pan value. No stereo runtime behavior is implemented by this analysis.

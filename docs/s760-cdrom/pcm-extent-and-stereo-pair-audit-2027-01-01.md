# CDROM2 PCM extent and stereo-pair audit

Date: 2027-01-01  
Source: verified `CDROM2.iso`, SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`  
Related: [Issue #40](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/40), [Issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42)

## Independent format reference

The independent [bmxcode/samplerdisc Roland S7xx backend](https://github.com/bmxcode/samplerdisc/blob/main/src/samplerdisc/fs/roland_s7xx.py) and its [format notes](https://github.com/bmxcode/samplerdisc/blob/main/docs/formats/roland-s7xx.md) document the raw sample filesystem:
- 512-byte addressing blocks.
- Allocation table at block 1028, u16 entries indexed by cluster.
- 18 blocks per cluster (9,216 bytes).
- Sample data begins at block 5548; cluster 2 is the first addressable cluster.
- Sample directory records declare first cluster and cluster count.
- Sample parameter records are index-parallel at block 4780, 48 bytes each.
- Sample addresses are 24.8 fixed point. The furthest end address among the sustain/release loop end fields bounds the sample payload.
- FAT chains must be followed; contiguity must not be assumed.

This is independent implementation evidence. The following counts were recomputed directly from this project's exact ISO, not copied from the other project's sample-library results.

## Results on this CDROM2.iso

| Check | Result |
|---|---:|
| Sample directory entries | 562 |
| Parameter records | 562 |
| Directory/parameter cluster-count mismatches | 0 |
| FAT chains with exact declared cluster count | 562 / 562 |
| Chains ending with a valid end marker | 562 / 562 |
| Clusters shared by multiple Samples | 0 |
| Samples with zero computed frames | 0 |
| Total computed PCM payload | 55,553,192 bytes |
| Total cluster allocations | 1,504? |

The 55,553,192-byte total is computed as two bytes per frame, using the maximum of the parameter record's three end-address fields, clipped to the declared cluster allocation. It is the raw sample payload total, not a WAV archive size.

## Stereo pairs

The 44 Sample names containing the Roland `0x7F L/R` marker form 22 same-stem pairs. All 22 pairs:
- are referenced by the Partial graph;
- have exactly matching computed frame counts between L and R;
- have distinct raw PCM payload hashes (the channels are not duplicates);
- have valid, independent FAT chains with no shared clusters.

This confirms the L/R assets have matching sample lengths in the exact source image. It does not by itself prove correct stereo routing or the meaning of the five non-adjacent SMT component placements documented separately.

## Implementation boundary

The current repository's `web/data/s760-cdrom-graph.json.gz.b64` contains metadata only. The repository does not yet contain the extracted PCM/WAV bank. Issue #40 remains the implementation track for importing extracted WAVs and mapping them deterministically to Sample IDs.

No PCM files were committed or redistributed by this audit. No browser runtime, firmware, or DSP behavior was changed.

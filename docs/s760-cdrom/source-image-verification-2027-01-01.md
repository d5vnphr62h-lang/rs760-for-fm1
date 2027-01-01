# S-760 CDROM2 source image verification

Date: 2027-01-01

## Source identity

The supplied archive was `S760CD(3).zip`. It contains `CDROM2.iso`.

| Object | Size | SHA-256 |
|---|---:|---|
| ZIP archive | 42,681,636 bytes | `678be7c5e02c42f3c86555f7f8ea0b2061c9bc462a1dceb946bc65bba27ab912` |
| `CDROM2.iso` | 606,709,760 bytes | `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618` |

The ISO SHA-256 exactly matches the previously recorded project source hash. The archive is therefore byte-for-byte confirmed as the original source image used for the earlier graph audit.

## Independent structural revalidation

The ISO was extracted locally and checked independently against the parser's documented MR25A directory and parameter-block layout.

| Check | Result |
|---|---:|
| Volumes | 10 |
| Performances | 10 |
| Patches | 93 |
| Partials | 376 |
| Samples | 562 |
| Volume → Performance references | 10 |
| Performance → Patch assignments | 93 |
| Patch → Partial key assignments | 6,790 |
| Distinct referenced Partials | 376 |
| Partial → Sample references | 614 |
| Distinct referenced Samples | 562 |
| SMT component slots | 1,504 |
| Empty SMT component slots | 890 |
| Orphan Performances / Patches / Partials / Samples | 0 / 0 / 0 / 0 |

All directory linked lists were reciprocal and complete. Every parameter-record name matched its directory entry. All checked object references were in range. The image header matched `S770 MR25A`.

These checks independently reproduce the established object-graph counts and show no unreferenced objects in the four linked object classes. They do not prove S-760 hardware playback behavior.

## SMT decoder status

This exact ISO is now available for byte-level validation of the 128-byte Partial records. The field layout implemented in the follow-up decoder remains based on independent S7xx reader/writer evidence. The graph structure and Sample-index references are verified against this ISO; the newly decoded SMT controls, TVF, TVA and LFO fields have not yet been compared with known hardware/display values.

The compact browser graph remains unchanged. No DSP, browser playback semantics, firmware, or deployment behavior is changed by this source verification.

## GitHub binary-asset status

The archive itself has **not** been uploaded as a GitHub Release Asset. The connected GitHub operations available for this workstream can commit UTF-8 repository files but do not expose a binary Release Asset upload operation. This document records the source identity and validation without pretending that the 42.7 MB ZIP is stored in the repository. Upload the ZIP through the repository's GitHub Releases interface and attach it as `S760CD.zip` when a binary asset upload path is available.

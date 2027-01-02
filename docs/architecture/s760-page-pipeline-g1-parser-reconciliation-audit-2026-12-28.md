# S-760 G1 source reconciliation audit — 2026-12-28

**Status:** G1 host parser gate is CI-PROVEN on the exact candidate SHA below. Target RAM and timing remain later G4 gates; no target-integration claim is made.  
**G0 format decision:** OWNER-APPROVED in `s760-page-pipeline-g0-owner-decision-2026-12-28.md`.  
**PR:** #37, draft/open.  
**Current source branch:** `docs/s760-page-request-pipeline-contract-2026-12-28`.

## 1. Exact source snapshots inspected

Current PR branch:
- `firmware/common/s760_sample_page.h` blob `02bd054f7b053fdd7a37ddcd85b47acf9188e324`
- `firmware/common/s760_sample_page.c` blob `112f859f8d60eaabf65b05d56a51b5e1198d4f88`

Pinned earlier page-pipeline source:
- `firmware/common/s760_sample_directory.h` blob `43c58f8215a9b3e9dcc1b2eac93570c22292feed`
- `firmware/common/s760_sample_directory.c` blob `64f691765d38dfa6276207dc0e6bc353309a1f15`
- Pinned source commit: `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`

These are source inspections, not evidence that the pinned parser is present in current PR #37 or that it builds against the current branch.

## 2. Format reconciliation

The inspected current S7PG parser accepts a 44-byte S7PG header plus PCM16 payload, and returns a contiguous `s760_pcm_sample_t` whose PCM pointer aliases the caller's payload. Its accepted payload ceiling is 16,372 bytes.

The inspected S7DR parser describes directory page entries with:
- `frame_count <= 512`;
- `payload_bytes == frame_count * 2`;
- raw PCM16 page payload and a page-payload CRC field.

This matches the G0 decision. S7PG parsing must remain separate from S7DR page loading. Do not feed raw S7DR page bytes to `s760_sample_page_parse()`.

## 3. S7DR parser audit findings

The pinned S7DR parser has useful properties for selective reuse:
- explicit little-endian decoding;
- bounded limits of 64 samples and 512 pages;
- checked directory byte-count arithmetic under those limits;
- directory CRC over the sample and page tables (bytes after the 24-byte header);
- validation passes before publishing decoded output;
- checked `storage_offset + payload_bytes` arithmetic before overlap comparisons;
- complete sequential frame coverage and per-sample page ownership checks;
- no heap allocation and no large temporary directory object on the parser stack.

The following must be retained as explicit G1 tests or review gates:
1. **Quadratic overlap validation:** the parser compares each page extent with all preceding global page entries. At 512 pages the upper bound is 130,816 overlap comparisons. This is bounded, but target cost remains unproven.
2. **Directory RAM footprint:** the public output object contains fixed arrays for 64 sample entries and 512 page entries. Its exact target `sizeof` must be obtained from the PI32v2 compiler; host ABI size is not a substitute.
3. **Storage-offset meaning:** the parser validates 32-bit arithmetic and overlap but does not define the physical storage base/address mapping. G1 must preserve logical offsets and must not invent a flash address.
4. **Header/reserved-field policy:** G1 fixtures must explicitly exercise every encoded header field and determine whether any reserved bytes/bits are required to be zero by the v1 contract. Do not silently add stricter semantics without documenting the v1 rule.
5. **Atomic output:** seed the output with a sentinel pattern and verify byte-for-byte that every failure leaves it unchanged.
6. **CRC vectors:** test empty/null handling, known CRC vectors, exact table coverage, and corrupted header/table cases. Keep directory CRC and page payload CRC distinct.
7. **Storage extents:** test zero-length prevention, offset overflow, touching-but-non-overlapping ranges, exact overlap, containment, and maximum legal extent.

## 4. Integration risks

- The current S7PG parser includes `s760_pcm.h`; the S7DR parser is standalone. Keep the directory layer independent of the contiguous PCM descriptor.
- The current branch's contiguous PCM interface cannot consume a cache page as a whole sample. G1 must not change this API.
- Do not copy queue/cache/consumer modules as part of G1. They belong to G2 and need their own API/atomicity reconciliation.
- No S7DR physical storage reader, page cache, page request queue, paged PCM resolver or audio playback is authorized by the G1 parser work alone.

## 5. G1 implementation and exact-head evidence

The S7DR v1 parser and its public header are now present in the current PR #37 branch:
- `firmware/common/s760_sample_directory.h`
- `firmware/common/s760_sample_directory.c`

Added tests:
- `tests/s760_sample_directory_test.c`: known CRC vector, valid 513-frame sample split over 512 + 1 frames, maximum 512-page directory, exact-touching storage extents, malformed header/version/length/CRC, sample metadata and page geometry, page ownership/index/frame continuity, storage overlap/overflow, configured limits, and unchanged output on rejected inputs.
- `tests/s760_sample_directory_bridge.c` and `tests/test_s760_sample_directory_parity.py`: Python-generated S7DR golden vector checked by the C parser.
- `.github/workflows/s760-g1-directory-parser.yml`: strict C99 plus ASan/UBSan on the exact candidate source revision.

**Exact candidate SHA:** `1ca58c9995ac2956f66e4aec1abc9a45bc0b0a66`

**CI-PROVEN on that exact SHA:**
- [G1 exact-head parser workflow #52394123426](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52394123426) — success. Strict C99 parser tests and Python/C golden-vector parity passed; ASan/UBSan parser tests passed. This run checked out exact SHA `1ca58c9995ac2956f66e4aec1abc9a45bc0b0a66`.
- [Existing pinned-source pipeline workflow #52393968344](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52393968344) — success, but this workflow checks out the separate pinned source commit `a5cd4a67a901b884a444a4987e9e725ccf9b7b80`. It is not evidence that the new current-branch parser is target-integrated.

The exact-head host workflow initially caught a malformed test fixture (the test changed a valid loop start rather than the sample page count). The fixture was corrected and the final exact-head run passed. This is retained as test-development history, not a production parser defect.

### Remaining target gates (G4, not G1 host-parser acceptance)

- Obtain target compiler `sizeof` and linker RAM accounting before any runtime placement decision.
- Measure the parser's worst-case overlap validation cost on PI32v2 before using it on a boot-critical path.
- Keep the 512-page worst-case overlap comparison count (130,816) visible in target timing reports.

The host suite now exercises the 512-page capacity and an adversarial final-page overlap, plus header sizes, two-sample ordering/page-table partition, ownership, page index/frame continuity, metadata limits, storage overflow/overlap, and unchanged output on representative rejected inputs. No target timing, RAM, hardware or playback claim may be inferred from the host tests.

## 6. G1 completion criteria

G1 is complete only when:
- parser source and header are reconciled into the current PR #37 tree without changing S7DR v1 wire semantics;
- valid and malformed fixtures cover all validation classes above;
- maximum-capacity and adversarial overlap fixtures pass;
- output remains unchanged on every rejected input;
- strict host build, ASan and UBSan pass on the exact candidate SHA;
- the report records exact commit SHA, workflow run, compiler flags and test inventory.

No target timing, RAM, hardware or playback claim may be inferred from host tests.

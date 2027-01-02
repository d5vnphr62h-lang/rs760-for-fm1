# S-760 page pipeline — G0 owner decision

**Date:** 2026-12-28  
**Decision status:** OWNER-APPROVED  
**Applies to:** S-760 × FM-1 paged sample streaming architecture  
**Related design:** [S-760 page pipeline integration design](./s760-page-pipeline-integration-design-2026-12-28.md)

## Decision

The canonical streaming-storage page contract is **S7DR v1 with raw PCM16 page payloads**.

- Each S7DR v1 page entry describes raw PCM16 bytes.
- Maximum page geometry remains 512 frames × 2 bytes = 1,024 payload bytes.
- The existing S7DR v1 invariant remains unchanged: `payload_bytes == frame_count * 2`, with `frame_count <= 512`.
- S7PG v1 remains a separate self-describing sample-payload/import format. It is not the streaming page format and must not be passed as an S7DR page payload.
- No in-place reinterpretation of S7DR v1 is permitted. Any future S7PG-backed directory/page representation requires a separately versioned contract and explicit owner approval.

## Consequences

1. The 8 × 1,024-byte cache payload capacity remains the design baseline for raw S7DR v1 pages; total cache RAM must include metadata and alignment.
2. S7DR directory parsing and raw-page validation are the G1 focus.
3. The contiguous `s760_pcm_sample_t` API is not changed by this decision. A separate paged PCM resolver/voice ownership contract remains necessary before playback.
4. This decision does not approve storage-device mapping, physical flash access, PCM playback, target timing claims, firmware flashing, PR merge, or changes to other PRs.

## G1 implementation boundary

G1 may reconcile and test the S7DR v1 directory parser and format vectors. It must preserve the format invariants above and remain independent of storage I/O and audio playback.

Required G1 evidence:
- valid and invalid directory/header/version/length/CRC fixtures;
- sample/page ownership, page-index continuity and complete frame-coverage checks;
- checked storage-offset arithmetic and overlap rejection;
- maximum-capacity and malformed-input tests;
- exact source SHA and reproducible host test result.

G1 must not silently import the old page pipeline wholesale. Before reuse, reconcile parser API, ownership, integer widths, CRC definition, storage offset semantics and target compiler constraints against the current PR #37 source tree.

## Still-open owner decisions

This approval does not decide:
- page-miss audio behaviour (phase advance plus silence remains the recommendation);
- media replacement while voices or release tails are active;
- maximum acceptable RAM budget after target measurements;
- whether looping is disabled in the initial paged PCM implementation.

These decisions remain gates for the later integration stages that depend on them.

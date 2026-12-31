# Roland S-760 × FM-1 — Interspecs cross-repository audit

**Audit date:** 2026-12-31  
**Authority rule:** For Roland-specific implementation, source, tests, build evidence and project status, `rs760-for-fm1` is authoritative. `fm1-interop-specs` is a secondary index of reusable principles and cross-project evidence; it must not override a newer Roland source record.  
**Scope:** Documentation and evidence reconciliation only. No product implementation, test behavior, firmware, physical storage, licensing, deployment, merge or hardware operation is changed or authorized by this audit.

## 1. Audited repository identities

| Item | Exact identity at audit |
|---|---|
| Roland repository | `d5vnphr62h-lang/rs760-for-fm1` |
| Roland PR #37 | Draft / open / unmerged; branch `docs/s760-page-request-pipeline-contract-2026-12-28`; head `a815695d92539a6e2e0fa222f50807f31c18e743` |
| Latest functional G2 diagnostic source | `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b` |
| Relationship | PR #37 head is three documentation-only commits ahead of `fdec0e`; compare shows changes only to the G2 diagnostic report and probe plan. |
| Interspecs PR #19 | Draft / open / unmerged; branch `draft/central-validation-hub`; head `e895d9e9f95cdd23fc7b4460acede3a3a2baa8aa` |
| Interspecs PR #20 | Draft / open / unmerged; branch `docs/fm1-firmware-research-cross-project-2026-12-27`; head `2cd14e1e401f8ea2e78f0a9615a60bedb893f2b0` |

These are branch/PR snapshots, not claims that either PR is merged or that all referenced runs are the latest runs in GitHub.

## 2. Source-of-truth and propagation policy

1. Roland owns the normative S-760 implementation contract: S7 formats, sample directory, request queue, cache, storage adapter, PCM integration, FM-1 mapping, target assumptions, project tests and Roland hardware acceptance.
2. Interspecs may index a Roland result only by citing the exact Roland commit, exact test/workflow run and its evidence class/limitations.
3. If an Interspecs snapshot is older or conflicts with Roland, mark the Interspecs item stale/superseded and link to the Roland record. Do not copy the older status into Roland.
4. Reusable principles may be stated centrally, but numeric queue/cache capacities, interrupt priorities, memory layout, timing limits, firmware mappings and S7 protocol semantics remain Roland-specific unless separately approved by every adopting project.
5. A green host or target-toolchain build does not become runtime or physical-hardware evidence through central indexing.

## 3. Reconciliation findings

### 3.1 Stale Interspecs Roland evidence

The Interspecs PR #19 evidence register at `e895d9e...` contains older Roland records:

- `s760.page-host.52360864095` refers to source `a5cd4a67...` and says the current PR #37 tree lacks the queue, consumer, cache and directory modules.
- `s760.target-link.a5cd.52333889532` is explicitly tied to the older `a5cd4a67...` source.
- The register has no separate record for the later isolated PI32v2 G2 diagnostic build at `fdec0e...`.

The first limitation is stale when read against the current Roland PR #37 head: the following files are present in that tree:

- `firmware/common/s760_page_request_queue.c`
- `firmware/common/s760_sample_page_request_consumer.c`
- `firmware/common/s760_sample_page_cache.c`
- `firmware/common/s760_sample_directory.c`

The older evidence remains valid for the older source SHA and must remain historical. It must not be used to describe current PR #37 source presence.

### 3.2 Current G2 diagnostic evidence boundary

The latest functional diagnostic source is `fdec0e8845f3a7a0e5286c8ac9e0e8771c71662b`. The current PR #37 head is three commits ahead, with the compare showing only documentation changes in:

- `docs/validation/S760_G2_PI32V2_DIAGNOSTIC_COMPILE_LINK_REPORT.md`
- `docs/validation/S760_G2_PI32V2_INTERRUPT_AND_PUBLICATION_PROBE_PLAN.md`

The isolated PI32v2 compile/link run is [52868202395](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202395). The associated exact-source host G2 run is [52868202363](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202363), and the G1 parser run is [52868202452](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52868202452).

Independently verified artifact hashes recorded in the Roland diagnostic report:

- ZIP SHA-256: `35ad6da37d97644e43d29e7ced19334d5a5d7e1366553f72c2cf29ce59f82a39`
- ELF SHA-256: `4c63f2e30ddbfe60dfdee229a3140828e3f2a222522e415e10dc5f7dc1b08987`

Evidence classification: isolated target-toolchain compile/link, disassembly, symbol and section inspection. It is not a full production application link, proof of live G2 object allocation, real ISR/application integration, target atomicity, runtime timing, physical playback or hardware acceptance. The readiness probe uses test sentinel/state and the application audio callback remains outside this integration claim.

### 3.3 S7DR / S7PG terminology correction

The Roland G0 decision is authoritative:

- S7DR v1 describes the directory and streaming-page table.
- S7DR page entries describe raw mono PCM16 page payloads, up to 512 frames / 1,024 bytes.
- S7PG v1 remains a separate self-describing sample-payload/import format.

Any cross-project text saying “S7PG/page payload becomes READY” is ambiguous and should be corrected to “raw S7DR page payload becomes READY after exact-length read and integrity validation.” Do not imply that S7PG is the streaming storage-page format.

### 3.4 G3 and physical storage remain open

The G3 voice-ownership and PCM-adapter contracts are design constraints, not implementation evidence. The current contiguous PCM engine has no paged-source resolver or mandatory cache-handle retirement path. Page pin ownership must cover interpolation, page transitions, release tails, voice stealing, natural end and error retirement.

Still-open owner decisions include page-miss audio behaviour, interpolation when the adjacent page is unavailable, phase policy during prolonged misses, looping, media-generation changes, maximum simultaneous pins and the full RAM budget.

The physical storage adapter and safe internal flash allocation remain unapproved. The previously proposed `0xB7000–0xE0000` range was withdrawn after cross-firmware conflicts were identified. No physical flash address, writer, migration or rollback behavior is approved by this audit.

### 3.5 Roland PR #21 scope discrepancy

Roland PR #21 is described as a documentation-only S7/Interspecs boundary note, but its changed files include `.github/workflows/deploy-s760-alpha.yml` as well as `docs/INTEROP_SPECS_BOUNDARY.md`. The workflow adds a manual GitHub Pages deployment path. It was not run in this audit and no deployment is claimed.

The PR description should be amended to disclose the workflow addition, or the workflow should be separated from the documentation-only change. This is a scope/traceability finding, not evidence of an actual deployment.

## 4. Corrected shared-vs-project-specific boundary

| Reusable principle for Interspecs | Roland-specific application (owned by Roland) |
|---|---|
| Generation-scoped asynchronous validity | Sample-directory/page generation and stale S7DR request/completion rejection |
| Publish only validated data | Exact-length read and integrity validation before raw S7DR page publication |
| Bounded handoff and explicit backpressure | 16-entry ring / 15 usable entries, max-eight consumer drain, queue/cache-full and storage-failure behavior |
| Explicit ownership lifetime | Cache-page pin and per-voice handle lifecycle through release tails and voice retirement |
| Realtime separation | Directory parsing, storage access, CRC and page loading outside ALNK0 |
| Evidence layers remain distinct | Roland host CI, PI32v2 object/isolated probe, full application link/map, target runtime and physical FM-1/S-760 validation |

The Roland numeric values and implementation choices in the right-hand column are not generic requirements.

## 5. Required documentation corrections

### Roland repository

- Keep this audit as the Roland-local authority record and link it from the existing Roland/Interspecs reconciliation note.
- Correct the S7PG/S7DR wording in the shared-principle mapping.
- Keep the latest diagnostic source SHA and its isolated evidence boundary visible.
- Preserve all historical run records with their original tested SHAs.

### Interspecs repository

- Mark the stale `a5cd4a67...` Roland source-presence statement as historical/superseded for current PR #37.
- Add a new Roland record for the current source baseline and the isolated G2 diagnostic evidence, with limitations.
- Link to this Roland audit and state explicitly that Roland is authoritative for Roland-specific status.
- Do not copy Roland's queue/cache numbers or target interrupt assumptions into shared normative requirements.

## 6. Next engineering sequence

1. Finish documentation/evidence synchronization on exact PR branch heads.
2. Provide an FM-1-readable diagnostic presentation for the isolated probe; compile/link only, with no flash.
3. Obtain owner-approved target test authorization before running the probe on hardware.
4. Close G2 target-runtime questions: CLI/ALNK0 masking, nesting, byte/word access assumptions, readiness before production ISR access, IRQ-mask duration, real instance allocation and main-loop budget.
5. Resolve G3 owner decisions and implement the paged-source resolver plus mandatory voice-retirement ownership path.
6. Only after the above, proceed to full application target integration and separate physical storage/hardware gates.

## 7. Non-actions

This audit did not merge PRs, deploy Pages, change product runtime source, alter test behavior, write/erase physical storage, flash firmware, change licenses or perform hardware validation.


## 8. Follow-up: FM-1 display-equipped G2 diagnostic build

The diagnostic-screen follow-up is now compile/link verified. Exact-head PR workflow [#52961845342](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52961845342) passed on source commit `c0d94bb20d29944d2e2750fb472ae63216048940`. The same exact PR head also passed G1 parser workflow [#52961845356](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52961845356) and G2 host workflow [#52961845351](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52961845351).

The diagnostic artifact [18329345232](https://api.github.com/repos/d5vnphr62h-lang/rs760-for-fm1/actions/artifacts/18329345232) was downloaded and independently inspected:

- ZIP SHA-256: `713a077aa7f1da861ad65c64f180fcf8f0c3a19f4fd90436283220b3df864a1e`.
- ELF SHA-256: `e4492e5a365b505f6a9b68c65888fbfbcea94e16021b3517321b7cceeedee59b`.
- All 13 entries in the embedded artifact manifest independently match.
- Undefined-symbol report is empty.
- Toolchain is PI32v2 LLVM 23.1.7-2; Dinghy input revision is `14cda7a85d867d9fce7fdc1359b811866cad360e`.
- The linked ELF contains the LCD initialization and text drawing symbols alongside the G2 readiness and interrupt probe symbols. Reported section sizes are .text 13,376 bytes, .bss 4,744 bytes, .pool 7,680 bytes and .noinit 64 bytes.

The display is therefore compile/link verified in the isolated diagnostic image. It is not target-executed. IRQ-1 is not invoked by `app_main()` and remains NOT RUN. The sentinel and shared-state checks still use probe-owned objects, not production G2 queue/cache/directory/workspace instances. The image is not a full production application link or flashable release. No physical target, interrupt arbitration, atomicity, vector-level nesting, WCET, storage latency or playback result is claimed.

This follow-up does not authorize or perform firmware flash, merge, physical storage access or deployment.

### 8.1 Exact-current-head recheck

The display-equipped isolated diagnostic was rebuilt on the current PR #37 head `f4f31e77db5d78c14a8f83858b629a22c594f72a`. Workflow [#52962275914](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52962275914) passed; exact-head G1 parser [#52962275822](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52962275822) and G2 host [#52962275849](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52962275849) also passed.

The current-head artifact [18328044823](https://api.github.com/repos/d5vnphr62h-lang/rs760-for-fm1/actions/artifacts/18328044823) was independently downloaded: ZIP SHA-256 `e15e8d7752d2bb65f1be714f0c8cc614e1fe4089d8f8f4c624e9b5d36d07422d`; ELF SHA-256 `e4492e5a365b505f6a9b68c65888fbfbcea94e16021b3517321b7cceeedee59b`. All 13 embedded manifest entries passed; the undefined-symbol report was empty. The ELF hash is identical to the earlier exact-source run.

The current PR head is therefore compile/link verified for the isolated display-equipped diagnostic. No physical target execution, IRQ-1 runtime result, production G2 integration, timing or playback is proven. No flash or merge was performed.

# Roland S-760 × FM-1 integration audit — 2027-01-02

**Audit date:** 2027-01-02  
**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Scope:** current PR/branch topology, exact-head CI evidence, tested-but-unmerged work, stale or incomplete test claims, and dependencies on Interspecs.  
**Authority:** this file is the Roland-local record for Roland implementation and test status. The central cross-project companion is [Interspecs/Roland integration audit](https://github.com/d5vnphr62h-lang/fm1-interop-specs/blob/draft/central-validation-hub/docs/audits/interspecs-roland-integration-audit-2027-01-02.md).

## 1. Executive findings

1. PRs #41, #43, #44 and #45 all have successful full host CI on their recorded current heads, but all four remain Draft/open/unmerged.
2. The latest CD-ROM bank import work is not in `main`. PR #41 is stacked on `work/s760-physical-function-keys-2026-12-31`; that physical-function branch is 255 commits ahead and 104 behind `main`. This is a material integration-topology issue that must be resolved explicitly before any mainline integration.
3. PR #45 was synchronized with the current PR #43 head on 2027-01-02 using a two-parent merge commit that preserved the decoder tree. The combined head passed all four full-host-validation jobs; PR #45 remains Draft/open/unmerged.
4. The full 562-WAV source bank has been extracted and audited, but the complete mobile CD-ROM acceptance test has not been performed. The user's iPhone confirmation covers a single standalone WAV only.
5. The Partial SMT decoder and documentation are not a full SMT playback implementation. Four component slots, per-slot controls, velocity/fade semantics, shared Partial TVF/TVA, loops and full root-key behavior remain incomplete.
6. PR #37 has green exact-head G1 parser, G2 host and isolated PI32v2 compile/link workflows. This is not production application integration, target runtime proof or physical playback. G3 page/voice lifecycle remains design-only.
7. Several older PRs have tests on predecessor commits or feature branches but no exact-head result for the current PR head. Those must be labelled stale/unverified, not green.
8. No PR was merged, no firmware was flashed, no deployment or physical storage write was performed by this audit.

## 2. Current branch and PR topology

### 2.1 Mainline versus current feature base

- Observed `main`: `b9905b7b4d9b1c4053ab4ab28bf157ac9a82ac15`.
- Current physical-function base: `work/s760-physical-function-keys-2026-12-31` at `1c65918671482b414d524675045caf0b0c22e5ff`.
- Compare `main` → physical-function branch: **255 ahead / 104 behind / diverged**.
- PR #41 is a child of that physical-function branch; its current branch includes the CD-ROM import work and the documentation-only audit updates recorded here. PR #41 itself is not a PR against `main`.
- PR #43 is a separate four-commit child of the physical-function branch.
- PR #44 is a child of PR #41 and contains the two-parent base synchronization already recorded in the PR #41/#44 history.
- PR #45 is a child of PR #43, but is currently two commits behind that base.

Do not flatten these relationships into a claim that the latest PRs are already integrated. Before integration, an owner-approved plan must identify which physical-function and Alpha/integration history is intended to reach `main`, then reconcile the 104-commit mainline divergence. Do not force-push, rewrite or merge branches as part of this audit.

### 2.2 Latest exact-head CI matrix

| PR | Head SHA | Exact-head run | Result | State |
|---|---|---|---|---|
| #41 CD-ROM WAV-bank import | `df0d737a8a89115f70ba0f0a97d25143b152e04e` | [#53210704660](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53210704660) | PASS | Open / Draft / unmerged |
| #43 Partial SMT semantics | `24e99540e5d0ec8925785d76c8e0a0374a2f2d75` | [#53207221673](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53207221673) | PASS | Open / Draft / unmerged |
| #44 literal FM-1 surface | `76c532a91e219acd9d85c0c1480dc1e3620389c6` | [#53210481292](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53210481292) | PASS | Open / Draft / unmerged |
| #45 raw SMT decoder + #43 sync | `75f9fd35805415f4ef1a6f6966a4efc40d5f5a48` | [#53229822957](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53229822957) | PASS (4/4 jobs) | Open / Draft / unmerged |

These are host-side suites. They do not prove physical FM-1 controls, physical USB/BLE, complete CD-ROM-bank playback, target runtime concurrency or full firmware behavior.

## 3. Tested but not integrated

### 3.1 CD-ROM source, extraction and bank import — PR #41

- Exact current PR #41 head `df0d737a...` passed full host validation in run #53210704660.
- The current branch includes the CD-ROM extractor, synthetic extractor tests, import UX, deterministic Sample identity mapping and the consolidated evidence index.
- Source ISO audit and 562-WAV extraction are locally checksum-verified and documented. The extracted audio archive is not committed; its checksum and reproducible extraction process are recorded.
- The single-WAV iPhone audition is confirmed, but does not prove that the imported 562-WAV bank resolves the original CD-ROM Patch → Partial → SMT slot → Sample → PCM path.
- Remaining acceptance: import the complete bank in iPhone Safari, select a known Performance/Patch, record missing/loaded Sample IDs and confirm audible original Sample playback.
- The Sample rate is still an explicit 44.1 kHz assumption because the 48-byte Sample parameter record has no sample-rate field.

### 3.2 Partial SMT semantics and raw decoder — PRs #43 and #45

- PR #43's manual-derived semantic documentation passed its exact-head CI.
- PR #45's raw component parameter decoder and evidence notes passed its exact-head CI.
- **Synchronization completed:** PR #45 now contains PR #43 head `24e99540e5d0ec8925785d76c8e0a0374a2f2d75` as its second parent. New merge head `75f9fd35805415f4ef1a6f6966a4efc40d5f5a48` compares 23 ahead / 0 behind PR #43, and GitHub reports the PR as mergeable. The PR #45 workflow file was checked at both heads and is byte-identical (`3c37f5ec92e12feeb084887dea7820f626bebb0a`).
- The decoder is metadata-only. It does not implement full four-slot SMT playback, per-component gain/pan/tune, velocity ranges/fades, common Partial TVF/TVA, loop playback or complete root-key behavior.
- Preserve all four raw component slots and original Sample identities. The five non-adjacent stereo placements remain unexplained; do not normalize them or infer a new general rule.
- Preserve raw pan values 34, 35 and 37 and TVF raw byte 255 until exact enum semantics are proven.
- Issue #42 remains open.

### 3.3 Literal FM-1 surface — PR #44

- Browser/UI geometry and automated interaction tests passed on exact head `76c532a...`.
- The UI includes the physical control labels and 27-key layout, but the passing suite does not prove that actual FM-1 button/encoder messages are mapped to application actions.
- Stock V16 MIDI behavior, RemoteFM1 custom firmware and project-specific host mappings must remain separate. No physical control capture or USB/BLE acceptance is recorded.

### 3.4 G1/G2 page request pipeline — PR #37

Exact PR #37 head `c4fcec7b9bee35f087bec2e3772765fde6e00edd` passed:

- [G2 host tests #52962436859](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52962436859)
- [G1 parser tests #52962436942](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52962436942)
- [Isolated PI32v2 compile/link #52962436912](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52962436912)

PR #37 remains Draft/open/unmerged and six commits behind its `main` base. The code includes G1 parser and isolated G2 queue/cache/consumer modules. The target workflow compiles and links an isolated diagnostic image; it does not prove production application integration, live ISR/foreground ordering, target atomicity, WCET, storage latency, complete application RAM fit or physical playback.

G3 remains design-only. The existing contiguous PCM engine has no paged-source resolver and no mandatory cache page-handle retirement path. The lifecycle must be proven for voice steal, natural sample end, release-tail completion and phase overflow before G3 is called implemented.

### 3.5 S7BC validator and SDK provenance — PRs #33 and #30

- PR #33 host validator code passed at code commit `1cc53baa...`. Current PR head is now `6c71a4bad37f5f9c1c469f29c774fffd52598ebc`; test-only follow-up adds null-argument, second reserved-header word, invalid S7DR page-reserved-field and view-nonpublication cases. A focused local strict-C99 harness based on the current source logic passed, but no exact-current-head GitHub Actions run was returned. The PI32v2 probe in the PR description compiled/linked the existing application and did not compile/link S7BC into it.
- S7BC remains a host/package-format proposal. No safe internal flash allocation is established; the previously proposed range was withdrawn. No target flash map, writer, migration or rollback is approved.
- PR #30 SDK provenance checks passed on its exact head `a5f27b18...`. This verifies pinned SDK inputs only; it is not a complete `.fwsc` package build.

## 4. Older WebPlayer branches with incomplete current-head evidence

| PR | Recorded state | Audit finding |
|---|---|---|
| #25 | Open/Draft; exact run #51964608915 passed on `5aa063a...` | Good host evidence on Alpha branch; not in `main`. PR #27 was merged into #25's branch only. Mobile real-bank acceptance remains open. |
| #26 | Open/Draft; current head `4fa1d5c...` | Recorded run was on an earlier SHA; B14 was added afterward. No exact-current-head rerun found. |
| #38 | Open/Draft; current head `4d56a050...` | PR description cites an older passing browser suite, but no Actions run for this current SHA was found. |
| #39 | Open/Draft; current head `87fa82a...` | No workflow run found for current head. Diagnostic code is not proof of audible iOS output. |
| #22 | Open/Draft; exact runs #51881096451, #51881096409, #51881380200 and #51881380203 cited in PR | Geometry host tests passed on recorded commits; physical Safari/Chrome and FM-1 acceptance remain separate. |
| #29 | Open/Draft | Rebuild proposal and validation description; no current exact-head CI run found. |

Treat missing exact-head evidence as UNVERIFIED, not as a failure and not as a pass. Rerun only after deciding that the branch remains in the integration plan.

## 5. Cross-project boundary and cleanup findings

- Interspecs v0.3 (`F0 7D 03`) and Roland S7 SysEx v1 (`F0 7D 53 37 01`) are different wire protocols. The shared `0x7D` placeholder does not make them compatible. Keep their parsers and fixtures separate.
- Reusable principles such as generation-scoped validity, publish-after-validation, bounded handoff/backpressure, ownership lifetime and evidence-layer separation may be indexed centrally. Roland-specific capacities, IRQ assumptions, S7 semantics, PCM/page behavior and physical storage details stay in this repository.
- PR #37 still contains a mixed-scope cross-project reconciliation document. Its own review comment calls for moving generic principles to Interspecs while retaining S-760-specific constraints here. No such split was observed in the current branch.
- PR #21's documentation-only description understates its diff: the prior audit found a deploy workflow addition as well as the boundary document. No deployment was performed. The PR scope should be corrected or the workflow separated.
- The Interspecs central evidence register contains an older Roland PR #37 record describing an older source SHA where G2 modules were absent. Keep it historical; do not use it as the current PR #37 status. The exact current PR #37 runs above are the relevant evidence.

## 6. Prioritized action ledger

| Priority | Work | Exit criterion |
|---|---|---|
| P0 | PR #45 synchronized validation | COMPLETE: #43 head incorporated; full host validation passed on exact merge head `75f9fd3`. |
| P0 | Mainline integration topology | Owner-approved reconciliation plan for the physical-function branch (255 ahead / 104 behind `main`) and its stacked children. No implicit merge of the whole stack. |
| P1 | Current-head test evidence | Rerun #26, #33, #38 and #39 only if retained; otherwise mark their current heads unverified/retired in the handover. |
| P1 | Full CD-ROM mobile acceptance | 562-WAV import, known Performance/Patch, Sample coverage and audible playback in iPhone Safari. |
| P1 | SMT runtime | Evidence-backed four-slot semantics and browser/C parity tests; keep unexplained raw values lossless. |
| P1 | G3 lifecycle | Implement and test page-handle ownership/retirement before PCM integration. |
| P1 | S7BC safety | Complete firmware/bootloader map and migration/rollback contract before any physical storage allocation. |
| P2 | FM-1 physical controls | Capture actual stock V16 messages and validate button/encoder-to-app mapping over supported USB/BLE paths. |
| P2 | Cross-repo document cleanup | Split generic principles into Interspecs and keep S-760 implementation details local. |

## 7. Change-control

This is a documentation-only audit. It does not authorize or perform PR merges, branch rewrites/deletions, firmware flash, physical flash writes, deployment, license changes or hardware tests. All CI claims are tied to the exact SHA and run cited above.


## 8. Follow-up — PR #45 synchronization and source recheck (2027-01-02)

- Created merge commit `75f9fd35805415f4ef1a6f6966a4efc40d5f5a48` with previous PR #45 head `b0b9fdb12eacd21a09ccdb7a6c2413fac9a53a32` as first parent and PR #43 head `24e99540e5d0ec8925785d76c8e0a0374a2f2d75` as second parent. The tree was preserved from PR #45; the CI workflow file was identical on both input heads. The PR branch was advanced with an expected-head lease; no PR was merged.
- Full host validation [run #53229822957](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53229822957) passed on the exact merge head. All four jobs passed: Python host tests, WebPlayer tests, PCM host tests/benchmark/sanitizers, and S-7 SysEx host tests.
- PR #45 remains Draft/open/unmerged. The combined candidate is host-CI validated only; no physical S-760 playback, FM-1 transport or target hardware behavior is claimed.
- Reopened the supplied source archive and confirmed ZIP SHA-256 `678be7c5e02c42f3c86555f7f8ea0b2061c9bc462a1dceb946bc65bba27ab912`; its only member is `CDROM2.iso`, 606,709,760 bytes, SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`.
- Independent raw-byte recheck of all 376 Partial records confirmed 614 active component slots, 890 empty slots, the documented pan distribution including unresolved raw 37 in `CRY:Oyster Shell` component 2, and TVF filter-mode bytes 255/0/1. Five non-adjacent stereo-pair placements remain unresolved; all raw slots and values must be preserved. This was a raw-source recheck, not execution of the repository parser or hardware validation.


### Official Sample Pan semantics follow-up

The Roland S-760 Owner's Manual, Advanced Operation pp. 3-25–3-26, confirms the Sample Pan modes Random, Key+, Key- and Alternate; Alternate hard-pans successive key presses left/right. It also confirms that stereo Sample selection from component 1 or 3 automatically assigns L32/R32. See the [official manual](https://static.roland.com/assets/media/pdf/S-760_OM.pdf#page=50). The independent ConvertWithMoss S7xx reader documents raw values 33=Random, 34=Key+, 35=Key-, but the inspected source does not establish the numeric encoding for Alternate. Therefore raw value 37 remains unresolved: do not label it Alternate or implement alternating pan without an authoritative byte map or a known S-760 display/data capture. This narrows the semantic question but does not close it.


### S7BC validator coverage follow-up (2027-01-02)

PR #33 head advanced to `6c71a4bad37f5f9c1c469f29c774fffd52598ebc` with test-only additions covering null arguments, the second reserved S7BC header word, invalid S7DR page reserved-field rejection despite valid recomputed CRCs, and unchanged published view on rejection. A focused strict-C99 local harness based on the current validator/directory source logic passed. No exact-head GitHub Actions result was returned for this SHA; record it as local focused PASS / GitHub CI UNVERIFIED, not as a full host-suite pass. The existing `tests/run_s760_pcm_tests.sh` includes the S7BC test binary, but the current workflow's pull-request base filters do not include PR #33's `main` base, and the available connector did not expose a workflow-dispatch action.


### WebPlayer exact-head CI recheck — PRs #26, #38 and #39 (2027-01-02)

This follow-up supersedes the older WebPlayer matrix above where newer exact-head evidence exists.

| PR | Exact head | Workflow evidence | Result |
|---|---|---|---|
| #26 WAV feedback / graph timeout | `4fa1d5c1e74dd72bf246023010b8ca40074b74a6` | No `pull_request` or `push` run returned for this SHA. The workflow at this head only lists two explicit push branches and two explicit PR base branches; the current branch/base is not confirmed to match either list. | UNVERIFIED |
| #38 standalone WAV audition | `4d56a050d4b7222d3695f8b4298dd9cfb58cd7d9` | [push run #53007472258](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53007472258) checked out this exact SHA; all workflow steps passed. | PASS |
| #39 iOS AudioContext diagnostics | `87fa82abfe05096e9eedb7a64ee4654c365d172a` | [push run #53035128228](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53035128228) checked out this exact SHA; the job failed in `npm run test:web`. | FAIL — 35/36 tests passed |

PR #39 failure is specifically the existing surface-contract assertion in `tests/s760_fm1_surface.test.mjs`: it requires `--case:#292c30`, while the PR head changes the chassis variables to `--case:#302b31`, `--case-hi:#39333a`, and `--case-low:#1b181d` (commit `87fa82a`, “Add subtle burgundy graphite chassis tint for iOS preview”). The 35 other WebPlayer tests passed, including the new `ensureAudio` rejection test. Syntax checks and committed runtime-graph validation also passed before the failing test. Later workflow steps were skipped after the failure.

This is a design-contract conflict, not evidence that the AudioContext diagnostic implementation itself failed. The CSS tint is a deliberate change but the test still encodes the earlier Roland-charcoal token. Do not silently weaken the palette test or revert the tint: decide whether the intended S-760 chassis contract is the original charcoal or the newer subtle burgundy graphite, then update the stylesheet/test as one reviewed decision. PR #39 should remain unaccepted until the contract is reconciled and the full exact-head workflow is green.

PR #38's successful run corrects the previous statement that its exact head lacked CI evidence. The run was triggered by `push`, not `pull_request`; it still validates the exact head. PR #26 remains unverified. Do not equate missing trigger evidence with a failing test.

No code was changed in this follow-up. No PR was merged, no deployment or hardware test was performed.


### WebPlayer CI remediation follow-up — 2027-01-02

**PR #39 palette contract reconciled and exact-head host CI passed.** The stale surface assertion in `tests/s760_fm1_surface.test.mjs` expected the previous `--case:#292c30` token. The source change was explicitly introduced by commit `87fa82abfe05096e9eedb7a64ee4654c365d172a` titled “Add subtle burgundy graphite chassis tint for iOS preview”. Updated the test-only assertion to require `--case:#302b31`, `--case-hi:#39333a` and `--case-low:#1b181d`, retaining the existing white/black key checks and exclusion of FM Tune accent colours. Test commit: `b5991957bc73814cfcbcf82574b83212db7d0c63`. Exact-head workflow [#53239272248](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239272248) completed SUCCESS; all steps passed, including syntax checks, runtime graph integrity, `npm run test:web`, MR25A CD-ROM graph decoder tests and PCM/key-state/sample-packer host tests. This is host CI only; it does not prove audible output on physical iOS hardware.

**PR #26 workflow trigger corrected; full browser integration run pending at audit write time.** Confirmed the branch workflow did not include PR head `fix/s760-import-feedback-integrated-2026-12-26` in its push filters (nor its base `integration/s760-followups-2026-12-25` in pull_request filters). Added the PR head branch to the push filter in `.github/workflows/s760-lazy-zip-tests.yml`, which runs `npm run test:web`, installs Playwright/Chromium, runs `npm run test:browser` (including B14 same-file reselection), and executes the B01–B17 real-app event scenarios. Trigger commit: `7c5d982348da03b6d2861fd12a4253e9904db154`. Exact-head run [#53239262284](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239262284) was created and was still in progress at the time of this document update: syntax checks, browser host tests and Playwright integration tests had passed; the B01–B17 event-scenario step was still running. No overall PASS is claimed until the job completes.

These changes are limited to a workflow trigger and a test expectation. PR #26 and #39 remain Draft/open/unmerged. No runtime product code, deployment, firmware, physical storage or hardware state was changed.


### Control Room governance acknowledgement and latest WebPlayer CI disposition — 2027-01-02

**Workstream:** `CR-RS760`  
**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Control Room check:** The current central intake is [Moog Control Room issue #245](https://github.com/d5vnphr62h-lang/moog55/issues/245), whose latest body points to action-plan branch `audit/control-room-action-plan-2027-01-02` at `41401d43882e0364cca23f3c2405b074bf38c73b` and requires exact-head evidence, direct handoff, explicit NOT-RUN/NOT-OBSERVED and no merges/flash/deploy without owner approval. The latest comments checked (through 2027-01-02 07:13 UTC) concern M55 MIDI, InterSpecs and M55 firmware; no Roland-specific `CR-DEC-RS760-*` decision was present. The M55-only technical plan is not treated as a Roland product decision. The owner-issued central governance decision dated 2027-01-02 is applied as the current cross-workshop reporting/process instruction.

**Current PR/branch state:**

| Item | Branch HEAD | PR base SHA | Ancestry | Exact-head CI |
|---|---|---|---|---|
| PR #26 WAV import feedback / graph timeout | `7c5d982348da03b6d2861fd12a4253e9904db154` | `888fcec53568ab2e94120504d6da7ad2a83a93ad` | 8 ahead / 0 behind; compare status `ahead` | [run #53239262284](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239262284) — **PASS**, all job steps completed, including `npm run test:web`, Playwright browser integration (B14 same-file reselection), B01–B17 real-app event scenarios and offline reviewer ZIP build/upload. |
| PR #39 iOS AudioContext diagnostics | `b5991957bc73814cfcbcf82574b83212db7d0c63` | `d3823461b0e969333b42b380d29b4175fd4835db` | 10 ahead / 20 behind; compare status `diverged`; GitHub PR metadata currently `mergeable=false` | [run #53239272248](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239272248) — **PASS**, all job steps completed, including full `npm run test:web`, runtime graph, MR25A decoder and PCM/key-state/sample-packer host tests. |

**Interpretation and boundary:** PR #26 has green exact-head host/browser CI and a clean ancestry relation against its stated base. This does not prove Safari/Chrome on physical iPhone/Android or validation of the complete 562-WAV source bank; those remain **NOT-RUN**. PR #39's exact-head host CI is green after the palette test was aligned with the intentional burgundy-graphite CSS. However PR #39 is **BLOCKED for integration review** until its 10-ahead/20-behind divergent ancestry and `mergeable=false` state are reconciled. Do not merge or rebase it silently; first review the 20 base-only commits and conflict surface against the exact head. The PR's diagnostic tests do not prove audible output on physical iOS hardware; that remains **NOT-OBSERVED / NOT-RUN**.

**Changes in this follow-up:** PR #26: one workflow push-filter addition on exact head `7c5d982...`; PR #39: test-only palette contract correction on exact head `b599195...`. No product runtime changes in this follow-up. Both PRs remain Draft/open/unmerged. No deployment, firmware flash, physical storage write, hardware test or licence change occurred.

**Proposed next steps:** (1) retain PR #26 as exact-head CI PASS; separately plan iPhone Safari/Android Chrome and full-bank acceptance when owner authorizes physical/device testing; (2) perform a source/ancestry review of PR #39's 20 base-only commits and changed files before deciding whether a clean rebase/port is appropriate; do not merge. No physical hardware test or deployment is authorized by this report.


### Control Room follow-up — PR #39 bounded ancestry review (2027-01-02)

Under **`CR-DEC-RS760-001`**, completed a read-only ancestry and changed-file review. PR #39 head `b5991957bc73814cfcbcf82574b83212db7d0c63` and base `work/s760-physical-function-keys-2026-12-31` at `1c65918671482b414d524675045caf0b0c22e5ff` share merge base `d3823461b0e969333b42b380d29b4175fd4835db`; the PR head is 10 commits ahead and the base is 20 commits ahead. GitHub reports `diverged` and `mergeable=false`.

The 20 base-only commits were enumerated and grouped into physical FM-1 layout/control geometry, home-screen audio/WAV controls, WAV replacement cleanup, combined Alpha + FM-1 preview workflow, and handover/evidence documentation. The full commit list, file matrix, overlap analysis and proposed port scope are in [PR39_ANCESTRY_CONFLICT_REVIEW_2027-01-02.md](PR39_ANCESTRY_CONFLICT_REVIEW_2027-01-02.md).

Changed-file intersection is exactly three paths: `web/app.js`, `web/styles.css`, and `tests/s760_fm1_surface.test.mjs`. Highest risk is `web/app.js`: the base branch adds physical key geometry, quick audio/WAV controls, picker reset and `engine.stopAll()` before WAV replacement; PR #39 adds AudioContext resume validation and richer voice/error diagnostics but has an older layout/app baseline and does not retain the base-side stop-before-replace call. CSS and surface tests also overlap; taking PR #39 files wholesale would regress the 700×418 chassis/layout and associated tests to the older 880×420 surface. Base-only combined Pages workflow must be preserved but not deployed.

Three paths are confirmed as overlapping; actual textual conflict status is **NOT-OBSERVED** because no merge-tree simulation was run. No merge/rebase/port branch was performed. Proposed separate branch `integration/s760-audio-diagnostics-port-2027-01-02`, based on the revalidated current physical-function-key branch, is recorded as a proposal only and awaits Control Room review.

No product code, deployment configuration, firmware or physical device state was changed in this follow-up. Physical iPhone/Android/S-760/FM-1 acceptance remains NOT-RUN; audible output remains NOT-OBSERVED.


### PR #39 base metadata discrepancy (2027-01-02)

Final recheck found a metadata mismatch: PR metadata reports base SHA `d3823461b0e969333b42b380d29b4175fd4835db`, which is also the merge base; direct compare against the named base branch `work/s760-physical-function-keys-2026-12-31` resolves its current ref tip to `1c65918671482b414d524675045caf0b0c22e5ff` (20 commits ahead). This is **NOT-RESOLVED**. The ancestry inventory is based on the named ref comparison, but do not create the proposed port branch or PR until the live PR base object and current base ref are authoritatively reconciled. See the detailed [PR #39 ancestry review](PR39_ANCESTRY_CONFLICT_REVIEW_2027-01-02.md).

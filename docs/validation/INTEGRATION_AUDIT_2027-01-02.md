# S-760 repository-wide integration and release audit — 2027-01-02

**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Audit branch:** `audit/s760-repository-audit-2027-01-02`  
**Main head audited:** `b9905b7b4d9b1c4053ab4ab28bf157ac9a82ac15`  
**Audit date:** 2027-01-02  
**Scope:** repository structure, current main, web runtime/test surfaces, CI workflow coverage, current open PR topology, latest relevant GitHub Actions results, Pages deployment behavior, and documented acceptance boundaries.

## Executive result

The repository has substantial validated work, but it is **not in a fully integrated or release-accepted state**.

- Latest full host validation on PR #41 head `562dc5c113e6d88a5242a555f395a8988b8eef6a`: run #189, success. Four jobs passed: 45 Python tests, 38 WebPlayer tests, 20 S-7 SysEx Python tests, strict C99 PCM/key-state/app-key tests, sample-packer/benchmark checks, and ASan/UBSan.
- Full host validation on PR #45 head `75f9fd35805415f4ef1a6f6966a4efc40d5f5a48`: run #183, success. Four jobs passed.
- Current main head `b9905b7b4d9b1c4053ab4ab28bf157ac9a82ac15`: the Actions run associated with this exact head is deployment run #17, not the full host-validation workflow. Do not describe PR-branch green tests as proof that the current main tree has passed the same complete suite.
- PR #41, #43, #44, #45, #38 and #39 are open and unmerged. The newer decoder, import UX, physical surface and iOS diagnostic changes are therefore not all part of main.
- The latest PR #39 head `87fa82abfe05096e9eedb7a64ee4654c365d172a` has a failing CI run #341. The failure is a stale UI palette assertion: `tests/s760_fm1_surface.test.mjs:121` still expects `--case:#292c30`, while the authorized preview tint changed the CSS palette. This is a test expectation mismatch, not evidence that the audio runtime itself failed. The other 35 WebPlayer tests in that job passed; the run stopped before later jobs.
- Two independent Pages workflows deploy to the same GitHub Pages environment with different concurrency groups and different site contents. A later deployment replaces the complete Pages artifact from the earlier deployment. The Jan 2 main deployment #17 assembles Alpha at root and the physical FM-1 preview at `/preview/`; it does not include the iOS diagnostic preview at `/ios-audio-test/`. Consequently, the earlier iOS preview path is not guaranteed to remain present after run #17 and should be treated as potentially overwritten until restored and checked.

## 1. Repository and architecture

The repository root contains the expected project areas: `.github/workflows`, `docs`, `firmware`, `manifests`, `tests`, `tools`, and `web`. README defines this as the Roland S-760 / S-7xx sampler project and correctly excludes the unrelated Moog55 and FM Tune workstreams.

The declared product architecture is broader than a WAV audition player: Volume → Performance → Patch → Partial → Sample, with sample mixing, TVF/TVA/LFO, key zones, multitimbral MIDI, controller response, output/EQ, storage and operating modes. The implementation and acceptance evidence must continue to distinguish this target from the current browser prototype.

The current browser runtime is explicitly incomplete. The documented/current acceptance boundary remains: first non-empty Partial SMT slot playback only; full four-slot mixing, stereo pairing, complete velocity/fade semantics, original loop/release behavior and TVF/TVA/LFO/modulation fidelity are not yet established. Metadata decoding must not be presented as DSP implementation.

## 2. CI and test evidence

### Confirmed green runs

| Area | Exact head / run | Result |
|---|---|---|
| PR #41 CD-ROM bank import / full host validation | `562dc5c113e6d88a5242a555f395a8988b8eef6a`, run #189 (`53230298481`) | 4/4 jobs successful |
| PR #41 Python | run #189 | 45 tests passed |
| PR #41 WebPlayer | run #189 | 38 passed, 0 failed |
| PR #41 S-7 SysEx | run #189 | 20 tests passed; C binaries passed |
| PR #45 Partial decoder | `75f9fd35805415f4ef1a6f6966a4efc40d5f5a48`, run #183 (`53229822957`) | 4/4 jobs successful |
| PR #38 standalone WAV priority fix | `4d56a050d4b7222d3695f8b4298dd9cfb58cd7d9`, run #338 (`53007472258`) | successful |
| Main Pages deployment | `b9905b7b4d9b1c4053ab4ab28bf157ac9a82ac15`, run #17 (`53194157021`) | deployment successful |

### Failing run requiring correction

PR #39 latest diagnostic head `87fa82abfe05096e9eedb7a64ee4654c365d172a` → run #341 (`53035128228`) failed in the WebPlayer surface suite. Exact failure:

- Test: `palette stays Roland charcoal, not the FM Tune accent palette`.
- Location: `tests/s760_fm1_surface.test.mjs:121`.
- Stale assertion: `--case:#292c30`.
- Current preview CSS intentionally uses the subtle burgundy-graphite chassis palette (`--case:#302b31`, with related highlights/shadows changed consistently).
- Required remediation: update the assertion to the approved current palette, retain the no-green/no-FM-Tune-accent checks, then rerun the complete workflow on the new PR #39 head. Do not mark PR #39 green based on earlier run #340; run #341 is the latest run for the tinted head.

## 3. Pages deployment collision

Current main contains two manual/deployment workflows:

1. `.github/workflows/deploy-s760-alpha.yml`
   - Triggers on main and the physical-function-keys branch, and manually.
   - Builds Alpha at site root and FM-1 preview at `/preview/`.
   - Latest main run #17 completed successfully.

2. `.github/workflows/deploy-s760-ios-preview.yml`
   - Manual dispatch only.
   - Builds Alpha at site root and iOS diagnostic preview at `/ios-audio-test/`.

Both upload a complete Pages artifact and deploy to the same `github-pages` environment. Their concurrency group names differ (`s760-alpha-pages` versus `s760-pages-preview`), so they do not mutually serialize. Whichever deployment runs last replaces the Pages site with its own complete artifact. The latest main deployment does not stage `ios-audio-test/`; therefore it can remove the path created by the earlier isolated iOS-preview workflow.

**Required remediation:** consolidate Pages publication into one workflow, one concurrency group and one artifact assembly containing Alpha root plus every supported preview path; or make each workflow explicitly assemble the full site. Then deploy once and verify all URLs. Do not infer that a previous preview path remains online after a different full-site deployment.

## 4. Branch / PR integration state

Relevant open draft PRs observed:

- #38 — standalone WAV audition priority fix.
- #39 — iOS Web Audio diagnostics (latest head CI failing as described above).
- #41 — CD-ROM WAV bank import and playback-source isolation.
- #43 — Partial SMT semantics documentation.
- #44 — literal FM-1 physical surface layout.
- #45 — raw Partial SMT component/global/TVF/TVA/LFO metadata decoder.

These are open, draft and unmerged in the observed repository state. Their changes must not be treated as present in main unless an explicit merge or cherry-pick is verified. The repository also contains numerous older draft PRs; they should be classified as active, superseded or obsolete in a separate PR hygiene pass rather than silently assumed to be current roadmap work.

PR #41 and #45 provide strong host validation but do not prove iPhone audio output or physical FM-1 hardware behavior. PR #45's decoder is metadata-only; it does not implement the decoded controls in the browser DSP.

## 5. Source-data and fidelity boundaries

The recorded exact CDROM2 source identity is SHA-256:
`1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`.

The documented extraction audit reports 562 numbered mono PCM16_LE WAV files, 562/562 valid FAT chains, no shared clusters and no payload hash mismatches. The generated WAV archive remains a local artifact; it is not committed as PCM content. The WAV sample rate of 44.1 kHz is an explicit assumption because the relevant source parameter record does not encode a rate. Keep this caveat visible.

Partial SMT findings include 22 same-stem L/R pairs and five non-adjacent component-pair placements. These must remain lossless in the metadata graph; do not normalize or infer stereo routing from those observations alone. The raw parameter decoder in PR #45 remains a metadata representation pending byte-level/hardware semantic confirmation.

## 6. Main documentation consistency

The main README is materially behind the current repository state. It says the initial disk and L-Series extraction have been inspected and that the reference architecture is in a development branch, while the repository now contains the CD-ROM graph, PCM engine, WebPlayer tests, multiple firmware and portability audits, extractor work and later PRs. This is not a code defect, but it is a navigation and status defect: new contributors can be directed toward an obsolete project baseline.

Update README's Current status section only after the owner-approved integration plan is clear. It should distinguish:
- code currently in main;
- code only on open PR branches;
- host-validated behavior;
- source-image/local-only validation;
- physical iPhone/FM-1 acceptance still outstanding.

## 7. Prioritized actions

### P0 — release integrity
1. Resolve the Pages workflow collision and publish one complete combined artifact.
2. Verify root Alpha, `/preview/` and `/ios-audio-test/` from the actual deployed site after publication.
3. Fix the stale PR #39 palette assertion and rerun full CI on its new head.

### P1 — integration correctness
4. Establish an explicit merge order for PR #38/#39/#41/#43/#44/#45 and compare their bases/heads before integration. Do not merge automatically.
5. Run the full host validation on the resulting integration candidate and on main after any owner-approved merge.
6. Reconcile test/evidence counts and exact tested SHAs in one current evidence index.

### P2 — acceptance / fidelity
7. Perform manual iPhone Safari acceptance with a real extracted CD-ROM WAV bank and known Patch; capture the on-screen source/voice/context diagnostics and audible result.
8. Test actual FM-1 physical keys, encoders, USB/BLE routing and event ownership; source-level UI tests do not establish physical input.
9. Keep full Partial SMT/stereo/loop/TVF/TVA/LFO DSP work explicitly open until validated against authoritative documentation and/or hardware evidence.
10. Refresh README status and classify older draft PRs as active, superseded or obsolete.

## 8. Audit limitations and change control

This audit used GitHub repository contents, PR metadata/diffs and Actions job results. It did not execute a fresh local checkout/build in this environment, did not run tests on physical iPhone/FM-1 hardware, and did not re-extract the proprietary ISO. CI results are reported only for their exact tested commits.

This audit commit changes documentation only. It does not merge or close PRs, change firmware, flash hardware, modify licenses, publish a deployment, or redistribute PCM assets.

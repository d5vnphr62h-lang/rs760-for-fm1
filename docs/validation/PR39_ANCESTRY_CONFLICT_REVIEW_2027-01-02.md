# PR #39 ancestry and integration-surface review

**Workstream:** `CR-RS760`  
**Control Room decision:** `CR-DEC-RS760-001`, 2027-01-02  
**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Review type:** bounded, read-only ancestry and changed-file review. No merge, rebase, branch rewrite or product-code edit.

## 1. Exact branch identity

| Ref | Branch / PR | Full SHA |
|---|---|---|
| PR #39 head | `diagnostic/s760-ios-audio-runtime-2026-12-31` | `b5991957bc73814cfcbcf82574b83212db7d0c63` |
| PR #39 base | `work/s760-physical-function-keys-2026-12-31` | `1c65918671482b414d524675045caf0b0c22e5ff` |
| Merge base | common ancestor | `d3823461b0e969333b42b380d29b4175fd4835db` |

GitHub compare result:
- PR #39 head: **10 commits ahead**, 0 behind the merge base.
- PR base: **20 commits ahead**, 0 behind the merge base.
- Head vs base: **diverged**, 10 ahead / 20 behind.
- GitHub PR metadata: `mergeable=false`.

This review does not manufacture a merge result. No merge-tree or conflict-resolution simulation was run. “Overlapping file” below means both sides changed the same path; exact textual conflict status is **NOT-OBSERVED** until a non-mutating merge simulation is performed.

## 2. The 20 base-only commits

The following 20 commits are reachable from the PR base but not from PR #39. Listed newest first, as returned by the branch commit history after the merge base.

| # | Commit | Subject | Functional/documentary area |
|---:|---|---|---|
| 1 | `1c65918671482b414d524675045caf0b0c22e5ff` | docs: link WebPlayer CD-ROM and firmware handover | Documentation |
| 2 | `21dd9886f93937e20cef95693cde256123660cee` | docs: record CD-ROM PCM bank and firmware handover | Documentation |
| 3 | `eec206facfa785e96a04f4828ea776ba1f90df2a` | Reset prior audition source when a new WAV import begins | WAV source lifecycle; calls `engine.stopAll()`, then clears audition state |
| 4 | `c3782b7572e1caa4a4656ad9530a534bbb44f075` | Document iPhone audio fix and hardware-proportioned FM-1 layout | Documentation |
| 5 | `28c96a464fb4469725380f125a3f8e38d10934da` | Square the FM-1 display bezel and refine compact button labels | Physical FM-1 layout |
| 6 | `3b95ef40471fc0e0c9263dd0b750d21b0a311479` | Align knob labels and positions with FM-1 front panel | Physical control layout |
| 7 | `3d2508da82923ce6646ba0ffb9bd0dc492100675` | Add regression tests for iPhone WAV audition and FM-1 physical layout | Regression tests |
| 8 | `f40233255c08a30623bfb6929dfb6c4a717c4913` | Update FM-1 surface tests for physical panel proportions and control grid | Surface/layout test contract |
| 9 | `51b5cb1ef0227316415e72b785652cd130627293` | Match stage scaling to FM-1 hardware aspect ratio | Stage geometry |
| 10 | `fa0c6132acd1c17f048787a879dc39e60a568019` | Reshape webplayer to FM-1 hardware proportions and two-row keybed | Chassis/layout geometry |
| 11 | `46f29687cf22ca3f73daaa675920396cbcf64764` | Render FM-1 27-key bed as two rows of silicone pads | 16 white + 11 black key placement |
| 12 | `981d9746348d960034ecbf348ec02d7fbc794d22` | Reposition FM-1 controls to match physical panel layout | Knob/control positions |
| 13 | `f5c2f587cf141dccfd0d8439bd500d908add9b98` | Use default-branch workflow for FM-1 preview deployment | Preview workflow selection |
| 14 | `6e707102d17c609e5c8f0f1d304faa7166a57f7c` | Fix single-WAV audition priority and expose voice diagnostics | Playback source priority and visible voice-start diagnostics |
| 15 | `c14509fe2600bad2c74f7bfc6e3761e1b40a3e23` | Style visible FM-1 home-screen audio and WAV controls | Home-screen audio/WAV controls |
| 16 | `5d764bc6683103a0f8761c3fd12b6eeb37eb623d` | Add direct iPhone audio unlock and visible WAV loading actions | Audio unlock and file-picker lifecycle |
| 17 | `32d7f04f8b1b427ab6f2cea8b82b8487961fbd0a` | Expose audio and WAV controls on FM-1 home screen | Home-screen markup |
| 18 | `f5d9bbbd3409464f0d316a375534745f49c4db7c` | Deploy FM-1 preview alongside existing Alpha | Combined Pages workflow; preserve Alpha and publish preview under `/preview` when explicitly deployed |
| 19 | `6fd721a3f98ec4688459cf8b791aebeebd07e169` | docs: record exact physical function-key CI evidence | Documentation/evidence |
| 20 | `ca89a8a622a5ac5c87be3950cd9b8b8cee575e03` | docs: fix physical function-key note formatting and evidence boundary | Documentation/evidence |

### Grouped impact

- **FM-1 physical layout and surface:** commits #5–#12. They change the chassis from 880×420 to 700×418, stage scaling, knob positions, function-button grid, and the 27-key two-row silicone-pad layout. The corresponding tests encode those geometry and control-placement expectations.
- **Home-screen audio/WAV workflow:** commits #14–#17. They add visible audio unlock and WAV load controls, direct picker activation with input reset, and explicit standalone WAV precedence/voice diagnostics.
- **WAV replacement safety:** commit #3 stops existing voices before clearing/replacing the previous standalone audition source.
- **Deployment workflow:** commit #18 combines the existing Alpha site and the FM-1 preview in a single Pages artifact, retaining Alpha at root and putting the FM-1 preview under `/preview`. This is workflow source only; no deployment is authorized or claimed.
- **Handover/evidence documentation:** commits #1, #2, #4, #19 and #20.

## 3. Changed-file surface

### Base-only side (20 commits from merge base to PR base)

Nine paths changed:
1. `.github/workflows/deploy-s760-alpha.yml`
2. `README.md`
3. `docs/fm1-physical-function-key-mapping-2026-12-31.md`
4. `docs/handovers/webplayer-cdrom-audio-firmware-handover-2027-01-01.md`
5. `tests/s760_fm1_surface.test.mjs`
6. `web/app.js`
7. `web/index.html`
8. `web/s760-stage-fit.js`
9. `web/styles.css`

### PR #39 side (10 commits from merge base to PR head)

Six paths changed:
1. `.github/workflows/s760-web-host-tests.yml`
2. `tests/s760_fm1_surface.test.mjs`
3. `tests/s760_web_audio_engine.test.mjs`
4. `web/app.js`
5. `web/s760-web-engine.js`
6. `web/styles.css`

### Three overlapping paths

| Path | Base-side change | PR #39 change | Integration concern |
|---|---|---|---|
| `web/app.js` | Adds FM-1 two-row key positioning; home quick actions and handlers; file-picker reset; WAV source priority/voice diagnostics; importantly, stops all voices before replacing the current WAV source. | Adds richer audio-context/voice-start diagnostics and error reporting. Its older version has different key geometry and its import reset does not include the base-side `engine.stopAll()`. | Highest-risk overlap. Port the diagnostic behaviour into the base-side app, not the entire PR #39 file. Preserve base-side control wiring, picker behaviour, physical key layout and stop-before-replace lifecycle. |
| `web/styles.css` | Reworks panel geometry, keybed, knob/function layout and spacing for 700×418 FM-1 hardware proportions. | Changes only chassis colour tokens and background tint to burgundy graphite. | Preserve base-side dimensions and placement; apply only the three intended colour tokens/background tint from PR #39. Do not replace base CSS with the older 880×420 stylesheet. |
| `tests/s760_fm1_surface.test.mjs` | Changes geometry/control-grid expectations to the physical 700×418 layout, 6×2 function grid, two-row keys and home audio controls. | Changes the palette assertion from old charcoal to burgundy graphite. | Preserve the complete base-side geometry/control tests and update only the palette assertion. The PR #39 version of this test file is based on the older 880×420 surface and must not overwrite the base-side test suite. |

### Non-overlapping PR #39 paths

- `web/s760-web-engine.js`: adds a post-resume check and throws if AudioContext remains non-running.
- `tests/s760_web_audio_engine.test.mjs`: adds a regression test for resume refusal and a standalone-WAV-priority assertion.
- `.github/workflows/s760-web-host-tests.yml`: adds PR #39/standalone WAV branches to its push filter. Keep this workflow change, but inspect the final filters when preparing a port.

### Base-only paths to preserve

- `web/index.html`: includes the home-screen quick audio and WAV controls and the 700×418 physical FM-1 layout/controls.
- `web/s760-stage-fit.js`: uses 700×418 panel dimensions.
- `.github/workflows/deploy-s760-alpha.yml`: combined Alpha + FM-1 preview workflow. Preserve source configuration; do not trigger deployment.
- README, physical key mapping and CD-ROM/audio/firmware handover docs: preserve the updated project guidance and provenance.

## 4. Behavioural preservation checklist for any future port

1. Preserve the 700×418 FM-1 chassis, stage-fit math, physical knob positions, six-by-two function grid, and separate 16-white/11-black silicone-pad key rows.
2. Preserve all six S-760 pages and the home-screen audio unlock/WAV load controls.
3. Preserve direct audio unlock, picker input reset (same-file reselection), and the explicit single-WAV-over-object-graph playback priority.
4. Preserve `engine.stopAll()` before replacing/clearing the prior audition source; do not lose the base-side voice cleanup.
5. Preserve CD-ROM graph sample-bank mapping and lazy decode behaviour; standalone audition must not be mistaken for full-bank mapping.
6. Port PR #39's AudioContext resume-state validation and visible diagnostic/error reporting without replacing the base-side app handlers.
7. Preserve the base-side surface regression tests and merge in the intended burgundy-graphite palette assertions plus the AudioContext refusal regression.
8. Preserve the combined Alpha + FM-1 preview workflow configuration without running deployment.
9. Keep exact-host CI distinct from physical iPhone Safari/Android Chrome and S-760/FM-1 hardware acceptance.

## 5. Conflict and risk disposition

- **Confirmed:** three paths are modified on both sides: `web/app.js`, `web/styles.css`, `tests/s760_fm1_surface.test.mjs`.
- **Not established:** whether Git would report textual merge conflicts on each path. No merge-tree simulation was run; do not label the three paths as confirmed textual conflicts.
- **Behavioural conflict risk:** `web/app.js` has materially different keyboard geometry and import-replacement lifecycle in the two branches. A naive file-level choice can regress the base branch's physical FM-1 layout, quick controls or voice cleanup.
- **Test-contract risk:** taking the PR #39 surface test wholesale would revert the 700×418 layout contract to 880×420 and drop base-side quick-control assertions.
- **CSS risk:** taking PR #39 CSS wholesale would revert the hardware-proportioned 700×418 layout.
- **Deployment risk:** the base-only combined Pages workflow is deployment-capable. This review did not execute it and does not authorize deployment.
- **No product/hardware evidence:** PR #39 exact-head host CI PASS is not physical audible-output proof. iPhone Safari, Android Chrome and hardware playback remain NOT-RUN / NOT-OBSERVED.

## 6. Proposed separate integration/port branch

**Proposed branch name:** `integration/s760-audio-diagnostics-port-2027-01-02`  
**Proposed branch point:** current PR #39 base `work/s760-physical-function-keys-2026-12-31` at `1c65918671482b414d524675045caf0b0c22e5ff` (or its revalidated current HEAD if it advances before work begins).

**Proposed port scope (not yet implemented):**
- Port the `ensureAudio()` post-resume running-state guard from PR #39.
- Port the improved visible voice-start/audio-error diagnostics into the base-side `web/app.js`, retaining the base-side import cleanup and all current controls/layout.
- Port the standalone-WAV-priority and AudioContext-resume-refusal tests while preserving the base-side physical-surface tests.
- Port the burgundy-graphite palette values/background only.
- Preserve the base-side deployment workflow unchanged and do not run it.
- Re-run the complete host/WebPlayer suite on the new exact branch HEAD. Review the final diff and ancestry before creating or updating any PR.

**Status:** proposal only; no branch created and no port changes made pending Control Room review/authorization of the proposed integration scope.

## 7. Validation and evidence boundaries

- PR #39 exact-head host workflow [#53239272248](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239272248): **PASS** on `b5991957bc73814cfcbcf82574b83212db7d0c63`. Host-only validation.
- PR #26 exact-head browser/host workflow [#53239262284](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53239262284): **PASS** on `7c5d982348da03b6d2861fd12a4253e9904db154`. Separate PR; not evidence for PR #39 integration.
- Merge simulation: **NOT-RUN**.
- Physical iPhone Safari / Android Chrome: **NOT-RUN**.
- Physical S-760/FM-1 playback/MIDI: **NOT-RUN**.
- Audible physical iOS output: **NOT-OBSERVED**.
- Complete 562-WAV physical-bank playback: **NOT-RUN**.

## 8. Decision and next step

Under `CR-DEC-RS760-001`, PR #39 remains Draft/open and **BLOCKED for integration**. The bounded review identifies the 20 base-only commits and the three overlapping paths, plus the key behaviour to preserve. The next step is Control Room review of the proposed branch/scope above. Do not merge or rebase PR #39. No branch was created, no product code changed, no deployment or flash occurred, and no physical hardware test was run.


## 9. PR metadata/base-ref discrepancy requiring verification

A final metadata recheck returned:
- `get_pr_info(PR #39)`: base branch `work/s760-physical-function-keys-2026-12-31`, reported `base_sha=d3823461b0e969333b42b380d29b4175fd4835db` (the merge-base SHA).
- Direct branch comparison of `d3823461...` against the named base ref returns the current base branch tip `1c65918671482b414d524675045caf0b0c22e5ff`, 20 commits ahead.

These two metadata views do not agree on the base SHA. The ancestry inventory is grounded in the direct compare of the named branch refs and the commit-history endpoint, but the PR metadata discrepancy is **NOT-RESOLVED**. Before creating the proposed port branch or any PR, revalidate the actual base ref and the PR's live base object through an authoritative pull-request API response. Do not silently substitute the merge base for the current base tip or assume the discrepancy is harmless.


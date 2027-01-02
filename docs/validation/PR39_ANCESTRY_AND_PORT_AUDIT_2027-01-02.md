# PR #39 ancestry and bounded integration-surface audit

**Date:** 2027-01-02  
**Workstream:** `CR-RS760`  
**Control Room decision:** `CR-DEC-RS760-001`, issue #245 comment 8301767793; detailed disposition on PR #39 comment 8301763829.  
**Audit branch:** `audit/s760-pr39-ancestry-disposition-2027-01-02`  
**Audit branch base/current integrated candidate:** `work/s760-physical-function-keys-2026-12-31` at `1c65918671482b414d524675045caf0b0c22e5ff`  
**PR under review:** #39, `diagnostic/s760-ios-audio-runtime-2026-12-31` at `b5991957bc73814cfcbcf82574b83212db7d0c63`  
**PR metadata base:** `work/s760-physical-function-keys-2026-12-31` at `d3823461b0e969333b42b380d29b4175fd4835db`  
**Merge base:** `d3823461b0e969333b42b380d29b4175fd4835db`  
**Status:** bounded file/ancestry surface identified; individual base-only commit enumeration and an actual three-way conflict simulation remain NOT-OBSERVED. No rebase, merge or port performed.

## 1. Control Room disposition

The current instruction is:
- PR #39 host CI is PASS on exact head `b5991957bc73814cfcbcf82574b83212db7d0c63` (run #53239272248).
- Integration is BLOCKED by divergent ancestry.
- Do not merge or rebase PR #39.
- First inspect the base-only changes, overlap and behaviour to preserve; then propose a separate integration/port branch for review.
- Keep PR #39 OPEN / DRAFT.
- Physical iPhone/Android and FM-1 acceptance remain NOT-RUN.

## 2. Verified ancestry

GitHub compare against the **current base branch tip** reports:
- Current base `work/s760-physical-function-keys-2026-12-31`: `1c65918671482b414d524675045caf0b0c22e5ff`.
- PR #39 head: `b5991957bc73814cfcbcf82574b83212db7d0c63`.
- Merge base: `d3823461b0e969333b42b380d29b4175fd4835db`.
- PR side: **10 commits ahead** of merge base.
- Current base side: **20 commits ahead** of merge base.
- Comparison status: **diverged**; PR metadata `mergeable=false`.

Important distinction: comparing PR #39 with its recorded, older PR base SHA `d3823461...` alone reports 10 ahead / 0 behind. The Control Room's 10-ahead / 20-behind finding is correct against the **moved current base branch tip** `1c659186...`. This explains the apparent discrepancy; it is not a contradictory CI result.

The compare API supplied the 20-commit count and aggregate changed-file surface but did not expose the 20 individual commit objects/parent chain. Therefore:
- Count: 20 base-only commits — verified.
- Individual 20 SHA/message enumeration: **NOT-OBSERVED** with the available compare response.
- Do not invent a commit list or claim every individual commit has been reviewed.

## 3. Changed-file surface from merge base

### Current base branch only (20 commits; 9 paths)

| Path | Change summary from compare |
|---|---:|
| `.github/workflows/deploy-s760-alpha.yml` | +26 / -6 |
| `README.md` | +5 / -0 |
| `docs/fm1-physical-function-key-mapping-2026-12-31.md` | +22 / -10 |
| `docs/handovers/webplayer-cdrom-audio-firmware-handover-2027-01-01.md` | +117 / -0 |
| `tests/s760_fm1_surface.test.mjs` | +26 / -11 |
| `web/app.js` | +59 / -10 |
| `web/index.html` | +14 / -10 |
| `web/s760-stage-fit.js` | +3 / -3 |
| `web/styles.css` | +43 / -23 |

### PR #39 only (10 commits; 6 paths)

| Path | Change summary from compare |
|---|---:|
| `.github/workflows/s760-web-host-tests.yml` | +2 / -0 |
| `tests/s760_fm1_surface.test.mjs` | +4 / -2 |
| `tests/s760_web_audio_engine.test.mjs` | +23 / -0 |
| `web/app.js` | +29 / -4 |
| `web/s760-web-engine.js` | +3 / -0 |
| `web/styles.css` | +2 / -2 |

### Overlapping paths — 3

1. `web/app.js`
2. `web/styles.css`
3. `tests/s760_fm1_surface.test.mjs`

These are the confirmed overlap/conflict-surface files. GitHub reports `mergeable=false`; however, a file overlap is not itself proof of a textual conflict. A true three-way merge/conflict simulation was **NOT-RUN**.

## 4. Behaviour on the current base that a port must preserve

The base branch has substantive work not present in the PR #39 branch snapshot. The current base file contents and supporting documentation were inspected.

- **Physical FM-1 surface:** current 700×418 layout, six-by-two function-button arrangement, physical function-row handlers, status line and accessibility state. Do not regress to PR #39's older 880×420 layout or older button geometry.
- **Stage fit:** retain current `PANEL_W=700`, `PANEL_H=418`, CSS centring, portrait rotation and safe-area fit behaviour.
- **HOME quick actions:** retain the current HOME-screen quick Audio and WAV controls and their event wiring.
- **Function semantics:** retain HOME, SEL, EDIT, GLO, ENV, LFO, FX, SAVE, ARP, SEQ, PLAY/STOP and REC behaviour as documented in `docs/fm1-physical-function-key-mapping-2026-12-31.md`. These are WebPlayer-local actions; unavailable S-760 functions must remain clearly labelled unavailable.
- **Deployment composition:** preserve the current Alpha-at-root plus FM-1-preview-at-`/preview/` Pages assembly in `.github/workflows/deploy-s760-alpha.yml`. Do not replace it with PR #39's host-test workflow changes or alter deployment behaviour as a side effect of the diagnostic port.
- **Project and firmware boundary:** preserve the README and Jan 1 handover statement that the WebPlayer is the companion library manager/acceptance harness, not a standalone WAV-player product; metadata graph and PCM bank remain distinct; no silent stale-WAV fallback.
- **Visual palette:** preserve the current base palette and the explicit burgundy-graphite chassis tint `--case:#302b31`, `--case-hi:#39333a`, `--case-low:#1b181d`, plus white/black key tokens and no FM Tune accent colours.

## 5. PR #39 behaviour worth porting selectively

The PR #39 diff contains these distinct changes:
- `BrowserSampleEngine.ensureAudio()` verifies that the AudioContext actually reaches `running` after resume and throws otherwise.
- Keyboard audition gives an explicitly imported standalone WAV precedence over a loaded metadata graph when that single-WAV audition source is active.
- Starting a new import clears the previous standalone audition selection/buffer to prevent stale-source playback.
- Runtime status surfaces report that a BufferSource start was called, buffer duration/sample rate and active voice count; errors are surfaced in the main/system messages.
- A focused engine test simulates a browser that refuses to resume AudioContext.
- Palette regression assertion updated to the current burgundy-graphite tokens.
- Host workflow push filters include the diagnostic branch and standalone-WAV fix branch.

Porting must be selective and based on the **current base source**, not by transplanting the old `web/app.js` wholesale. In particular, re-check whether the standalone WAV precedence/clearing change remains correct with the current bank-import and HOME quick-action flow.

## 6. Integration risks and required review

- The main risk is `web/app.js`: old PR logic must be adapted without losing current HOME quick actions, physical function buttons, object-graph import flow, stage fit or pointer/voice ownership changes.
- `web/styles.css`: retain current 700×418 geometry, button positions, safe-area layout and burgundy-graphite tokens; apply only necessary diagnostic UI changes.
- `tests/s760_fm1_surface.test.mjs`: merge assertions, do not choose one side wholesale. Keep current physical surface geometry and palette checks plus any valid diagnostics contract.
- `web/s760-web-engine.js`: the AudioContext running-state guard is a small, isolated candidate change; inspect against current engine lifecycle and ensure no existing user-gesture behaviour is broken.
- `tests/s760_web_audio_engine.test.mjs`: retain the resume-refusal regression and ensure test fixtures still match the current engine.
- Workflow: keep test workflow changes separate from Pages deployment workflow; do not dispatch or deploy Pages as part of this port.
- Cache/voice ownership: coordinate with the existing isolated InterSpecs-inspired playback-ownership candidate; do not overwrite or duplicate its pointer guard without checking ancestry and actual runtime integration.

## 7. Recommended separate port proposal

**Proposed branch name:** `port/s760-ios-audio-diagnostics-onto-physical-surface-2027-01-02`

**Proposed base:** current `work/s760-physical-function-keys-2026-12-31` tip `1c65918671482b414d524675045caf0b0c22e5ff`.

**Proposed scope (not yet created):**
1. Port the AudioContext running-state guard and regression test.
2. Port the diagnostic status reporting with current UI node names and current HOME/keyboard event wiring.
3. Reconcile standalone audition precedence and import reset against current source-selection/bank semantics.
4. Merge surface assertions manually, retaining current physical geometry, quick actions and palette contract.
5. Keep workflow trigger adjustments limited to the relevant host test workflow; no Pages deployment.
6. Add real-app browser regression coverage for the diagnostic states and ensure existing B01–B17 and bank-import coverage remains intact.
7. Do not fold in the separate pointer/MIDI ownership work unless separately audited and approved.

**Acceptance gates for the port:**
- Diff is based on current base and contains only the reviewed diagnostic/standalone-audition scope.
- Current physical surface, HOME quick actions, stage-fit and deployment workflow remain unchanged except for explicitly reviewed tests/diagnostic hooks.
- Full host/WebPlayer/runtime graph/PCM/key-state/sample-packer workflow PASS on the exact new port HEAD.
- Browser real-app event scenarios PASS on the exact same HEAD.
- No physical acceptance claim; iPhone Safari/Android Chrome and FM-1 tests remain separate and may remain NOT-RUN.
- PR #39 remains Draft and unchanged; no rebase, merge or retarget.

**Control Room review required before implementation of this port:** approve the proposed branch/base/scope and confirm whether standalone WAV precedence/clear-on-import is still the desired current product behaviour. The audit branch itself is documentation-only.

## 8. Test and evidence record

- GitHub compare base `d3823461...` → PR head `b5991957...`: 10 commits ahead; 6 changed paths.
- GitHub compare merge base `d3823461...` → current base `1c659186...`: 20 commits ahead; 9 changed paths.
- GitHub compare current base `1c659186...` → PR head `b5991957...`: diverged, 10 ahead / 20 behind, merge base `d3823461...`.
- PR #39 exact-head host workflow run #53239272248 on `b5991957bc73814cfcbcf82574b83212db7d0c63`: PASS, host only.
- PR #39 current metadata: OPEN / DRAFT / unmerged; `mergeable=false`.
- Audit method: GitHub PR metadata, compare endpoints and source file reads at merge-base/current-base/PR-head refs.
- New tests executed by this audit: **NOT-RUN** (read-only ancestry and source review).
- Three-way conflict simulation: **NOT-RUN**.
- Individual 20 base-only commit SHA/message list: **NOT-OBSERVED** from the compare metadata exposed to this audit.
- iPhone Safari, Android Chrome, audible output, physical FM-1 and physical MIDI: **NOT-RUN / NOT-OBSERVED**.

## 9. Change-control boundary

No product source was changed. No rebase, merge, PR creation, deployment, firmware flash, physical storage write, sample asset change, license change or branch deletion was performed. PR #39 remains OPEN / DRAFT.

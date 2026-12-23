# Validation note - 2026-12-23

Scope: branch `work/s760-fm1-platform-p0-p1-patch` (head a75571b) of rs760-for-fm1, plus the claims in the "Meta-analyse M-VAVE FM-1 Projecten (V16 & Handleiding)" HTML checked against rs760-for-fm1, fm1une and moog55.
Status: read-only review plus host test runs. No hardware was used. No firmware was flashed.

## Verified on the patch branch
- Pitch: -60..+60 semitones accepted, +-61 rejected. All 24,321 combinations of -60..+60 semitones x -100..+100 cents were re-computed independently: none rejected in range, worst error 0.152 cent (matches the repo test).
- Voice ownership: channel-scoped Note Off (oldest unreleased match), generation-checked handles, channel All Notes Off exist. The legacy `s760_pcm_note_off(note)` still releases matching notes on all channels; do not use it in the multitimbral route.
- `tests/run_s760_pcm_tests.sh` passes (-std=c99 -Wall -Wextra -Werror -pedantic). PCM and app-key tests also pass under AddressSanitizer + UBSan with no reports.
- `tests/run_pcm_benchmark.sh` (host, 256 frames/block): 0/1/2/4 voices run; mean 1.2/3.1/5.1/9.0 ticks (1 tick = 1 us); 8 voices skipped because the configured maximum is 4. Host numbers only; no FM-1 target figure.

## Still open (per the repo's own audit)
Stereo SMT, multi-partial patch model, full MIDI->Part->Patch->Partial->Sample route, sample storage/cache layer, individual outputs, target build/linker map/callback timing. Not claimed as done.

## Claims in the HTML, checked
- Documented in repo (as references to M-VAVE V16 release notes, not read directly): FX CC 70-93, CC1/2/4, CC7 master, CC11, CC121; 8 parts, 20 voices total, 64-step patterns. The 20 voices are NOT available to our engines (Moog55 engine limit 8, S-760 PCM core 4).
- Not found in any repo (unconfirmed): V15 CC1 = filter type on FX channel; ratchets 1-4 and queued pattern switches; V16 overwriting factory presets / empty banks after rollback.
- Measured so far: BLE note on/off only. Encoder, button, MASTER and preset MIDI from stock V16 are NOT captured; raw MIDI capture is still needed.
- iOS: bidirectional notes work in the MIDI Connect app host once MIDI OUT is enabled. Plain Safari/Chrome Web MIDI on iOS untested. iPhone WebMIDI SysEx untested.
- SysEx design (chunks, sequence id, checksum) fits kit_backup.h / S7 tag, but live transfer is not implemented.
- A single shared parameter table for Moog55, S-760 and FM1UNE conflicts with the repos' rule to keep instrument mappings separate and profile-gated (STOCK MIDI default).

## Suggested HTML corrections
1. State that stock V16 encoder/button/preset MIDI is unmeasured.
2. Separate stock V16 capabilities from our own engine budgets (8 voices Moog55, 4 voices S-760).
3. Mark the V15/V16 preset-rollback and ratchet claims as unconfirmed.
4. Limit the "shared parameter map" to transport rules.

Governance: no merge to main, no flash, no licence change.

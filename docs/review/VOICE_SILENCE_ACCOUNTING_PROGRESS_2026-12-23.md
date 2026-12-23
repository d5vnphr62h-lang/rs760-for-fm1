# Voice-silence accounting progress — 2026-12-23

Action note for commit `b48e37e924793b85748175872db6e146788e4da7`.

## Change
- The FM-1 app now includes the portable PCM engine API and owns a static engine instance plus an explicit readiness flag.
- Playback-enabled builds remain fail-closed while the real renderer has not initialized/bound the engine.
- Once the renderer marks the engine ready, `s760_voices_silent()` consults `s760_pcm_active_voices()` instead of a playback macro constant.
- `s760_backup_stop()` now requests release of all local PCM voices when the engine is ready, in addition to releasing held MIDI keys.

## Evidence boundary
The app's `app_audio()` is still a silent stub and does not initialize, render, or mark the engine ready. Therefore the production path remains fail-closed; this commit does not claim that the actual FM-1 renderer is integrated.

The PCM engine's `active` flag remains set during release and is cleared by render only when the release reaches zero (or the sample naturally ends). Thus `s760_pcm_active_voices()` includes release tails when called on the live engine.

## Next
Add app-level tests proving: unready engine blocks save; ready/empty engine allows save; active voice blocks save; Note Off leaves the release tail counted; completed release allows save; backup stop initiates release. Run strict C99 and sanitizers on the exact new head. No merge, flash, deployment, or licence change.

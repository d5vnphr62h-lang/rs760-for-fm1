# Roland WebPlayer — WAV import succeeds but no audible playback

**Date:** 2026-12-31  
**Status:** USER-OBSERVED / SOURCE-TRIAGE OPEN  
**Authority:** This is a Roland project record. The Roland repository owns the WebPlayer, PCM/audio engine, tests and acceptance status. Interspecs supplies reusable evidence and real-time validation principles only.

## 1. User observation

During a user check of the Roland WebPlayer:

- A WAV file could be selected and loaded.
- The Audio control was visibly enabled/checked.
- No audible sound followed; the user reported that effectively nothing happened.

This is a user-observed failure report, not yet a reproducible browser trace. The browser, exact URL/build SHA, file properties, selected page, key interaction and console/audio diagnostics were not captured in the report. Do not infer a root cause or claim that playback was tested successfully.

## 2. Source observations in the inspected WebPlayer branch

Source inspected on `work/s760-physical-function-keys-2026-12-31`:

- `web/app.js`
- `web/s760-web-engine.js`
- `tests/s760_web_audio_engine.test.mjs`

The standalone single-WAV path in `importWavFiles()`:
1. reads the selected file with `file.arrayBuffer()`;
2. calls `engine.decodeSample()`;
3. assigns the decoded buffer to `engine.buffer`;
4. updates sample metadata/status text;
5. calls `setAudioState(true)` and changes to the Performance page.

The key path in `renderKeyboard()`:
1. starts on `pointerdown`, not on a separate Play command;
2. calls `engine.ensureAudio()`;
3. uses `engine.buffer` for standalone audition, or resolves a graph sample and decodes it on demand;
4. calls `engine.noteOn()` and updates the voice count;
5. calls `engine.noteOff()` on `pointerup`, `pointercancel` or lost pointer capture.

The Audio button independently calls `ensureAudio()`. `setAudioState(true)` reports that the AudioContext is ready/running; it does not prove that a voice was created, that a source reached the destination, or that audible samples reached the device output.

The engine's `noteOn()` creates a BufferSource and Gain node, connects them to `context.destination`, and starts the source. Its default `loopEnabled` is false and its default release is 90 ms. This is a one-shot sample voice, not a sustained loop by default.

**Important UI contract:** importing a standalone WAV does not automatically play it. The import path sets the message `SINGLE WAV READY · PRESS A MUSICAL KEY`; the user must then press one of the on-screen musical keys to trigger `noteOn()`. The Audio button only resumes the AudioContext. If the user did press a key and still heard nothing, that is a playback-path failure requiring the trace below. If no key was pressed, the current UI is behaving as coded but may be insufficiently explicit about the required audition action.

## 3. What current tests do and do not prove

The inspected `tests/s760_web_audio_engine.test.mjs` uses a fake AudioContext, fake BufferSource and fake Gain node. It tests decode metadata, voice start/stop calls, pitch transposition, loop state, gain and voice allocation.

Those tests do not establish:
- that a real iOS Safari or Android Chrome AudioContext resumes and remains running after the import/key interaction;
- that the actual user gesture reaches the keyboard's `pointerdown` handler;
- that the loaded sample buffer is the buffer passed to `noteOn()`;
- that the real browser source is connected and emits non-zero samples;
- that output is audible on the selected device route;
- that the app's status and voice counters reflect real browser output.

A green fake-engine unit test must not be described as browser-audio acceptance.

## 4. Failure localization — required telemetry

Add or capture a single-note diagnostic trace in this order, without logging sample contents:

1. **Import:** filename, MIME, byte length, decode success/failure, decoded duration, rate, channel count and frame count; confirm whether the user also pressed a musical key after import.
2. **Audio context:** browser/platform, context state before/after resume, sample rate, base/output latency when exposed, and resume rejection/error.
3. **Input:** pointer event type, key MIDI note, pointer capture/cancel/lost-capture sequence and whether the handler reaches the voice-start call.
4. **Sample selection:** standalone buffer vs graph sample, sample-bank lookup result, cache hit/miss and selected buffer dimensions.
5. **Voice:** noteOn result, voice ID/note, source start time, playback rate, gain, source loop flag, active voice count and stop/end reason.
6. **Output graph:** source→gain→destination connection state; destination channel count where exposed.
7. **Signal:** optional low-cost peak/RMS meter from a diagnostic tap, explicitly labelled as a measurement tap; distinguish decoded PCM non-silence from rendered output non-silence.
8. **Lifecycle:** noteOff timing, pointer cancellation, source onended and voice retirement.

The trace should use bounded counters/status fields and must not perform expensive work in the audio callback. Do not add a permanent analyser or high-frequency UI updates without measuring their overhead.

## 5. Hypotheses to test, not conclusions

| Candidate | Discriminating check |
|---|---|
| AudioContext is not actually running | Capture state after resume and immediately before source.start(); record rejected resume |
| The key event is not reaching noteOn | Log pointerdown/pointerup/cancel and a voice-start counter |
| The imported file is not the active buffer | Record standalone/graph path and buffer identity/dimensions at noteOn |
| The decoded WAV contains silence or near-silence | Measure decoded-buffer peak/RMS outside the render callback |
| A source starts but output is silent/disconnected | Capture source/gain connection and a diagnostic output peak |
| Very short pointer gesture or capture loss retires the voice | Record pointer lifecycle and source start/stop timestamps |
| Device output route/volume is muted or redirected | Compare browser diagnostic output with device route/volume; do not infer this from AudioContext state |
| A browser-specific Web Audio issue exists | Reproduce on current iOS Safari and Android Chrome using the same WAV and exact app commit |

Do not choose one hypothesis without the corresponding trace.

## 6. Minimal reproduction matrix

Run the same known non-silent mono PCM16 WAV and one stereo WAV, with exact file hashes recorded:

- A. Load WAV, then press and hold one on-screen key for at least one second.
- B. Load WAV, then tap one key briefly.
- C. Enable Audio first, then load WAV, then hold one key.
- D. Load WAV first, then enable Audio, then hold one key.
- E. Repeat on iOS Safari and Android Chrome.

For each run record exact app URL/commit, browser and OS version, WAV SHA-256/format/peak, AudioContext state, noteOn/voice counters, output peak and audible result. Keep graph-bank sample resolution as a separate test from standalone WAV audition.

## 7. Interspecs findings transferred as applicable

The Interspecs cross-project research is not a Roland implementation specification. The following validation methods are applicable and retained locally:

- Separate user-observed, source-observed, host-tested, target-build, target-measured and hardware-validated evidence.
- Measure worst-case block/callback timing and underruns separately from average CPU load. Do not infer real-time success from host throughput.
- Keep audio callback work bounded; keep file I/O, decoding, allocation and UI/transport work outside the callback.
- Account separately for persistent sample data, per-voice state, I/O buffers, DMA buffers, scratch and stack. Do not reuse memory across overlapping lifetimes.
- Keep Roland sample streaming, S7DR/S7PG semantics, voice/cache policy and sample conversion project-local.
- External sample-host research does not establish that USB Audio, BLE-MIDI, SysEx or Bluetooth audio can provide a usable Roland PCM source. Do not conflate this browser WAV audition failure with the separate physical FM-1 storage/transport question.

Relevant Interspecs references:
- `docs/roland-s760-authoritative-reconciliation-2026-12-31.md`
- `docs/roland-external-sample-host-transport-feasibility-2026-12-27.md`
- `docs/fm1-firmware-engineering-research-2026-12-27.md`
- `docs/fm1-firmware-acceptance-and-flash-gates.md`
- `docs/shared-dsp-workspace-memory-lifetime-2026-12-27.md`

## 8. Next action

First reproduce the standalone WAV path with one known non-silent file and add the bounded trace above to a dedicated test branch. Add a real-browser test that verifies the AudioContext state, pointer-triggered noteOn and a non-zero diagnostic output signal where the browser automation environment supports it. Keep the existing fake-engine tests, but label their scope accurately. Then test physical phone/browser output manually.

Do not change firmware, physical storage, S7 page layout, external-host transport or production audio architecture as a speculative fix for this browser symptom. No firmware flash, merge, deployment or physical storage write is authorized by this triage note.

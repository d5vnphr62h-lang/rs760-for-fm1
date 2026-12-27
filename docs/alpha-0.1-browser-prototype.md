# S-760 Virtual Instrument — Alpha 0.1 browser prototype

Status: initial standalone browser implementation; not yet released or hardware-validated.

## Product boundary

Alpha 0.1 is a browser-hosted virtual instrument and functional test harness with an FM-1-inspired visual control surface. A physical FM-1 is not required. USB MIDI, BLE MIDI, Web MIDI, firmware flashing, flash storage, and hardware deployment are explicitly out of scope.

The 27 virtual keys are all musical input (MIDI notes 60–86). They are not repurposed for navigation. The interface exposes Performance, Patch, Partial, Sample, Disk/Volume, and System pages. In this first slice, the Performance and Sample pages carry the working sample audition path; the other pages are honest scaffolding and identify their unimplemented functions.

## First working vertical slice

1. User selects a local WAV file.
2. The browser decodes it into a resident `AudioBuffer`; file bytes are not uploaded.
3. The user enables browser audio if required by autoplay policy.
4. A virtual key starts a sample voice at the selected root key and fine-tune setting.
5. Releasing the key applies a short amplitude release; All Notes Off retires all voices.
6. Optional whole-file looping and master gain are available.

The browser renderer uses Web Audio API and accepts decoded mono or stereo WAV buffers. It has a four-voice cap by default and release-first/oldest-first voice stealing. Playback-rate transposition is calculated from MIDI note and root key. The engine validates voice-count and release-time configuration, finite master gain, and decoded PCM dimensions before making the buffer resident.

## Important fidelity boundary

This browser proof is not yet a faithful S-760 reconstruction. It does not decode the Roland `waves760.sdk` disk image, reconstruct Volume → Performance → Patch → Partial → Sample objects, implement key/velocity zones, SMT mixing, TVF/TVA/LFO, Roland loop metadata, or parse S7PG. The current sample packer's S7PG page is explicitly a draft and has no corresponding firmware playback parser. No supplied audio sample has yet been independently extracted and auditioned; Alpha 0.1 therefore imports a user-selected WAV for the first audible test.

The browser AudioBuffer renderer is a test harness, not a port of `firmware/common/s760_pcm.c`. A later integration should compare browser output and the portable C engine using identical deterministic PCM fixtures before claiming parity.

## Local run

Serve the repository root with any static HTTP server and open `/web/`. ES modules and Web Audio should be tested over `http://localhost` or HTTPS, not `file://`. On iOS, use Safari and tap **Enable Audio** before auditioning if playback is blocked by autoplay policy.

No build step or external runtime dependency is required.

## Acceptance checks for this prototype

- The app loads without a JavaScript syntax/runtime error.
- It displays exactly 27 musical keys: 16 white and 11 black.
- A valid local WAV decodes and displays sample rate, frame count, duration and channel count.
- Root key produces playback-rate 1.0; octave-up/down produce 2.0/0.5.
- Note release fades the voice; All Notes Off retires active voices.
- The voice allocator never exceeds four active voices and steals a releasing voice first.
- No physical MIDI, USB, BLE, firmware, or flash behavior is required or simulated.

Host unit tests cover keyboard, pitch and voice-allocation helpers plus a mocked Web Audio context for WAV decode, playback-rate, loop, release, voice stealing, master gain and All Notes Off. These mocks do not render audible sound. Manual browser and device tests are still required for actual audio output, touch handling, import behavior and mobile browser compatibility. The explicit desktop Chrome / iOS Safari / Android Chrome test matrix is in [alpha-0.1-manual-browser-smoke-matrix.md](alpha-0.1-manual-browser-smoke-matrix.md); all physical-device rows remain Not run.

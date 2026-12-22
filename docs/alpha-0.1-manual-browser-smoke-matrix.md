# S-760 Alpha 0.1 — manual browser smoke-test matrix

Status: prepared; not executed on physical browsers or devices.  
Scope: the standalone virtual instrument at /web/. This is not a test of physical FM-1 MIDI, firmware, or flash storage.

## Before testing

1. Serve the repository root over localhost or HTTPS. Do not open the page as file://.
2. Use a short mono PCM WAV and a short stereo PCM WAV (16-bit PCM, 44.1 or 48 kHz) as fixtures.
3. Keep the browser console and system audio output visible.
4. Confirm the page title is “Roland S-760 — Virtual Instrument Alpha 0.1”.

## Test matrix

| ID | Browser/device | Action | Expected result | Result |
|---|---|---|---|---|
| B01 | Desktop Chrome | Open /web/ | No uncaught console errors; 27 keys visible | Not run |
| B02 | Desktop Chrome | Enable Audio | Audio state changes to AUDIO READY | Not run |
| B03 | Desktop Chrome | Load mono WAV | Sample rate, frame count, duration and 1 channel shown | Not run |
| B04 | Desktop Chrome | Load stereo WAV | Sample metadata shows 2 channels; no decode error | Not run |
| B05 | Desktop Chrome | Play C4, then C5 | C4 uses unity playback rate; C5 is one octave higher | Not run |
| B06 | Desktop Chrome | Hold 5 notes in quick succession | Active voice count never exceeds 4; release-first/oldest-first stealing occurs | Not run |
| B07 | Desktop Chrome | Release a key | Voice fades and stops; voice count eventually returns to zero | Not run |
| B08 | Desktop Chrome | Enable LOOP, hold a key, release it | Sample loops while held and stops after release envelope | Not run |
| B09 | Desktop Chrome | Press ALL NOTES OFF | All voices retire and keys visually return to idle | Not run |
| B10 | Desktop Chrome | Select PATCH / PARTIAL / DISK / SYSTEM | Pages render without implying unsupported S-760 functions are implemented | Not run |
| B11 | iOS Safari | Open HTTPS page and tap Enable Audio | AudioContext starts after user gesture; no unsupported API assumptions | Not run |
| B12 | iOS Safari | Import mono and stereo WAV from Files | Local decode works; no server upload occurs | Not run |
| B13 | iOS Safari | Touch/drag virtual keys | Pointer capture and Note Off work when touch ends or is cancelled | Not run |
| B14 | iOS Safari | Rotate device portrait/landscape | Layout remains usable and keyboard stays visible | Not run |
| B15 | Android Chrome | Enable Audio and import WAV | Same functional path as desktop; no console error | Not run |
| B16 | Android Chrome | Touch/drag keys and All Notes Off | No stuck voices after pointer cancel, app backgrounding, or stop | Not run |

## Regression evidence available before manual testing

- Node host tests cover keyboard note range, transposition, voice allocation, mocked WAV decode, loop, gain, release, voice stealing and All Notes Off.
- Portable PCM C host tests are a separate code path. Passing them does not establish parity with the browser AudioBuffer renderer.
- Browser tests do not establish Roland S-760 hardware behavior or FM-1 integration.

## Manual test record

For each run, record:
- Date/time and browser version.
- Device and operating-system version.
- Fixture filename, PCM format, sample rate, channel count and duration.
- Whether audio started and whether the audible pitch/loop/release behavior matched expectations.
- Console errors and any device-specific failure.

Do not mark B11–B16 passed without actual iOS Safari/Android Chrome testing. Do not claim a browser or hardware test from Node mocks.

# MIDI Channel-Mode Release Audit — 2026-12-25

## Finding

The MIDI parser classifies CC 120 (All Sound Off) and CC 123 (All Notes Off) as ordinary `cc` messages and records them in the CC inventory. The UI forwards only Note On/Off messages to the playback application. Therefore neither channel-mode message released active MIDI voices, and pending MIDI sample-decode requests were not invalidated by these messages.

## Remediation in this branch

- Preserve MIDI session, input port and channel on each playback request.
- Forward CC 120 and CC 123 to the playback application.
- CC 123 releases matching held voices through the normal release envelope.
- CC 120 immediately retires matching voices by exact voice handle.
- Both messages discard matching pending requests so a late decode cannot start a voice.
- Keyboard voices, other MIDI channels, other ports and other sessions remain untouched.

## Validation

Added `tests/s760_midi_channel_mode.test.mjs` for channel isolation, port isolation, keyboard independence, immediate versus envelope release, and pending decode cancellation. This is host-side test coverage; it is not physical FM-1 validation.

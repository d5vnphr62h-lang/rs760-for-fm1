import { S760NoteOwnership } from './s760-playback.js';

/** Bind the real keyboard release handlers used by the browser app. */
export function bindS760KeyboardReleaseEvents({ key, note, ownership, updateVoiceCount, windowRef = window }) {
  const release = event => {
    ownership.noteOff(S760NoteOwnership.keyboardOwner(event.pointerId, note));
    if (key.hasPointerCapture?.(event.pointerId)) key.releasePointerCapture(event.pointerId);
    key.classList.remove('active');
    windowRef.setTimeout(updateVoiceCount, 120);
  };
  key.addEventListener('pointerup', release);
  key.addEventListener('pointercancel', release);
  key.addEventListener('lostpointercapture', release);
  return () => {
    key.removeEventListener('pointerup', release);
    key.removeEventListener('pointercancel', release);
    key.removeEventListener('lostpointercapture', release);
  };
}

/** Bind the exact MIDI session/note event handlers used by web/app.js. */
export function bindS760MidiPlaybackEvents({
  windowRef = window, ownership, engine, getObjectGraph, resolveKeyboardSample,
  setAudioState, updateVoiceCount, setMessage,
}) {
  const onSession = event => {
    ownership.startMidiSession(event.detail.midiSessionEpoch);
    windowRef.setTimeout(updateVoiceCount, 120);
  };
  const onNote = async event => {
    const message = event.detail;
    if (!message || !['noteon', 'noteoff'].includes(message.type)) return;
    const owner = S760NoteOwnership.midiOwner(message);
    if (message.type === 'noteoff') {
      ownership.noteOff(owner);
      updateVoiceCount();
      windowRef.setTimeout(updateVoiceCount, 120); // after the release tail
      return;
    }
    try {
      const request = { owner, note: message.note, velocity: message.velocity, midiSessionEpoch: message.midiSessionEpoch, portId: message.portId, channel: message.channel };
      if (getObjectGraph()) {
        const resolved = resolveKeyboardSample(message.note);
        if (!resolved?.sample) return;
        request.slot = resolved.sampleIndex;
      } else {
        request.buffer = engine.buffer;
      }
      const { status } = await ownership.noteOn(request);
      if (status !== 'started') return;
      setAudioState(true);
      updateVoiceCount();
    } catch (error) {
      setMessage(`MIDI NOTE ERROR · ${error.message}`);
    }
  };
  windowRef.addEventListener('s760-midi-session', onSession);
  windowRef.addEventListener('s760-midi-note', onNote);
  return () => {
    windowRef.removeEventListener('s760-midi-session', onSession);
    windowRef.removeEventListener('s760-midi-note', onNote);
  };
}

import { BrowserSampleEngine, keyboardNotes, noteName } from './s760-web-engine.js';

const $ = id => document.getElementById(id);
const engine = new BrowserSampleEngine();
const keyboard = $('keyboard');
const wavFile = $('wavFile');
let sampleInfo = null;
let activePage = 'performance';

function setMessage(message) {
  $('mainMessage').textContent = message;
  $('partialMessage').textContent = message;
  $('footerStatus').textContent = message;
}

function setAudioState(active) {
  $('audioDot').classList.toggle('on', active);
  $('audioState').textContent = active ? 'AUDIO READY' : 'AUDIO STANDBY';
  $('systemMessage').textContent = active ? `AUDIO CONTEXT: ${engine.context?.sampleRate || 'READY'} HZ` : 'AUDIO CONTEXT NOT STARTED';
}

function renderKeyboard() {
  keyboard.replaceChildren();
  for (const item of keyboardNotes()) {
    const key = document.createElement('button');
    key.type = 'button';
    key.className = `key ${item.black ? 'black' : 'white'}`;
    key.textContent = item.label;
    key.dataset.note = String(item.note);
    const left = item.black ? item.whiteIndex * 6.25 - 1.7 : item.whiteIndex * 6.25;
    key.style.left = `${left}%`;
    key.setAttribute('aria-label', `${item.label}, MIDI ${item.note}`);
    key.addEventListener('pointerdown', async event => {
      event.preventDefault();
      key.setPointerCapture?.(event.pointerId);
      key.classList.add('active');
      try {
        await engine.ensureAudio();
        setAudioState(true);
        engine.noteOn(item.note, 100);
        updateVoiceCount();
      } catch (error) { setMessage(error.message); }
    });
    const release = event => {
      if (key.hasPointerCapture?.(event.pointerId)) key.releasePointerCapture(event.pointerId);
      key.classList.remove('active');
      engine.noteOff(item.note);
      window.setTimeout(updateVoiceCount, 120);
    };
    key.addEventListener('pointerup', release);
    key.addEventListener('pointercancel', release);
    key.addEventListener('lostpointercapture', () => { key.classList.remove('active'); engine.noteOff(item.note); });
    keyboard.append(key);
  }
}

function updateVoiceCount() {
  const count = engine.voices.filter(voice => voice.active).length;
  $('voiceCount').textContent = `${String(count).padStart(2, '0')} / 04`;
}

function showPage(mode) {
  activePage = mode;
  document.querySelectorAll('.screen-page').forEach(page => page.classList.toggle('active', page.dataset.page === mode));
  document.querySelectorAll('.mode-button').forEach(button => button.classList.toggle('active', button.dataset.mode === mode));
  $('modeLabel').textContent = ({ performance:'PERFORMANCE PLAY', patch:'PATCH EDIT', partial:'PARTIAL EDIT', sample:'SAMPLE EDIT', disk:'DISK / VOLUME', system:'SYSTEM' })[mode];
}

async function importWav(file) {
  if (!file) return;
  if (!/\.wav$/i.test(file.name) && file.type !== 'audio/wav' && file.type !== 'audio/x-wav') {
    setMessage('PLEASE SELECT A WAV FILE');
    return;
  }
  try {
    const info = await engine.loadArrayBuffer(await file.arrayBuffer());
    sampleInfo = { ...info, name: file.name };
    $('sampleName').textContent = file.name.toUpperCase().slice(0, 28);
    $('patchName').textContent = file.name.replace(/\.wav$/i, '').toUpperCase().slice(0, 18);
    $('sampleRate').textContent = `${info.sampleRate} HZ`;
    $('sampleFrames').textContent = info.frames.toLocaleString();
    $('sampleDuration').textContent = `${info.duration.toFixed(2)} S`;
    $('sampleChannels').textContent = String(info.channels);
    $('sampleStatus').textContent = `SAMPLE: ${file.name.toUpperCase().slice(0, 24)}`;
    $('performanceName').textContent = 'USER SAMPLE PERFORMANCE';
    $('mainMessage').textContent = `LOADED ${file.name.toUpperCase().slice(0, 38)}`;
    $('partialMessage').textContent = `${info.channels} CHANNEL · PCM BUFFER RESIDENT`;
    $('systemMessage').textContent = `AUDIO CONTEXT: ${info.sampleRate} HZ SOURCE`;
    $('footerStatus').textContent = `${info.duration.toFixed(2)} SEC · ${info.frames.toLocaleString()} FRAMES`;
    setAudioState(true);
    showPage('performance');
  } catch (error) {
    setMessage(`WAV LOAD FAILED: ${error.message}`);
  }
}

$('loadButton').addEventListener('click', () => wavFile.click());
$('importFromDisk').addEventListener('click', () => wavFile.click());
wavFile.addEventListener('change', event => importWav(event.target.files?.[0]));
$('audioButton').addEventListener('click', async () => {
  try { await engine.ensureAudio(); setAudioState(true); $('audioButton').textContent = 'AUDIO ENABLED'; }
  catch (error) { setMessage(error.message); }
});
$('stopButton').addEventListener('click', () => { engine.stopAll(); updateVoiceCount(); document.querySelectorAll('.key.active').forEach(key => key.classList.remove('active')); });
$('rootKey').addEventListener('input', event => {
  engine.rootKey = Number(event.target.value);
  $('rootValue').textContent = noteName(engine.rootKey);
});
$('fineTune').addEventListener('input', event => {
  engine.fineTuneCents = Number(event.target.value);
  $('tuneValue').textContent = `${engine.fineTuneCents > 0 ? '+' : ''}${engine.fineTuneCents} ct`;
});
$('master').addEventListener('input', event => {
  const value = Number(event.target.value);
  engine.setMasterGain(value / 100);
  $('masterValue').textContent = `${value}%`;
});
$('loopToggle').addEventListener('change', event => { engine.loopEnabled = event.target.checked; });
document.querySelectorAll('.mode-button').forEach(button => button.addEventListener('click', () => showPage(button.dataset.mode)));

renderKeyboard();
showPage(activePage);
setAudioState(false);
setMessage('LOAD A MONO OR STEREO WAV TO BEGIN');

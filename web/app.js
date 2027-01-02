import { BrowserSampleEngine, keyboardNotes, noteName } from './s760-web-engine.js';
import { S760PlaybackGuard } from './s760-playback-guard.js';
import { wireEncoders } from './s760-knobs.js';
import { computeStageFit } from './s760-stage-fit.js';
import { loadS760ObjectGraph, resolveSampleForNote, sampleWavFilename } from './s760-object-graph.js';

const $ = id => document.getElementById(id);
const engine = new BrowserSampleEngine();
const playbackGuard = new S760PlaybackGuard();
const keyboard = $('keyboard');
const wavFile = $('wavFile');
const graphFile = $('wavBank');
let sampleInfo = null;
let activePage = 'performance';
let objectGraph = null;
let selectedVolume = 0;
let selectedPerformance = 0;
let selectedPart = 1;
let keyBase = 60; // lowest of the 27 musical keys; octave buttons move it by 12 within MIDI 24..96
const sampleBank = new Map();
const decodedSampleBank = new Map();
let playbackMode = 'audition'; // explicit source selection: single WAV or CD-ROM bank
const MAX_DECODED_SAMPLES = 8;

function getCachedSample(index) {
  const buffer = decodedSampleBank.get(index);
  if (!buffer) return null;
  decodedSampleBank.delete(index);
  decodedSampleBank.set(index, buffer);
  return buffer;
}
function cacheDecodedSample(index, buffer) {
  decodedSampleBank.delete(index);
  decodedSampleBank.set(index, buffer);
  while (decodedSampleBank.size > MAX_DECODED_SAMPLES) {
    const oldest = decodedSampleBank.keys().next().value;
    decodedSampleBank.delete(oldest);
  }
}
let stageScale = 1;
let stageOrientation = 'landscape';

// The stage is centred by CSS (see #stage in styles.css). JS only measures the
// box the stage lives in (#safe, the safe-area box inside #viewport) and sets
// the scale. Measuring our own container, instead of window or browser-reported viewport
// numbers, is what keeps Chrome and Safari consistent: both report the
// container size correctly even when they disagree about the "viewport".
function fitStage() {
  const safe = $('safe');
  const stage = $('stage');
  if (!safe || !stage) return;
  const box = safe.getBoundingClientRect();
  const fit = computeStageFit(box.width, box.height);
  stageScale = fit.scale;
  stageOrientation = fit.portrait ? 'portrait' : 'landscape';
  stage.dataset.orientation = stageOrientation;
  stage.style.transform = fit.transform;
}
function setMessage(message) {
  $('mainMessage').textContent = message;
  $('partialMessage').textContent = message;
  $('footerStatus').textContent = message;
  $('functionStatus').textContent = message;
}
function setAudioState(active) {
  $('audioDot').classList.toggle('on', active);
  $('audioState').textContent = active ? 'AUDIO READY' : 'AUDIO STANDBY';
  $('systemMessage').textContent = active ? `AUDIO CONTEXT: ${engine.context?.sampleRate || 'READY'} HZ` : 'AUDIO CONTEXT NOT STARTED';
}
function updateVoiceCount() {
  $('voiceCount').textContent = `${String(engine.voices.filter(voice => voice.active).length).padStart(2, '0')} / 04`;
}
function setSelectOptions(select, options, selected) {
  select.replaceChildren();
  for (const option of options) {
    const element = document.createElement('option');
    element.value = String(option.value);
    element.textContent = option.label;
    select.append(element);
  }
  select.value = String(selected);
}
function renderGraphSelectors() {
  if (!objectGraph) return;
  const volume = objectGraph.volumes[selectedVolume];
  const performances = volume.performances;
  if (!performances.includes(selectedPerformance)) selectedPerformance = performances[0] ?? 0;
  const performance = objectGraph.performances[selectedPerformance];
  if (!performance.parts.some(([part]) => part === selectedPart)) selectedPart = performance.parts[0]?.[0] ?? 1;
  setSelectOptions($('volumeSelect'), objectGraph.volumes.map((item, index) => ({ value: index, label: item.name })), selectedVolume);
  setSelectOptions($('performanceSelect'), performances.map(index => ({ value: index, label: objectGraph.performances[index].name })), selectedPerformance);
  setSelectOptions($('partSelect'), performance.parts.map(([part, patchIndex]) => ({
    value: part, label: `PART ${String(part).padStart(2, '0')} · ${objectGraph.patches[patchIndex].name}`,
  })), selectedPart);
  updateGraphDisplay();
}
function updateGraphDisplay() {
  if (!objectGraph) return;
  const volume = objectGraph.volumes[selectedVolume];
  const performance = objectGraph.performances[selectedPerformance];
  const partEntry = performance.parts.find(([part]) => part === selectedPart);
  const patch = partEntry ? objectGraph.patches[partEntry[1]] : null;
  $('performanceName').textContent = performance.name.toUpperCase().slice(0, 30);
  $('partDisplay').textContent = `${String(selectedPart).padStart(2, '0')} / 32`;
  $('patchPageName').textContent = patch?.name.toUpperCase().slice(0, 30) || 'NO PATCH';
  $('patchMessage').textContent = patch ? `${patch.key_zones.length} KEY ZONES · MIDI 21–108` : 'NO PATCH ASSIGNED';
  $('patchName').textContent = patch?.name.toUpperCase().slice(0, 18) || 'NO PATCH';
  $('graphStatus').textContent = `${volume.name} → ${performance.name} → PART ${selectedPart}${patch ? ` → ${patch.name}` : ''}`;
  $('graphCounts').textContent = `${objectGraph.counts.volumes} VOL · ${objectGraph.counts.performances} PERF · ${objectGraph.counts.patches} PATCH · ${objectGraph.counts.partials} PARTIAL · ${objectGraph.counts.samples} SAMPLE`;
  updateBankStatus();
}
function getSelectedPatchSampleIndexes() {
  if (!objectGraph) return [];
  const performance = objectGraph.performances[selectedPerformance];
  const entry = performance?.parts.find(([part]) => part === selectedPart);
  const patch = entry ? objectGraph.patches[entry[1]] : null;
  if (!patch) return [];
  const partialIndexes = new Set(patch.key_zones.map(([, , partialIndex]) => partialIndex));
  const sampleIndexes = new Set();
  for (const partialIndex of partialIndexes) {
    for (const sampleIndex of objectGraph.partials[partialIndex]?.sample_slots || []) {
      if (sampleIndex !== null) sampleIndexes.add(sampleIndex);
    }
  }
  return [...sampleIndexes];
}
function updateBankStatus() {
  const status = $('bankStatus');
  if (!status || !objectGraph) return;
  const required = getSelectedPatchSampleIndexes();
  const loaded = required.filter(index => sampleBank.has(index));
  const missing = required.length - loaded.length;
  const sourceLabel = playbackMode === 'cdrom' ? 'CD-ROM ACTIVE' : (sampleInfo ? 'AUDITION ACTIVE' : 'NO PCM SOURCE ACTIVE');
  status.textContent = sampleBank.size
    ? `${sourceLabel} · PATCH BANK COVERAGE ${loaded.length}/${required.length} · ${sampleBank.size}/${objectGraph.samples.length} FILES MAPPED · ${missing} PATCH SAMPLES MISSING`
    : `${sourceLabel} · PCM BANK NOT LOADED · THIS PATCH NEEDS ${required.length} SAMPLE(S)`;
}
async function initializeObjectGraph() {
  try {
    objectGraph = await loadS760ObjectGraph();
    selectedPerformance = objectGraph.volumes[selectedVolume]?.performances[0] ?? 0;
    selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
    renderGraphSelectors();
    $('graphStatus').textContent = 'CD-ROM OBJECT GRAPH VALIDATED · PCM FILES NOT INCLUDED';
    $('mainMessage').textContent = 'SELECT A PART AND IMPORT ITS ORIGINAL WAV FILES';
  } catch (error) {
    $('graphStatus').textContent = `GRAPH UNAVAILABLE: ${error.message}`;
    $('mainMessage').textContent = 'CD-ROM INDEX UNAVAILABLE · CHECK DISK PAGE';
    $('footerStatus').textContent = 'INDEX ERROR';
  }
}
function resolveKeyboardSample(note) {
  if (!objectGraph) return null;
  return resolveSampleForNote(objectGraph, {
    volumeIndex: selectedVolume, performanceIndex: selectedPerformance, part: selectedPart,
  }, note);
}
function renderKeyboard() {
  keyboard.replaceChildren();
  for (const item of keyboardNotes(keyBase)) {
    const key = document.createElement('button');
    key.type = 'button';
    key.className = `key ${item.black ? 'black' : 'white'}`;
    key.textContent = item.label;
    key.dataset.note = String(item.note);
    // The physical FM-1 has two distinct rows of silicone pads:
    // 11 black-note pads above 16 white-note pads, not overlapping piano keys.
    const left = item.black
      ? item.whiteIndex * 6.25 - 2.8
      : item.whiteIndex * 6.25 + 0.3;
    key.style.left = `${left}%`;
    key.setAttribute('aria-label', `${item.label}, MIDI ${item.note}`);
    key.addEventListener('pointerdown', async event => {
      event.preventDefault();
      key.setPointerCapture?.(event.pointerId);
      key.classList.add('active');
      const request = playbackGuard.begin(event.pointerId);
      try {
        await engine.ensureAudio();
        if (!playbackGuard.isCurrent(request)) return;
        setAudioState(true);
        // Once a CD-ROM bank is imported, it is the active source. Never
        // substitute a stale standalone audition WAV for a missing bank Sample.
        let startedVoice = null;
        let playbackBuffer = null;
        if (objectGraph && playbackMode === 'cdrom' && sampleBank.size > 0) {
          const resolved = resolveKeyboardSample(item.note);
          if (!resolved?.sample) {
            setMessage(resolved?.partial ? `NO SAMPLE ASSIGNED · ${resolved.partial.name}` : 'NO PARTIAL ASSIGNED FOR THIS KEY');
            return;
          }
          let buffer = getCachedSample(resolved.sampleIndex);
          const sampleFile = sampleBank.get(resolved.sampleIndex);
          if (!buffer && sampleFile) {
            setMessage(`DECODING ${sampleFile.name}`);
            const wavBytes = await sampleFile.arrayBuffer();
            if (!playbackGuard.isCurrent(request)) return;
            buffer = await engine.decodeSample(wavBytes);
            if (!playbackGuard.isCurrent(request)) return;
            cacheDecodedSample(resolved.sampleIndex, buffer);
          }
          if (!buffer) {
            setMessage(`CD-ROM SAMPLE MISSING · IMPORT ${sampleWavFilename(resolved.sample, resolved.sampleIndex)}`);
            return;
          }
          playbackBuffer = buffer;
          startedVoice = engine.noteOn(item.note, 100, buffer, engine.rootKey);
          if (startedVoice) playbackGuard.attachVoice(request, startedVoice);
          $('partialMessage').textContent = `${resolved.partial.name} · ${resolved.sample.name}`;
        } else if (sampleInfo && engine.buffer) {
          playbackBuffer = engine.buffer;
          startedVoice = engine.noteOn(item.note, 100);
          if (startedVoice) playbackGuard.attachVoice(request, startedVoice);
        } else if (objectGraph) {
          const resolved = resolveKeyboardSample(item.note);
          if (!resolved?.sample) {
            setMessage(resolved?.partial ? `NO SAMPLE ASSIGNED · ${resolved.partial.name}` : 'NO PARTIAL ASSIGNED FOR THIS KEY');
            return;
          }
          setMessage(`IMPORT BANK · ${sampleWavFilename(resolved.sample, resolved.sampleIndex)}`);
          return;
        } else if (engine.buffer) {
          playbackBuffer = engine.buffer;
          startedVoice = engine.noteOn(item.note, 100);
          if (startedVoice) playbackGuard.attachVoice(request, startedVoice);
        } else {
          setMessage('LOAD A WAV SAMPLE OR WAIT FOR THE CD-ROM GRAPH');
          return;
        }
        updateVoiceCount();
        if (startedVoice) {
          $('mainMessage').textContent = `VOICE STARTED · ${noteName(item.note)} · ${playbackBuffer.duration.toFixed(2)}S / ${playbackBuffer.sampleRate}HZ`;
          $('systemMessage').textContent = `CONTEXT ${engine.context.state.toUpperCase()} · SOURCE STARTED · ${engine.voices.filter(voice => voice.active).length} ACTIVE VOICE(S)`;
        } else {
          setMessage('NO VOICE CREATED · CHECK AUDIO AND SAMPLE STATE');
        }
      } catch (error) { setMessage(error.message); }
    });
    const release = event => {
      if (key.hasPointerCapture?.(event.pointerId)) key.releasePointerCapture(event.pointerId);
      key.classList.remove('active');
      const voice = playbackGuard.release(event.pointerId);
      if (voice) engine.noteOffVoice(voice);
      window.setTimeout(updateVoiceCount, 120);
    };
    key.addEventListener('pointerup', release);
    key.addEventListener('pointercancel', release);
    key.addEventListener('lostpointercapture', event => {
      key.classList.remove('active');
      const voice = playbackGuard.release(event.pointerId);
      if (voice) engine.noteOffVoice(voice);
      window.setTimeout(updateVoiceCount, 120);
    });
    keyboard.append(key);
  }
}
function showPage(mode) {
  activePage = mode;
  document.querySelectorAll('.screen-page').forEach(page => page.classList.toggle('active', page.dataset.page === mode));
  document.querySelectorAll('.mode-button').forEach(button => button.classList.toggle('active', button.dataset.mode === mode));
  document.querySelectorAll('.fm1-function').forEach(button => {
    const active = button.dataset.pageTarget === mode;
    button.classList.toggle('active', active);
    button.setAttribute('aria-pressed', String(active));
  });
  $('modeLabel').textContent = ({ performance:'PERFORMANCE PLAY', patch:'PATCH VIEW', partial:'PARTIAL VIEW', sample:'SAMPLE BANK', disk:'DISK / VOLUME', system:'SYSTEM' })[mode];
}
function handleFunctionButton(name) {
  switch (name) {
    case 'HOME':
      showPage('performance');
      setMessage('HOME · PERFORMANCE VIEW');
      break;
    case 'EDIT':
      showPage('patch');
      setMessage('PATCH VIEW · PARAMETER EDITING IS NOT IMPLEMENTED');
      break;
    case 'SEL':
      showPage('disk');
      $('volumeSelect').focus();
      setMessage('SELECT VOLUME, PERFORMANCE OR PART');
      break;
    case 'GLO':
      showPage('system');
      setMessage('GLOBAL SYSTEM STATUS');
      break;
    case 'ENV':
      showPage('partial');
      setMessage('PARTIAL VIEW · ENVELOPE EDITING IS NOT IMPLEMENTED');
      break;
    case 'LFO':
      showPage('partial');
      setMessage('PARTIAL VIEW · LFO EDITING IS NOT IMPLEMENTED');
      break;
    case 'FX':
      setMessage('FX PAGE NOT IMPLEMENTED');
      break;
    case 'SAVE':
      setMessage('SAVE NOT AVAILABLE · NO PERSISTENT SAVE PATH');
      break;
    case 'ARP':
      setMessage('ARPEGGIATOR NOT IMPLEMENTED');
      break;
    case 'SEQ':
      setMessage('SEQUENCER NOT IMPLEMENTED');
      break;
    case 'PLAY/STOP':
      playbackGuard.invalidate();
      engine.stopAll();
      updateVoiceCount();
      document.querySelectorAll('.key.active').forEach(key => key.classList.remove('active'));
      setMessage('ALL VOICES STOPPED · SEQUENCER PLAYBACK NOT IMPLEMENTED');
      break;
    case 'REC':
      setMessage('RECORDING NOT IMPLEMENTED');
      break;
    default:
      setMessage('UNMAPPED FM-1 FUNCTION');
  }
}
async function importWavFiles(files) {
  if (!files?.length) return;
  // A new import invalidates pending key starts before replacing any source.
  playbackGuard.invalidate();
  engine.stopAll();
  sampleInfo = null;
  engine.buffer = null;
  const list = [...files];
  let mapped = 0;
  const unmatched = [];
  const auditionFiles = [];
  for (const file of list) {
    if (!/\.wav$/i.test(file.name) && file.type !== 'audio/wav' && file.type !== 'audio/x-wav') {
      unmatched.push(file.name);
      continue;
    }
    const sampleIndex = objectGraph?.samples.findIndex((sample, index) =>
      sampleWavFilename(sample, index).toLowerCase() === file.name.toLowerCase()) ?? -1;
    if (sampleIndex >= 0) {
      sampleBank.set(sampleIndex, file);
      decodedSampleBank.delete(sampleIndex);
      mapped++;
    } else {
      auditionFiles.push(file);
      unmatched.push(file.name);
    }
    $('graphStatus').textContent = `INDEXING FILES · ${mapped} MAPPED · ${unmatched.length} UNMATCHED`;
  }
  if (auditionFiles.length === 1 && mapped === 0) {
    try {
      const file = auditionFiles[0];
      const buffer = await engine.decodeSample(await file.arrayBuffer());
      engine.buffer = buffer;
      playbackMode = 'audition';
      sampleInfo = { duration: buffer.duration, sampleRate: buffer.sampleRate, frames: buffer.length, channels: buffer.numberOfChannels, name: file.name };
      $('sampleName').textContent = file.name.toUpperCase().slice(0, 28);
      $('sampleChannels').textContent = String(sampleInfo.channels);
      $('sampleRate').textContent = `${sampleInfo.sampleRate} HZ`;
      $('sampleFrames').textContent = sampleInfo.frames.toLocaleString();
      $('sampleDuration').textContent = `${sampleInfo.duration.toFixed(2)} S`;
      $('sampleStatus').textContent = 'AUDITION WAV READY';
      updateBankStatus();
      $('graphStatus').textContent = `WAV DECODED · ${(file.size / 1048576).toFixed(2)} MB · AUDITION ONLY`;
      $('mainMessage').textContent = 'SINGLE WAV READY · PRESS A MUSICAL KEY';
      setAudioState(true);
      showPage('performance');
      return;
    } catch (error) {
      $('graphStatus').textContent = `WAV DECODE FAILED · ${error.message}`;
      return;
    }
  }
  if (mapped > 0) playbackMode = 'cdrom';
  $('sampleStatus').textContent = `SAMPLE BANK · ${sampleBank.size} / ${objectGraph?.samples.length || '?'} FILES MAPPED`;
  $('sampleName').textContent = sampleBank.size ? 'BANK FILES INDEXED' : 'NO SAMPLE';
  $('sampleChannels').textContent = 'LAZY';
  $('sampleRate').textContent = 'ON KEY';
  $('sampleFrames').textContent = '—';
  $('sampleDuration').textContent = '—';
  $('graphStatus').textContent = `${mapped} WAV FILE(S) MAPPED · DECODED ON FIRST KEY PRESS${unmatched.length ? ` · ${unmatched.length} UNMATCHED` : ''}`;
  $('mainMessage').textContent = sampleBank.size ? 'SAMPLE FILES READY · FIRST NOTE DECODES PCM' : 'NO MATCHING WAV FILES · CHECK FILENAMES';
  $('footerStatus').textContent = sampleBank.size ? `${sampleBank.size} FILES READY` : 'NO PCM FILES MAPPED';
  updateBankStatus();
  if (sampleBank.size) showPage('performance');
}
fitStage();
let stageFitFrame = 0;
function scheduleStageFit() {
  if (stageFitFrame) return;
  stageFitFrame = window.requestAnimationFrame(() => {
    stageFitFrame = 0;
    fitStage();
  });
}
// ResizeObserver fires for every change of the container: rotation, browser
// toolbar showing/hiding, split view. The window events are a fallback.
if (typeof ResizeObserver === 'function' && $('safe')) new ResizeObserver(scheduleStageFit).observe($('safe'));
window.addEventListener('resize', scheduleStageFit, { passive: true });
window.addEventListener('orientationchange', scheduleStageFit, { passive: true });

// Render the musical keys before wiring optional controls. A missing optional
// control must never prevent the FM-1 keyboard from being constructed.
renderKeyboard();
function openSingleWavPicker() {
  wavFile.value = '';
  wavFile.click();
}
function openWavBankPicker() {
  graphFile.value = '';
  graphFile.click();
}
async function enableBrowserAudio(button) {
  try {
    await engine.ensureAudio();
    setAudioState(true);
    for (const id of ['audioButton', 'quickAudioButton']) {
      const control = $(id);
      if (control) control.textContent = 'AUDIO READY';
    }
    if (!engine.buffer && sampleBank.size === 0) {
      setMessage('AUDIO READY · LOAD A WAV FILE BEFORE PLAYING');
    } else {
      setMessage('AUDIO READY · PLAY A KEY');
    }
  } catch (error) {
    setAudioState(false);
    setMessage(`AUDIO ERROR · ${error.message}`);
    if (button) button.textContent = 'RETRY AUDIO';
  }
}
$('loadButton').addEventListener('click', openSingleWavPicker);
$('quickLoadButton').addEventListener('click', openSingleWavPicker);
$('quickAudioButton').addEventListener('click', event => enableBrowserAudio(event.currentTarget));
const legacyImportButton = $('importFromDisk');
if (legacyImportButton) legacyImportButton.addEventListener('click', () => graphFile.click());
$('importBankButton').addEventListener('click', openWavBankPicker);
wavFile.addEventListener('change', event => importWavFiles(event.target.files));
graphFile.addEventListener('change', event => importWavFiles(event.target.files));
$('volumeSelect').addEventListener('change', event => {
  selectedVolume = Number(event.target.value);
  selectedPerformance = objectGraph.volumes[selectedVolume].performances[0] ?? 0;
  selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
  renderGraphSelectors();
});
$('performanceSelect').addEventListener('change', event => {
  selectedPerformance = Number(event.target.value);
  selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
  renderGraphSelectors();
});
$('partSelect').addEventListener('change', event => { selectedPart = Number(event.target.value); renderGraphSelectors(); });
$('audioButton').addEventListener('click', event => enableBrowserAudio(event.currentTarget));
document.querySelectorAll('.fm1-function').forEach(button => {
  button.setAttribute('aria-pressed', String(button.dataset.fm1Button === 'HOME'));
  button.addEventListener('click', () => handleFunctionButton(button.dataset.fm1Button));
});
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
function shiftOctave(delta) {
  const next = Math.max(24, Math.min(96, keyBase + delta * 12));
  if (next === keyBase) return;
  playbackGuard.invalidate();
  engine.stopAll();
  keyBase = next;
  renderKeyboard();
  updateVoiceCount();
  setMessage(`KEYS C${Math.floor(keyBase / 12) - 1} – ${noteName(keyBase + 26)}`);
}
$('octDown').addEventListener('click', () => shiftOctave(-1));
$('octUp').addEventListener('click', () => shiftOctave(1));
wireEncoders({ getScale: () => stageScale, getOrientation: () => stageOrientation });
showPage(activePage);
setAudioState(false);
setMessage('LOADING ORIGINAL S-760 CD-ROM OBJECT GRAPH');
initializeObjectGraph();

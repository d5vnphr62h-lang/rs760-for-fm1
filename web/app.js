import { BrowserSampleEngine, keyboardNotes, noteName } from './s760-web-engine.js';
import { loadS760ObjectGraph, resolveSampleForNote, sampleWavFilename } from './s760-object-graph.js';

const $ = id => document.getElementById(id);
const engine = new BrowserSampleEngine();
const keyboard = $('keyboard');
const wavFile = $('wavFile');
const graphFile = $('wavBank');
let sampleInfo = null;
let activePage = 'performance';
let objectGraph = null;
let selectedVolume = 0;
let selectedPerformance = 0;
let selectedPart = 1;
const sampleBank = new Map();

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
        if (objectGraph) {
          const resolved = resolveKeyboardSample(item.note);
          if (!resolved?.sample) {
            setMessage(resolved?.partial ? `NO SAMPLE ASSIGNED · ${resolved.partial.name}` : 'NO PARTIAL ASSIGNED FOR THIS KEY');
            return;
          }
          const buffer = sampleBank.get(resolved.sampleIndex);
          if (!buffer) {
            setMessage(`IMPORT ${sampleWavFilename(resolved.sample, resolved.sampleIndex)}`);
            return;
          }
          engine.noteOn(item.note, 100, buffer, engine.rootKey);
          $('partialMessage').textContent = `${resolved.partial.name} · ${resolved.sample.name}`;
        } else if (engine.buffer) {
          engine.noteOn(item.note, 100);
        } else {
          setMessage('LOAD A WAV SAMPLE OR WAIT FOR THE CD-ROM GRAPH');
          return;
        }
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
function showPage(mode) {
  activePage = mode;
  document.querySelectorAll('.screen-page').forEach(page => page.classList.toggle('active', page.dataset.page === mode));
  document.querySelectorAll('.mode-button').forEach(button => button.classList.toggle('active', button.dataset.mode === mode));
  $('modeLabel').textContent = ({ performance:'PERFORMANCE PLAY', patch:'PATCH EDIT', partial:'PARTIAL EDIT', sample:'SAMPLE EDIT', disk:'DISK / VOLUME', system:'SYSTEM' })[mode];
}
async function importWavFiles(files) {
  if (!files?.length) return;
  const list = [...files];
  let loaded = 0, unmatched = [];
  for (const file of list) {
    if (!/\.wav$/i.test(file.name) && file.type !== 'audio/wav' && file.type !== 'audio/x-wav') {
      unmatched.push(file.name); continue;
    }
    try {
      const buffer = await engine.decodeSample(await file.arrayBuffer());
      const sampleIndex = objectGraph?.samples.findIndex((sample, index) => sampleWavFilename(sample, index) === file.name) ?? -1;
      if (sampleIndex >= 0) sampleBank.set(sampleIndex, buffer);
      else {
        engine.buffer = buffer;
        sampleInfo = { duration: buffer.duration, sampleRate: buffer.sampleRate, frames: buffer.length, channels: buffer.numberOfChannels, name: file.name };
      }
      loaded++;
    } catch (error) { unmatched.push(`${file.name}: ${error.message}`); }
  }
  if (loaded) {
    $('sampleName').textContent = list[0].name.toUpperCase().slice(0, 28);
    $('sampleStatus').textContent = `SAMPLE BANK: ${sampleBank.size} / ${objectGraph?.samples.length || 0}`;
    $('sampleChannels').textContent = sampleInfo ? String(sampleInfo.channels) : 'BANK';
    $('sampleRate').textContent = sampleInfo ? `${sampleInfo.sampleRate} HZ` : 'MIXED';
    $('sampleFrames').textContent = sampleInfo ? sampleInfo.frames.toLocaleString() : '—';
    $('sampleDuration').textContent = sampleInfo ? `${sampleInfo.duration.toFixed(2)} S` : '—';
    $('graphStatus').textContent = `${loaded} WAV FILE(S) DECODED · ${sampleBank.size} GRAPH SAMPLE(S) MAPPED${unmatched.length ? ` · ${unmatched.length} UNMATCHED` : ''}`;
    $('mainMessage').textContent = sampleBank.size ? 'ORIGINAL SAMPLE BANK READY FOR GRAPH PLAYBACK' : 'WAV AUDITION BUFFER READY';
    setAudioState(true);
    showPage('performance');
  } else {
    $('graphStatus').textContent = `NO WAV FILES DECODED · ${unmatched.slice(0, 2).join('; ')}`;
  }
}
// Render the musical keys before wiring optional controls. A missing optional
// control must never prevent the FM-1 keyboard from being constructed.
renderKeyboard();
$('loadButton').addEventListener('click', () => wavFile.click());
const legacyImportButton = $('importFromDisk');
if (legacyImportButton) legacyImportButton.addEventListener('click', () => graphFile.click());
$('importBankButton').addEventListener('click', () => graphFile.click());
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
showPage(activePage);
setAudioState(false);
setMessage('LOADING ORIGINAL S-760 CD-ROM OBJECT GRAPH');
initializeObjectGraph();

import { BrowserSampleEngine, keyboardNotes, noteName } from './s760-web-engine.js';
import { loadS760ObjectGraph, resolveSampleForNote, sampleWavFilename } from './s760-object-graph.js';
import { openS760SampleZip } from './s760-zip-bank.js';
import { S760DecodedSampleCache } from './s760-decoded-cache.js';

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
const decodedSampleBank = new S760DecodedSampleCache(8);
const pendingSampleDecodes = new Map();
const sampleSourceGenerations = new Map();

function fitStage() {
  const viewport = $('viewport');
  const stage = $('stage');
  if (!viewport || !stage) return;
  const scale = Math.min(viewport.clientWidth / 1200, viewport.clientHeight / 675);
  stage.style.transform = `scale(${Math.max(0.1, scale)})`;
}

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

async function getOrDecodeSample(sampleIndex, source) {
  if (!source) return null;
  const cached = decodedSampleBank.get(sampleIndex);
  if (cached) return cached;
  const generation = sampleSourceGenerations.get(sampleIndex) || 0;
  const pending = pendingSampleDecodes.get(sampleIndex);
  if (pending?.source === source && pending.generation === generation) return pending.promise;
  const promise = source.arrayBuffer()
    .then(bytes => engine.decodeSample(bytes))
    .then(buffer => {
      if ((sampleSourceGenerations.get(sampleIndex) || 0) === generation &&
          sampleBank.get(sampleIndex) === source) {
        decodedSampleBank.set(sampleIndex, buffer);
      }
      return buffer;
    })
    .finally(() => {
      if (pendingSampleDecodes.get(sampleIndex)?.promise === promise) {
        pendingSampleDecodes.delete(sampleIndex);
      }
    });
  pendingSampleDecodes.set(sampleIndex, { source, generation, promise });
  return promise;
}
function replaceSampleSource(sampleIndex, source) {
  sampleSourceGenerations.set(sampleIndex, (sampleSourceGenerations.get(sampleIndex) || 0) + 1);
  sampleBank.set(sampleIndex, source);
  decodedSampleBank.delete(sampleIndex);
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
    $('graphStatus').textContent = 'SOUND BANK INDEX VALIDATED · PCM ARCHIVE READY TO IMPORT';
    $('mainMessage').textContent = 'SELECT A PART AND IMPORT ITS ORIGINAL WAV FILES';
  } catch (error) {
    $('graphStatus').textContent = `SOUND BANK INDEX UNAVAILABLE: ${error.message}`;
    $('mainMessage').textContent = 'SOUND BANK INDEX UNAVAILABLE · RETRY FROM DISK PAGE';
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
  for (const item of keyboardNotes()) {
    const key = document.createElement('button');
    key.type = 'button';
    key.className = `key ${item.black ? 'black' : 'white'}`;
    key.textContent = item.label;
    key.dataset.note = String(item.note);
    let pressGeneration = 0;
    const left = item.black ? item.whiteIndex * 6.25 - 1.7 : item.whiteIndex * 6.25;
    key.style.left = `${left}%`;
    key.setAttribute('aria-label', `${item.label}, MIDI ${item.note}`);
    key.addEventListener('pointerdown', async event => {
      event.preventDefault();
      key.setPointerCapture?.(event.pointerId);
      key.classList.add('active');
      const generation = ++pressGeneration;
      try {
        await engine.ensureAudio();
        setAudioState(true);
        if (objectGraph) {
          const resolved = resolveKeyboardSample(item.note);
          if (!resolved?.sample) {
            setMessage(resolved?.partial ? `NO SAMPLE ASSIGNED · ${resolved.partial.name}` : 'NO PARTIAL ASSIGNED FOR THIS KEY');
            return;
          }
          const sampleFile = sampleBank.get(resolved.sampleIndex);
          if (!decodedSampleBank.get(resolved.sampleIndex) && sampleFile) {
            setMessage(`DECODING ${sampleFile.name}`);
          }
          const buffer = await getOrDecodeSample(resolved.sampleIndex, sampleFile);
          if (generation !== pressGeneration || !key.classList.contains('active')) return;
          if (!buffer) {
            setMessage(`IMPORT ${sampleWavFilename(resolved.sample, resolved.sampleIndex)}`);
            return;
          }
          engine.noteOn(item.note, 100, buffer, engine.rootKey);
          $('partialMessage').textContent = `${resolved.partial.name} · ${resolved.sample.name}`;
        } else if (engine.buffer) {
          if (generation !== pressGeneration || !key.classList.contains('active')) return;
          engine.noteOn(item.note, 100);
        } else {
          setMessage('IMPORT SOUND BANK ZIP OR WAV FILES');
          return;
        }
        updateVoiceCount();
      } catch (error) { setMessage(error.message); }
    });
    const release = event => {
      pressGeneration++;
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
// External MIDI notes enter the same musical note path; they never trigger UI controls.
const midiActiveNotes = new Set();
const midiNoteGenerations = new Map();
window.addEventListener('s760-midi-note', async event => {
  const message = event.detail;
  if (!message || !['noteon', 'noteoff'].includes(message.type)) return;
  if (message.type === 'noteoff') {
    midiNoteGenerations.set(message.note, (midiNoteGenerations.get(message.note) || 0) + 1);
    if (midiActiveNotes.delete(message.note)) engine.noteOff(message.note);
    updateVoiceCount();
    return;
  }
  if (midiActiveNotes.has(message.note)) return;
  const generation = (midiNoteGenerations.get(message.note) || 0) + 1;
  midiNoteGenerations.set(message.note, generation);
  try {
    await engine.ensureAudio();
    let buffer = engine.buffer;
    if (objectGraph) {
      const resolved = resolveKeyboardSample(message.note);
      if (!resolved?.sample) return;
      const file = sampleBank.get(resolved.sampleIndex);
      buffer = await getOrDecodeSample(resolved.sampleIndex, file);
    }
    if (midiNoteGenerations.get(message.note) !== generation) return;
    if (!buffer) return;
    midiActiveNotes.add(message.note);
    engine.noteOn(message.note, message.velocity, buffer, engine.rootKey);
    setAudioState(true);
    updateVoiceCount();
  } catch (error) {
    setMessage(`MIDI NOTE ERROR · ${error.message}`);
  }
});

function showPage(mode) {
  activePage = mode;
  document.querySelectorAll('.screen-page').forEach(page => page.classList.toggle('active', page.dataset.page === mode));
  document.querySelectorAll('.mode-button').forEach(button => button.classList.toggle('active', button.dataset.mode === mode));
  $('modeLabel').textContent = ({ performance:'PERFORMANCE PLAY', patch:'PATCH EDIT', partial:'PARTIAL EDIT', sample:'SAMPLE EDIT', disk:'DISK / VOLUME', system:'SYSTEM' })[mode];
}
async function importWavFiles(files) {
  if (!files?.length) return;
  let mapped = 0;
  const unmatched = [];
  const auditionFiles = [];
  const list = [...files];

  try {
    const archives = list.filter(file =>
      file.name.toLowerCase().endsWith('.zip') || file.type === 'application/zip');
    for (const archiveFile of archives) {
      if (!objectGraph) throw new Error('CD-ROM SAMPLE INDEX IS NOT READY');
      $('graphStatus').textContent = `INDEXING ZIP METADATA · ${archiveFile.name}`;
      const archive = await openS760SampleZip(archiveFile);
      let archiveMapped = 0;
      for (let index = 0; index < objectGraph.samples.length; index++) {
        const sample = objectGraph.samples[index];
        const entry = archive.getFile(sampleWavFilename(sample, index));
        if (!entry) continue;
        replaceSampleSource(index, entry);
        mapped++;
        archiveMapped++;
      }
      const notMapped = archive.wavCount - archiveMapped;
      if (notMapped > 0) unmatched.push(`${archive.name}: ${notMapped} WAV ENTRY/ENTRIES NOT IN GRAPH`);
    }
  } catch (error) {
    $('graphStatus').textContent = 'SOUND BANK IMPORT FAILED · ' + error.message;
    $('mainMessage').textContent = 'SOUND BANK ARCHIVE COULD NOT BE INDEXED';
    return;
  }

  for (const file of list) {
    if (file.name.toLowerCase().endsWith('.zip') || file.type === 'application/zip') continue;
    if (!/\.wav$/i.test(file.name) && file.type !== 'audio/wav' && file.type !== 'audio/x-wav') {
      unmatched.push(file.name);
      continue;
    }
    const sampleIndex = objectGraph?.samples.findIndex((sample, index) =>
      sampleWavFilename(sample, index).toLowerCase() === file.name.split('/').pop().toLowerCase()) ?? -1;
    if (sampleIndex >= 0) {
      replaceSampleSource(sampleIndex, file);
      mapped++;
    } else {
      auditionFiles.push(file);
      unmatched.push(file.name);
    }
  }

  if (auditionFiles.length === 1 && mapped === 0) {
    try {
      const file = auditionFiles[0];
      const buffer = await engine.decodeSample(await file.arrayBuffer());
      engine.buffer = buffer;
      sampleInfo = { duration: buffer.duration, sampleRate: buffer.sampleRate, frames: buffer.length, channels: buffer.numberOfChannels, name: file.name };
      $('sampleName').textContent = file.name.toUpperCase().slice(0, 28);
      $('sampleChannels').textContent = String(sampleInfo.channels);
      $('sampleRate').textContent = `${sampleInfo.sampleRate} HZ`;
      $('sampleFrames').textContent = sampleInfo.frames.toLocaleString();
      $('sampleDuration').textContent = `${sampleInfo.duration.toFixed(2)} S`;
      $('sampleStatus').textContent = 'AUDITION WAV READY';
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

  $('sampleStatus').textContent = `SOUND BANK · ${sampleBank.size} / ${objectGraph?.samples.length || '?'} FILES MAPPED`;
  $('sampleName').textContent = sampleBank.size ? 'BANK FILES INDEXED' : 'NO SAMPLE';
  $('sampleChannels').textContent = 'LAZY';
  $('sampleRate').textContent = 'ON KEY';
  $('sampleFrames').textContent = '—';
  $('sampleDuration').textContent = '—';
  $('graphStatus').textContent = mapped + ' SOUND BANK SAMPLE(S) INDEXED · ZIP PAYLOAD DECODED ON FIRST KEY PRESS' + (unmatched.length ? ' · ' + unmatched.length + ' UNMATCHED' : '');
  $('mainMessage').textContent = sampleBank.size ? 'SAMPLE INDEX READY · FIRST NOTE READS ONE ZIP ENTRY' : 'NO MATCHING WAV FILES · CHECK FILENAMES';
  $('footerStatus').textContent = sampleBank.size ? `${sampleBank.size} FILES READY` : 'NO PCM FILES MAPPED';
  if (sampleBank.size) showPage('performance');
}
fitStage();
window.addEventListener('resize', fitStage, { passive: true });
window.addEventListener('orientationchange', () => window.requestAnimationFrame(fitStage), { passive: true });

// Render the musical keys before wiring optional controls. A missing optional
// control must never prevent the FM-1 keyboard from being constructed.
renderKeyboard();
$('loadButton').addEventListener('click', () => wavFile.click());
const legacyImportButton = $('importFromDisk');
if (legacyImportButton) legacyImportButton.addEventListener('click', () => graphFile.click());
$('importBankButton').addEventListener('click', () => graphFile.click());
$('retryGraphButton')?.addEventListener('click', async () => {
  $('graphStatus').textContent = 'RETRYING SOUND BANK INDEX…';
  await initializeObjectGraph();
});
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

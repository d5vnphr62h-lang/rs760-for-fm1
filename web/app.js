import { BrowserSampleEngine, keyboardNotes, noteName } from './s760-web-engine.js';
import { loadS760ObjectGraph, resolveSampleForNote, sampleWavFilename } from './s760-object-graph.js';
import { importWavFiles as processWavFiles, takeSelectedFiles } from './s760-wav-import.js';

const $ = id => document.getElementById(id);
const engine = new BrowserSampleEngine();
const keyboard = $('keyboard');
const wavFile = $('wavFile');
const graphFile = $('wavBank');
let sampleInfo = null;
// true: keys play the single imported WAV; choosing a Volume/Performance/Part or importing a bank returns to the graph.
let auditionMode = false;
const heldKeys = new Map();
let wavImportGeneration = 0;
let activePage = 'performance';
let objectGraph = null;
let selectedVolume = 0;
let selectedPerformance = 0;
let selectedPart = 1;
const sampleBank = new Map();
const decodedSampleBank = new Map();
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
function fitStage() {
  const viewport = $('viewport');
  const stage = $('stage');
  if (!viewport || !stage) return;

  // Keep the fixed viewport anchored to the layout viewport. On mobile,
  // visualViewport is a smaller/movable window inside it; changing the
  // fixed element's own left/top can double-apply that offset in WebKit.
  const visual = window.visualViewport;
  const layoutWidth = document.documentElement.clientWidth;
  const layoutHeight = document.documentElement.clientHeight;
  const visibleWidth = visual?.width ?? layoutWidth;
  const visibleHeight = visual?.height ?? layoutHeight;
  const offsetLeft = visual?.offsetLeft ?? 0;
  const offsetTop = visual?.offsetTop ?? 0;

  const styles = window.getComputedStyle(viewport);
  const horizontalPadding = parseFloat(styles.paddingLeft) + parseFloat(styles.paddingRight);
  const verticalPadding = parseFloat(styles.paddingTop) + parseFloat(styles.paddingBottom);
  const availableWidth = Math.max(1, visibleWidth - horizontalPadding);
  const availableHeight = Math.max(1, visibleHeight - verticalPadding);
  const scale = Math.min(availableWidth / 1200, availableHeight / 675);

  // The grid centers the unscaled 1200x675 stage in the layout viewport.
  // Translate that center to the center of the currently visible viewport.
  const translateX = offsetLeft + visibleWidth / 2 - layoutWidth / 2;
  const translateY = offsetTop + visibleHeight / 2 - layoutHeight / 2;
  stage.style.transform = `translate3d(${translateX}px, ${translateY}px, 0) scale(${Math.max(0.1, scale)})`;
}
function setMessage(message) {
  $('mainMessage').textContent = message;
  $('patchMessage').textContent = message;
  $('partialMessage').textContent = message;
  $('samplePageMessage').textContent = message;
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
    $('mainMessage').textContent = 'CD-ROM INDEX UNAVAILABLE · CHECK DISK PAGE';
    $('patchMessage').textContent = 'CD-ROM INDEX UNAVAILABLE · CHECK DISK PAGE';
    $('partialMessage').textContent = 'CD-ROM INDEX UNAVAILABLE · CHECK DISK PAGE';
    $('samplePageMessage').textContent = 'CD-ROM INDEX UNAVAILABLE · CHECK DISK PAGE';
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
    const left = item.black ? item.whiteIndex * 6.25 - 1.7 : item.whiteIndex * 6.25;
    key.style.left = `${left}%`;
    key.setAttribute('aria-label', `${item.label}, MIDI ${item.note}`);
    key.addEventListener('pointerdown', async event => {
      event.preventDefault();
      key.setPointerCapture?.(event.pointerId);
      key.classList.add('active');
      const press = Symbol();
      heldKeys.set(item.note, press);
      const released = () => heldKeys.get(item.note) !== press;
      try {
        await engine.ensureAudio();
        setAudioState(true);
        if (released()) return;
        if (objectGraph && !auditionMode) {
          const resolved = resolveKeyboardSample(item.note);
          if (!resolved?.sample) {
            setMessage(resolved?.partial ? `NO SAMPLE ASSIGNED · ${resolved.partial.name}` : 'NO PARTIAL ASSIGNED FOR THIS KEY');
            return;
          }
          let buffer = getCachedSample(resolved.sampleIndex);
          const sampleFile = sampleBank.get(resolved.sampleIndex);
          if (!buffer && sampleFile) {
            setMessage(`DECODING ${sampleFile.name}`);
            buffer = await engine.decodeSample(await sampleFile.arrayBuffer());
            cacheDecodedSample(resolved.sampleIndex, buffer);
          }
          if (!buffer) {
            setMessage(`IMPORT ${sampleWavFilename(resolved.sample, resolved.sampleIndex)}`);
            return;
          }
          if (released()) return;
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
      heldKeys.delete(item.note);
      engine.noteOff(item.note);
      window.setTimeout(updateVoiceCount, 120);
    };
    key.addEventListener('pointerup', release);
    key.addEventListener('pointercancel', release);
    key.addEventListener('lostpointercapture', () => { key.classList.remove('active'); heldKeys.delete(item.note); engine.noteOff(item.note); });
    keyboard.append(key);
  }
}
function showPage(mode) {
  activePage = mode;
  document.querySelectorAll('.screen-page').forEach(page => page.classList.toggle('active', page.dataset.page === mode));
  document.querySelectorAll('.mode-button').forEach(button => button.classList.toggle('active', button.dataset.mode === mode));
  $('modeLabel').textContent = ({ performance:'PERFORMANCE PLAY', patch:'PATCH EDIT', partial:'PARTIAL EDIT', sample:'SAMPLE EDIT', disk:'DISK / VOLUME', system:'SYSTEM' })[mode];
}
function renderWavImportState(state) {
  const message = state.message || '';
  $('mainMessage').textContent = message;
  $('patchMessage').textContent = message;
  $('partialMessage').textContent = message;
  $('samplePageMessage').textContent = message;
  $('footerStatus').textContent = message;
  $('graphStatus').textContent = message;
  if (state.status === 'reading' || state.status === 'decoding') {
    $('sampleStatus').textContent = 'WAV IMPORT IN PROGRESS';
  } else if (state.status === 'audition-ready') {
    sampleInfo = state.info;
    auditionMode = true;
    $('sampleName').textContent = state.info.name.toUpperCase().slice(0, 28);
    $('sampleChannels').textContent = String(state.info.channels);
    $('sampleRate').textContent = state.info.sampleRate + ' HZ';
    $('sampleFrames').textContent = state.info.frames.toLocaleString();
    $('sampleDuration').textContent = state.info.duration.toFixed(2) + ' S';
    $('sampleStatus').textContent = 'AUDITION WAV READY';
    $('graphStatus').textContent = 'WAV DECODED · ' + (state.file.size / 1048576).toFixed(2) + ' MB · AUDITION ONLY';
    $('mainMessage').textContent = 'SINGLE WAV READY · PRESS A MUSICAL KEY';
    $('partialMessage').textContent = 'SINGLE WAV AUDITION';
    $('samplePageMessage').textContent = 'AUDITION WAV READY';
    $('footerStatus').textContent = 'WAV READY';
    setAudioState(true);
    showPage('performance');
  } else if (state.status === 'bank-ready') {
    auditionMode = false;
    $('sampleStatus').textContent = 'SAMPLE BANK · ' + state.mappedTotal + ' / ' + (objectGraph?.samples.length || '?') + ' FILES MAPPED';
    $('sampleName').textContent = 'BANK FILES INDEXED';
    $('sampleChannels').textContent = 'LAZY';
    $('sampleRate').textContent = 'ON KEY';
    $('sampleFrames').textContent = '—';
    $('sampleDuration').textContent = '—';
    $('graphStatus').textContent = state.message;
    $('mainMessage').textContent = state.message;
    $('partialMessage').textContent = state.message;
    $('samplePageMessage').textContent = state.message;
    $('footerStatus').textContent = state.mappedTotal + ' FILES READY';
    if (state.mappedTotal) showPage('performance');
  } else if (state.status === 'error') {
    $('sampleStatus').textContent = 'WAV IMPORT ERROR';
    $('mainMessage').textContent = 'WAV LOAD FAILED · ' + message;
    $('partialMessage').textContent = 'WAV LOAD FAILED · ' + message;
    $('samplePageMessage').textContent = 'WAV LOAD FAILED · ' + message;
    $('footerStatus').textContent = 'WAV LOAD ERROR';
    $('graphStatus').textContent = 'WAV LOAD FAILED · ' + message;
  }
}
async function handleWavFiles(files) {
  const generation = ++wavImportGeneration;
  await processWavFiles(files, {
    isCurrent: () => generation === wavImportGeneration,
    engine,
    objectGraph,
    sampleBank,
    decodedSampleBank,
    onState: renderWavImportState,
  });
}
function onWavFileChange(event) {
  const files = takeSelectedFiles(event.currentTarget);
  void handleWavFiles(files);
}
fitStage();
const scheduleStageFit = () => window.requestAnimationFrame(fitStage);
window.addEventListener('resize', scheduleStageFit, { passive: true });
window.addEventListener('orientationchange', scheduleStageFit, { passive: true });
window.visualViewport?.addEventListener('resize', scheduleStageFit, { passive: true });
window.visualViewport?.addEventListener('scroll', scheduleStageFit, { passive: true });

// Render the musical keys before wiring optional controls. A missing optional
// control must never prevent the FM-1 keyboard from being constructed.
renderKeyboard();
$('loadButton').addEventListener('click', () => { wavFile.value = ''; wavFile.click(); });
const legacyImportButton = $('importFromDisk');
if (legacyImportButton) legacyImportButton.addEventListener('click', () => { graphFile.value = ''; graphFile.click(); });
$('importBankButton').addEventListener('click', () => { graphFile.value = ''; graphFile.click(); });
wavFile.addEventListener('change', onWavFileChange);
graphFile.addEventListener('change', onWavFileChange);
$('volumeSelect').addEventListener('change', event => {
  auditionMode = false;
  selectedVolume = Number(event.target.value);
  selectedPerformance = objectGraph.volumes[selectedVolume].performances[0] ?? 0;
  selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
  renderGraphSelectors();
});
$('performanceSelect').addEventListener('change', event => {
  auditionMode = false;
  selectedPerformance = Number(event.target.value);
  selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
  renderGraphSelectors();
});
$('partSelect').addEventListener('change', event => { auditionMode = false; selectedPart = Number(event.target.value); renderGraphSelectors(); });
$('audioButton').addEventListener('click', async () => {
  try { await engine.ensureAudio(); setAudioState(true); $('audioButton').textContent = 'AUDIO ENABLED'; }
  catch (error) { setMessage(error.message); }
});
$('stopButton').addEventListener('click', () => { heldKeys.clear(); engine.stopAll(); updateVoiceCount(); document.querySelectorAll('.key.active').forEach(key => key.classList.remove('active')); });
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

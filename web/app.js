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
let octaveShift = 0;
let keyVelocity = 100;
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
  const stage = $('stage');
  const viewport = $('viewport');
  if (!stage || !viewport) return;
  const portrait = window.matchMedia('(orientation: portrait)').matches;
  viewport.classList.toggle('portrait-mode', portrait);
  if (portrait) return;

  // Position the fixed-size chassis explicitly in the visible viewport.
  // Do not rely on grid centering: an oversized grid item can fall back to
  // start alignment on mobile, leaving the scaled chassis clipped off-screen.
  const visual = window.visualViewport;
  const layoutWidth = document.documentElement.clientWidth;
  const layoutHeight = document.documentElement.clientHeight;
  const visibleWidth = visual?.width ?? layoutWidth;
  const visibleHeight = visual?.height ?? layoutHeight;
  const offsetLeft = visual?.offsetLeft ?? 0;
  const offsetTop = visual?.offsetTop ?? 0;

  const viewportStyles = window.getComputedStyle($('viewport'));
  const paddingLeft = parseFloat(viewportStyles.paddingLeft) || 0;
  const paddingRight = parseFloat(viewportStyles.paddingRight) || 0;
  const paddingTop = parseFloat(viewportStyles.paddingTop) || 0;
  const paddingBottom = parseFloat(viewportStyles.paddingBottom) || 0;
  const availableWidth = Math.max(1, visibleWidth - paddingLeft - paddingRight);
  const availableHeight = Math.max(1, visibleHeight - paddingTop - paddingBottom);
  const scale = Math.max(0.1, Math.min(availableWidth / 1200, availableHeight / 675));
  const centerX = offsetLeft + paddingLeft + availableWidth / 2;
  const centerY = offsetTop + paddingTop + availableHeight / 2;

  stage.style.left = `${centerX}px`;
  stage.style.top = `${centerY}px`;
  stage.style.transform = `translate(-50%, -50%) scale(${scale})`;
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
  const blackRow = document.createElement('div');
  const whiteRow = document.createElement('div');
  blackRow.className = 'key-row black-row';
  whiteRow.className = 'key-row white-row';
  for (const item of keyboardNotes()) {
    const key = document.createElement('button');
    key.type = 'button';
    key.className = `key ${item.black ? 'black' : 'white'}`;
    key.textContent = item.label;
    key.dataset.note = String(item.note);
    const left = item.black ? item.whiteIndex * 6.25 - 1.7 : item.whiteIndex * 6.25;
    key.style.left = `${left}%`;
    key.setAttribute('aria-label', `${item.label}, MIDI ${item.note}`);
    let heldMidiNote = item.note;
    key.addEventListener('pointerdown', async event => {
      event.preventDefault();
      heldMidiNote = item.note + octaveShift;
      if (heldMidiNote < 0 || heldMidiNote > 127) return;
      key.setPointerCapture?.(event.pointerId);
      key.classList.add('active');
      const press = Symbol();
      heldKeys.set(heldMidiNote, press);
      const released = () => heldKeys.get(heldMidiNote) !== press;
      try {
        await engine.ensureAudio();
        setAudioState(true);
        if (released()) return;
        if (objectGraph && !auditionMode) {
          const resolved = resolveKeyboardSample(heldMidiNote);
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
            const requiredFile = sampleWavFilename(resolved.sample, resolved.sampleIndex);
            const slot = resolved.partial.sample_slots.indexOf(resolved.sampleIndex) + 1;
            $('partialMessage').textContent = `${resolved.partial.name} → ${resolved.sample.name} · SMT SLOT ${slot}`;
            $('sampleName').textContent = resolved.sample.name.toUpperCase().slice(0, 28);
            $('samplePageMessage').textContent = `WAV REQUIRED · ${requiredFile}`;
            setMessage(`WAV REQUIRED · ${requiredFile}`);
            return;
          }
          if (released()) return;
          engine.noteOn(heldMidiNote, keyVelocity, buffer, engine.rootKey);
          $('partialMessage').textContent = `${resolved.partial.name} · ${resolved.sample.name}`;
        } else if (engine.buffer) {
          engine.noteOn(heldMidiNote, keyVelocity);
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
      heldKeys.delete(heldMidiNote);
      engine.noteOff(heldMidiNote);
      window.setTimeout(updateVoiceCount, 120);
    };
    key.addEventListener('pointerup', release);
    key.addEventListener('pointercancel', release);
    key.addEventListener('lostpointercapture', () => { key.classList.remove('active'); heldKeys.delete(heldMidiNote); engine.noteOff(heldMidiNote); });
    (item.black ? blackRow : whiteRow).append(key);
  }
  keyboard.append(blackRow, whiteRow);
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

function chooseVolume(index) {
  if (!objectGraph) return;
  const count = objectGraph.volumes.length;
  selectedVolume = (index + count) % count;
  selectedPerformance = objectGraph.volumes[selectedVolume].performances[0] ?? 0;
  selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
  auditionMode = false;
  renderGraphSelectors();
}
function choosePerformance(offset) {
  if (!objectGraph) return;
  const performances = objectGraph.volumes[selectedVolume]?.performances ?? [];
  if (!performances.length) return;
  const current = Math.max(0, performances.indexOf(selectedPerformance));
  selectedPerformance = performances[(current + offset + performances.length) % performances.length];
  selectedPart = objectGraph.performances[selectedPerformance]?.parts[0]?.[0] ?? 1;
  auditionMode = false;
  renderGraphSelectors();
}
function choosePart(offset) {
  if (!objectGraph) return;
  const parts = objectGraph.performances[selectedPerformance]?.parts ?? [];
  if (!parts.length) return;
  const current = Math.max(0, parts.findIndex(([part]) => part === selectedPart));
  selectedPart = parts[(current + offset + parts.length) % parts.length][0];
  auditionMode = false;
  renderGraphSelectors();
}
function setRootKey(value) {
  engine.rootKey = Math.max(0, Math.min(127, Math.round(value)));
  $('rootKey').value = String(engine.rootKey);
  $('rootValue').textContent = noteName(engine.rootKey);
}
function setFineTune(value) {
  engine.fineTuneCents = Math.max(-100, Math.min(100, Math.round(value)));
  $('fineTune').value = String(engine.fineTuneCents);
  $('tuneValue').textContent = `${engine.fineTuneCents > 0 ? '+' : ''}${engine.fineTuneCents} ct`;
}
function setMaster(value) {
  const numeric = Math.max(0, Math.min(100, Math.round(value)));
  engine.setMasterGain(numeric / 100);
  $('master').value = String(numeric);
  $('masterValue').textContent = `${numeric}%`;
}
function setVelocity(value) {
  keyVelocity = Math.max(1, Math.min(127, Math.round(value)));
}
function setOctave(value) {
  octaveShift = Math.max(-5, Math.min(3, Math.round(value)));
  $('octaveValue').textContent = octaveShift > 0 ? `+${octaveShift}` : String(octaveShift);
}
const pageOrder = ['performance','patch','partial','sample','disk','system'];
function adjustEncoder(name, direction) {
  if (!direction) return;
  if (name === 'master') setMaster(Number($('master').value) + direction * 2);
  else if (name === 'select') showPage(pageOrder[(pageOrder.indexOf(activePage) + direction + pageOrder.length) % pageOrder.length]);
  else if (name === 'presets') choosePerformance(direction);
  else if (name === 'algorithm') choosePart(direction);
  else if (name === 'root') setRootKey(engine.rootKey + direction);
  else if (name === 'tune') setFineTune(engine.fineTuneCents + direction * 2);
  else if (name === 'velocity') setVelocity(keyVelocity + direction * 2);
  else if (name === 'loop') { engine.loopEnabled = !engine.loopEnabled; $('loopToggle').checked = engine.loopEnabled; }
}
document.querySelectorAll('[data-encoder]').forEach(knob => {
  let lastY = 0;
  let remainder = 0;
  knob.addEventListener('pointerdown', event => {
    event.preventDefault();
    lastY = event.clientY;
    remainder = 0;
    knob.setPointerCapture?.(event.pointerId);
    knob.dataset.active = 'true';
  });
  knob.addEventListener('pointermove', event => {
    if (!knob.hasPointerCapture?.(event.pointerId)) return;
    remainder += lastY - event.clientY;
    lastY = event.clientY;
    const steps = Math.trunc(remainder / 5);
    if (steps) {
      remainder -= steps * 5;
      adjustEncoder(knob.dataset.encoder, steps);
    }
  });
  const finish = event => {
    if (knob.hasPointerCapture?.(event.pointerId)) knob.releasePointerCapture(event.pointerId);
    delete knob.dataset.active;
  };
  knob.addEventListener('pointerup', finish);
  knob.addEventListener('pointercancel', finish);
  knob.addEventListener('keydown', event => {
    if (['ArrowUp','ArrowRight'].includes(event.key)) { event.preventDefault(); adjustEncoder(knob.dataset.encoder, 1); }
    if (['ArrowDown','ArrowLeft'].includes(event.key)) { event.preventDefault(); adjustEncoder(knob.dataset.encoder, -1); }
  });
});
$('octaveDown').addEventListener('click', () => setOctave(octaveShift - 1));
$('octaveUp').addEventListener('click', () => setOctave(octaveShift + 1));
document.querySelectorAll('[data-function]').forEach(button => button.addEventListener('click', async () => {
  const action = button.dataset.function;
  if (pageOrder.includes(action)) showPage(action);
  else if (action === 'root-down') setRootKey(engine.rootKey - 12);
  else if (action === 'root-up') setRootKey(engine.rootKey + 12);
  else if (action === 'tune-reset') setFineTune(0);
  else if (action === 'loop') { engine.loopEnabled = !engine.loopEnabled; $('loopToggle').checked = engine.loopEnabled; }
  else if (action === 'stop') { heldKeys.clear(); engine.stopAll(); updateVoiceCount(); document.querySelectorAll('.key.active').forEach(key => key.classList.remove('active')); }
  else if (action === 'audio') {
    try { await engine.ensureAudio(); setAudioState(true); $('audioButton').textContent = 'AUDIO ENABLED'; }
    catch (error) { setMessage(error.message); }
  }
}));

$('audioButton').addEventListener('click', async () => {
  try { await engine.ensureAudio(); setAudioState(true); $('audioButton').textContent = 'AUDIO ENABLED'; }
  catch (error) { setMessage(error.message); }
});
$('stopButton').addEventListener('click', () => { heldKeys.clear(); engine.stopAll(); updateVoiceCount(); document.querySelectorAll('.key.active').forEach(key => key.classList.remove('active')); });
$('rootKey').addEventListener('input', event => {
  setRootKey(Number(event.target.value));
});
$('fineTune').addEventListener('input', event => {
  setFineTune(Number(event.target.value));
});
$('master').addEventListener('input', event => {
  setMaster(Number(event.target.value));
});
$('loopToggle').addEventListener('change', event => { engine.loopEnabled = event.target.checked; });
document.querySelectorAll('.mode-button').forEach(button => button.addEventListener('click', () => showPage(button.dataset.mode)));
showPage(activePage);
setOctave(0);
setAudioState(false);
setMessage('LOADING ORIGINAL S-760 CD-ROM OBJECT GRAPH');
initializeObjectGraph();

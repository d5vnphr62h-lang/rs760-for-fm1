import { MidiAutoLearner, midiPortLabel } from './s760-midi.js';

const systemPage = document.querySelector('[data-page="system"]');
// Keep the MIDI diagnostics panel readable on the compact 240px display.
systemPage?.querySelector('p')?.remove();
if (systemPage && !document.getElementById('midiPanel')) {
  const panel = document.createElement('section');
  panel.id = 'midiPanel';
  panel.className = 'midi-panel';
  panel.innerHTML = `
    <div class="midi-panel-heading"><strong>FM-1 MIDI AUTO DISCOVERY</strong><span id="midiStatus" data-state="idle">NOT CONNECTED</span></div>
    <div class="midi-grid">
      <label>INPUT DEVICE<select id="midiInput"><option value="">Not connected</option></select></label>
      <label>OUTPUT DEVICE<select id="midiOutput"><option value="">Not connected</option></select></label>
      <label>MIDI CHANNEL<select id="midiChannel"><option value="0">OMNI</option>${Array.from({length:16},(_,i)=>`<option value="${i+1}">CHANNEL ${i+1}</option>`).join('')}</select></label>
      <button type="button" id="midiConnect" class="screen-action primary">CONNECT / SCAN</button>
    </div>
    <div class="midi-learn-summary"><span id="midiProfile">PROFILE: UNKNOWN FIRMWARE</span><span id="midiLearnCount">0 CC CONTROLS LEARNED</span></div>
    <div id="midiLearned" class="midi-learned" aria-live="polite">Move a physical FM-1 control after connecting to discover its MIDI CC.</div>
    <div id="midiLog" class="midi-log" aria-live="polite">MIDI INPUT EVENTS WILL APPEAR HERE</div>
    <p class="midi-note">Raw CC discovery is automatic. Physical control names require a verified firmware profile. The 27-key keyboard remains Note On/Off only.</p>
  `;
  systemPage.append(panel);
}

const byId = id => document.getElementById(id);
const learner = new MidiAutoLearner({
  onSession: detail => window.dispatchEvent(new CustomEvent('s760-midi-session', { detail })),
  onStatus: state => {
    const status = byId('midiStatus');
    if (!status) return;
    const labels = {
      connected: 'FM-1 INPUT CONNECTED',
      available: 'MIDI DEVICE AVAILABLE',
      disconnected: 'DISCONNECTED',
      unsupported: 'WEB MIDI UNSUPPORTED',
      'permission-denied': 'MIDI PERMISSION DENIED',
      error: 'MIDI ACCESS ERROR'
    };
    status.textContent = labels[state.status] || state.status.toUpperCase();
    status.dataset.state = state.status;
    if (state.inputs) populatePorts('midiInput', state.inputs, state.input);
    if (state.outputs) populatePorts('midiOutput', state.outputs, state.output);
    if (state.autoDetected) byId('midiProfile').textContent = 'FM-1 PORT AUTO-DETECTED · FIRMWARE PROFILE UNVERIFIED';
  },
  onMessage: message => {
    const log = byId('midiLog');
    if (!log) return;
    const description = message.type === 'cc'
      ? `CH ${message.channel} · CC ${message.controller} = ${message.value}`
      : message.type === 'noteon' || message.type === 'noteoff'
        ? `CH ${message.channel} · ${message.type.toUpperCase()} NOTE ${message.note} VEL ${message.velocity}`
        : `CH ${message.channel} · ${message.type.toUpperCase()}`;
    log.textContent = description;
    if (message.type === 'cc' && [120, 123].includes(message.controller)) {
      window.dispatchEvent(new CustomEvent('s760-midi-control', { detail: message }));
    }
    if (message.type === 'noteon' || message.type === 'noteoff') {
      window.dispatchEvent(new CustomEvent('s760-midi-note', { detail: message }));
    }
    renderLearned();
  }
});

function populatePorts(id, ports, selected) {
  const select = byId(id);
  if (!select) return;
  const previous = selected?.id || select.value;
  select.replaceChildren();
  const placeholder = document.createElement('option');
  placeholder.value = '';
  placeholder.textContent = 'Select MIDI port';
  select.append(placeholder);
  for (const port of ports) {
    const option = document.createElement('option');
    option.value = port.id;
    option.textContent = midiPortLabel(port);
    select.append(option);
  }
  if (selected?.id) select.value = selected.id;
  else if (ports.some(port => port.id === previous)) select.value = previous;
}

function renderLearned() {
  const controls = learner.getLearnedControls();
  byId('midiLearnCount').textContent = `${controls.length} CC CONTROLS LEARNED`;
  const target = byId('midiLearned');
  if (!controls.length) {
    target.textContent = 'Move a physical FM-1 control after connecting to discover its MIDI CC.';
    return;
  }
  target.replaceChildren();
  for (const control of controls) {
    const row = document.createElement('div');
    row.className = 'midi-learn-row';
    const name = document.createElement('strong');
    name.textContent = control.label;
    const detail = document.createElement('span');
    detail.textContent = `CH ${control.channel} · VALUE ${control.lastValue} · RANGE ${control.minValue}–${control.maxValue} · ${control.count} EVENTS`;
    row.append(name, detail);
    target.append(row);
  }
}

byId('midiConnect')?.addEventListener('click', async () => {
  const result = await learner.connect();
  if (result.status === 'unsupported') {
    byId('midiLog').textContent = 'THIS BROWSER DOES NOT EXPOSE WEB MIDI. TRY CHROME ON ANDROID OR DESKTOP CHROME.';
  }
});
byId('midiInput')?.addEventListener('change', event => learner.selectInput(event.target.value || null));
byId('midiOutput')?.addEventListener('change', event => learner.selectOutput(event.target.value || null));
byId('midiChannel')?.addEventListener('change', event => learner.setChannelFilter(Number(event.target.value)));

window.addEventListener('beforeunload', () => learner.disconnect(), { once: true });
window.s760MidiLearner = learner;

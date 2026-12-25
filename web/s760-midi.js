/**
 * S-760 × FM-1 MIDI discovery and learning.
 *
 * Web MIDI exposes ports and raw MIDI messages, not semantic control labels.
 * This module therefore records verified device/port identity and observed
 * CCs without inventing physical knob names. Firmware-specific semantic maps
 * can be added only after hardware traces establish them.
 */

export function midiPortLabel(port) {
  const name = String(port?.name || 'Unnamed MIDI port').trim();
  const manufacturer = String(port?.manufacturer || '').trim();
  return manufacturer && !name.toLowerCase().includes(manufacturer.toLowerCase())
    ? `${manufacturer} · ${name}`
    : name;
}

export function isLikelyFm1Port(port) {
  const identity = `${port?.manufacturer || ''} ${port?.name || ''}`.toLowerCase();
  return /m[ -]?vave|fm[ -]?1|mvave/.test(identity);
}

export function parseMidiMessage(data) {
  if (data == null || typeof data.length !== 'number') return null;
  const bytes = Array.from(data, Number);
  if (!bytes.length || bytes.some(value => !Number.isInteger(value) || value < 0 || value > 255)) return null;
  const status = bytes[0];

  if (status >= 0xf8) return bytes.length === 1 ? { type: 'realtime', status } : null;
  if (status === 0xf0) {
    if (bytes.length < 2 || bytes[bytes.length - 1] !== 0xf7) return null;
    const payload = bytes.slice(1, -1);
    if (payload.some(value => value > 0x7f)) return null;
    return { type: 'sysex', data: payload };
  }

  if (status >= 0x80 && status <= 0xef) {
    const command = status & 0xf0;
    const channel = (status & 0x0f) + 1;
    const expected = command === 0xc0 || command === 0xd0 ? 2 : 3;
    if (bytes.length !== expected || bytes.slice(1).some(value => value > 0x7f)) return null;
    const data1 = bytes[1];
    const data2 = expected === 3 ? bytes[2] : undefined;

    switch (command) {
      case 0x80: return { type: 'noteoff', channel, note: data1, velocity: data2 };
      case 0x90: return data2 === 0
        ? { type: 'noteoff', channel, note: data1, velocity: 0 }
        : { type: 'noteon', channel, note: data1, velocity: data2 };
      case 0xa0: return { type: 'polyaftertouch', channel, note: data1, pressure: data2 };
      case 0xb0: return { type: 'cc', channel, controller: data1, value: data2 };
      case 0xc0: return { type: 'program', channel, program: data1 };
      case 0xd0: return { type: 'channelpressure', channel, pressure: data1 };
      case 0xe0: return { type: 'pitchbend', channel, value: (data2 << 7) | data1 };
      default: return null;
    }
  }

  if ([0xf1, 0xf2, 0xf3, 0xf6].includes(status)) {
    const expected = status === 0xf2 ? 3 : (status === 0xf1 || status === 0xf3 ? 2 : 1);
    if (bytes.length !== expected || bytes.slice(1).some(value => value > 0x7f)) return null;
    return { type: 'system', status, data: bytes.slice(1) };
  }
  return null;
}

export class MidiAutoLearner {
  constructor({ navigatorRef = globalThis.navigator, onStatus = () => {}, onMessage = () => {}, onSession = () => {} } = {}) {
    this.navigatorRef = navigatorRef;
    this.onStatus = onStatus;
    this.onMessage = onMessage;
    this.access = null;
    this.input = null;
    this.output = null;
    this.channelFilter = 0; // 0 = Omni; otherwise MIDI channel 1..16
    this.ccInventory = new Map();
    this.midiSessionEpoch = 0;
    this.onSession = onSession;
    this.boundStateChange = () => this.refreshPorts();
    this.boundMidiMessage = event => this.handleMessage(event);
    this.inputs = [];
    this.outputs = [];
    this.status = 'disconnected';
  }

  async connect() {
    const request = this.navigatorRef?.requestMIDIAccess;
    if (typeof request !== 'function') {
      this.status = 'unsupported';
      this.onStatus({ status: this.status, message: 'WEB MIDI NOT SUPPORTED IN THIS BROWSER' });
      return { status: this.status, inputs: [], outputs: [] };
    }
    try {
      this.access = await request.call(this.navigatorRef);
      this.access.addEventListener?.('statechange', this.boundStateChange);
      if (!this.access.addEventListener) this.access.onstatechange = this.boundStateChange;
      this.refreshPorts();
      return { status: this.status, inputs: this.inputs, outputs: this.outputs };
    } catch (error) {
      this.status = error?.name === 'SecurityError' || error?.name === 'NotAllowedError'
        ? 'permission-denied' : 'error';
      this.onStatus({ status: this.status, message: error?.message || 'MIDI ACCESS FAILED' });
      return { status: this.status, inputs: [], outputs: [], error };
    }
  }

  refreshPorts() {
    if (!this.access) return;
    this.inputs = Array.from(this.access.inputs?.values?.() || []).filter(port => port.state !== 'disconnected');
    this.outputs = Array.from(this.access.outputs?.values?.() || []);
    const matchingInputs = this.inputs.filter(isLikelyFm1Port);
    const matchingOutputs = this.outputs.filter(isLikelyFm1Port);

    if (this.input && !this.inputs.some(port => port.id === this.input.id)) this.selectInput(null);
    if (this.output && !this.outputs.some(port => port.id === this.output.id)) this.selectOutput(null);

    if (!this.input && matchingInputs.length === 1) this.selectInput(matchingInputs[0]);
    if (!this.output && matchingOutputs.length === 1) this.selectOutput(matchingOutputs[0]);

    this.status = this.input ? 'connected' : (this.inputs.length ? 'available' : 'disconnected');
    this.onStatus({
      status: this.status,
      inputs: this.inputs,
      outputs: this.outputs,
      input: this.input,
      output: this.output,
      autoDetected: matchingInputs.length === 1
    });
  }

  selectInput(portOrId) {
    if (this.input) {
      this.input.removeEventListener?.('midimessage', this.boundMidiMessage);
      if (!this.input.removeEventListener) this.input.onmidimessage = null;
    }
    this.startSession();
    const id = typeof portOrId === 'string' ? portOrId : portOrId?.id;
    this.input = id ? this.inputs.find(port => port.id === id) || null : null;
    if (this.input) {
      if (this.input.addEventListener) this.input.addEventListener('midimessage', this.boundMidiMessage);
      else this.input.onmidimessage = this.boundMidiMessage;
      this.input.open?.();
    }
    this.status = this.input ? 'connected' : (this.inputs.length ? 'available' : 'disconnected');
    this.onStatus({ status: this.status, input: this.input, output: this.output, inputs: this.inputs, outputs: this.outputs });
    return this.input;
  }

  selectOutput(portOrId) {
    const id = typeof portOrId === 'string' ? portOrId : portOrId?.id;
    this.output = id ? this.outputs.find(port => port.id === id) || null : null;
    this.output?.open?.();
    this.onStatus({ status: this.status, input: this.input, output: this.output, inputs: this.inputs, outputs: this.outputs });
    return this.output;
  }

  setChannelFilter(channel) {
    const value = Number(channel);
    if (!Number.isInteger(value) || value < 0 || value > 16) throw new RangeError('MIDI channel must be Omni (0) or 1–16');
    if (value !== this.channelFilter) this.startSession();
    this.channelFilter = value;
  }

  handleMessage(event) {
    const message = parseMidiMessage(event?.data);
    if (!message) return;
    if (this.channelFilter !== 0 && message.channel !== this.channelFilter) return;
    if (message.type === 'cc') {
      const key = `${message.channel}:${message.controller}`;
      const previous = this.ccInventory.get(key);
      this.ccInventory.set(key, {
        channel: message.channel,
        controller: message.controller,
        label: `CC ${message.controller}`,
        lastValue: message.value,
        minValue: previous ? Math.min(previous.minValue, message.value) : message.value,
        maxValue: previous ? Math.max(previous.maxValue, message.value) : message.value,
        count: (previous?.count || 0) + 1
      });
    }
    this.onMessage({
      ...message, timestamp: Number(event?.timeStamp) || 0, port: this.input,
      portId: this.input?.id ?? '', midiSessionEpoch: this.midiSessionEpoch,
    });
  }

  /** Every attach, detach or filter change is a new identity, also for the same port id. */
  startSession() {
    this.midiSessionEpoch++;
    this.onSession({ midiSessionEpoch: this.midiSessionEpoch });
  }

  getLearnedControls() {
    return Array.from(this.ccInventory.values()).sort((a, b) =>
      a.channel - b.channel || a.controller - b.controller);
  }

  sendCC(controller, value, channel = this.channelFilter || 1) {
    if (!this.output) return false;
    if (![controller, value, channel].every(Number.isInteger) ||
        controller < 0 || controller > 127 || value < 0 || value > 127 || channel < 1 || channel > 16) {
      throw new RangeError('Invalid MIDI CC, value, or channel');
    }
    this.output.send([0xb0 | (channel - 1), controller, value]);
    return true;
  }

  disconnect() {
    this.selectInput(null);
    this.access?.removeEventListener?.('statechange', this.boundStateChange);
    if (this.access && !this.access.removeEventListener) this.access.onstatechange = null;
    this.access = null;
    this.inputs = [];
    this.outputs = [];
    this.output = null;
    this.status = 'disconnected';
    this.onStatus({ status: this.status, inputs: [], outputs: [] });
  }
}

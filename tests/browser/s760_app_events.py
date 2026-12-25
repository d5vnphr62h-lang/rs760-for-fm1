#!/usr/bin/env python3
"""Browser integration tests: the real web/index.html and web/app.js in Chrome.

Faked: Web MIDI access. Instrumented: AudioBufferSourceNode start/stop and a gate
in front of decodeAudioData. Samples are generated test tones, not CD-ROM data.
Usage: python3 tests/browser/s760_app_events.py [web-directory]
"""
import functools, http.server, io, shutil, struct, sys, threading, wave, zipfile
from pathlib import Path
from playwright.sync_api import sync_playwright

WEB = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'web').resolve()

class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args): pass

server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=str(WEB)))
threading.Thread(target=server.serve_forever, daemon=True).start()
URL = f'http://127.0.0.1:{server.server_address[1]}/index.html'

def tone():
    out = io.BytesIO()
    with wave.open(out, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
        w.writeframes(struct.pack('<h', 1000) * 22050 * 30)  # long, so nothing ends by itself
    return out.getvalue()

FAKE = """
const port = id => ({ id, name: 'FM-1 ' + id, state: 'connected',
  addEventListener(_, h) { this.h = h; }, removeEventListener() { this.h = null; }, open() {} });
window.makePort = port;
window.inputs = new Map([['p', port('p')]]);
window.access = { inputs, outputs: new Map(), addEventListener(_, h) { this.s = h; }, removeEventListener() {} };
navigator.requestMIDIAccess = async () => access;
window.started = 0; window.stopped = 0; window.gate = null; window.decodes = 0;
const node = AudioBufferSourceNode.prototype, start = node.start, stop = node.stop;
node.start = function (...a) { started++; return start.apply(this, a); };
node.stop = function (...a) { stopped++; return stop.apply(this, a); };
const base = BaseAudioContext.prototype, decode = base.decodeAudioData;
base.decodeAudioData = async function (...a) { decodes++; if (window.gate) await window.gate; return decode.apply(this, a); };
window.hold = () => { window.gate = new Promise(r => { window.open_ = r; }); };
"""
NAME = """async () => {
  const m = await import('./s760-object-graph.js'), g = await m.loadS760ObjectGraph();
  const p = g.volumes[0].performances[0] ?? 0;
  const r = m.resolveSampleForNote(g, { volumeIndex: 0, performanceIndex: p, part: g.performances[p].parts[0][0] }, 60);
  return m.sampleWavFilename(r.sample, r.sampleIndex);
}"""

class App:
    def __init__(self, browser, as_zip=False):
        self.page = browser.new_page()
        self.errors = []
        self.page.on('pageerror', lambda e: self.errors.append(str(e)))
        self.page.add_init_script(FAKE)
        self.page.goto(URL)
        self.page.wait_for_function("document.querySelector('#graphStatus').textContent.includes('VALIDATED')")
        name, data, mime = self.page.evaluate(NAME), tone(), 'audio/wav'
        if as_zip:
            out = io.BytesIO()
            with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z: z.writestr(name, data)
            name, data, mime = 'bank.zip', out.getvalue(), 'application/zip'
        self.page.set_input_files('#wavBank', {'name': name, 'mimeType': mime, 'buffer': data})
        self.page.wait_for_function("document.querySelector('#footerStatus').textContent.includes('READY')")
        self.js("document.querySelector('[data-mode=system]').click(); document.querySelector('#midiConnect').click()")
        self.page.wait_for_function("inputs.get('p').h !== null && inputs.get('p').h !== undefined")
        self.js("document.querySelector('[data-mode=performance]').click()")

    def js(self, code): return self.page.evaluate(code)
    def settle(self): self.page.wait_for_timeout(350)
    def held(self):
        self.settle()
        return self.js('started - stopped')
    def midi(self, status, note=60, port='p'):
        self.js(f"inputs.get('{port}')?.h?.({{ data: [{status}, {note}, 100] }})")
        self.settle()
    def key_down(self):
        self.page.locator('.key[data-note="60"]').hover()
        self.page.mouse.down()
        self.settle()
    def key_up(self):
        self.page.mouse.up()
        self.settle()
    def shown(self): return self.js("document.querySelector('#voiceCount').textContent.trim()")
    def stop(self):
        self.js("document.querySelector('#stopButton').click()"); self.settle()
    def unplug(self):
        self.js("inputs.clear(); access.s()"); self.settle()
    def release_decode(self):
        self.js("open_(); window.gate = null"); self.settle()

def expect(actual, wanted, what):
    assert actual == wanted, f'{what}: expected {wanted}, got {actual}'

def key_press(a):
    a.key_down(); expect(a.held(), 1, 'key down'); a.key_up(); expect(a.held(), 0, 'key up')
def midi_note(a):
    a.midi(0x90); expect(a.held(), 1, 'note on'); a.midi(0x80); expect(a.held(), 0, 'note off'); expect(a.shown(), '00 / 04', 'voice counter')
def key_release_keeps_midi(a):
    a.midi(0x90); a.key_down(); expect(a.held(), 2, 'both'); a.key_up(); expect(a.held(), 1, 'MIDI voice stays')
def midi_off_keeps_key(a):
    a.key_down(); a.midi(0x90); a.midi(0x80); expect(a.held(), 1, 'key voice stays'); a.key_up(); expect(a.held(), 0, 'all off')
def stop_button(a):
    a.midi(0x90); a.key_down(); a.stop(); expect(a.held(), 0, 'after STOP'); a.key_up(); a.midi(0x90); expect(a.held(), 1, 'note after STOP')
def unplug(a):
    a.midi(0x90); a.key_down(); a.unplug(); expect(a.held(), 1, 'only the key voice stays'); a.key_up(); expect(a.held(), 0, 'all off')
def channel_filter(a):
    a.midi(0x90); a.js("const s = document.querySelector('#midiChannel'); s.value = '2'; s.dispatchEvent(new Event('change'))")
    expect(a.held(), 0, 'after filter change')
def input_switch(a):
    a.midi(0x90); a.js("inputs.set('q', makePort('q')); access.s()")
    a.js("const s = document.querySelector('#midiInput'); s.value = 'q'; s.dispatchEvent(new Event('change'))")
    expect(a.held(), 0, 'after input switch')
def pending(interrupt, by_key=False):
    def run(a):
        a.js('hold()')
        a.key_down() if by_key else a.midi(0x90)
        expect(a.js('decodes'), 1, 'decode is pending')
        interrupt(a)
        a.release_decode()
        expect(a.js('started'), 0, 'cancelled note must never start')
    return run
def zip_bank(a):
    a.midi(0x90); expect(a.held(), 1, 'deflated ZIP entry plays'); a.midi(0x80); expect(a.held(), 0, 'note off')

def cc(number):
    def run(a):
        a.midi(0x90); a.midi(0x91); a.key_down(); expect(a.held(), 3, 'three voices')
        a.midi(0xB0, number); expect(a.held(), 2, 'only channel 1 ends'); expect(a.shown(), '02 / 04', 'voice counter')
        a.midi(0xB1, number); expect(a.held(), 1, 'key voice stays')
        a.key_up(); expect(a.held(), 0, 'all off')
    return run

SCENARIOS = [
    ('B01 screen key press and release', key_press),
    ('B02 MIDI Note On and Off', midi_note),
    ('B03 key release leaves the MIDI voice', key_release_keeps_midi),
    ('B04 MIDI Note Off leaves the key voice', midi_off_keeps_key),
    ('B05 STOP releases all and new notes work', stop_button),
    ('B06 unplug releases MIDI voices only', unplug),
    ('B07 channel filter change releases', channel_filter),
    ('B08 input switch releases', input_switch),
    ('B09 MIDI Note Off during decode', pending(lambda a: a.midi(0x80))),
    ('B10 key release during decode', pending(lambda a: a.key_up(), by_key=True)),
    ('B11 STOP during decode', pending(lambda a: a.stop())),
    ('B12 unplug during decode', pending(lambda a: a.unplug())),
    ('B13 deflated ZIP import and playback', zip_bank),
    ('B14 CC120 ends only its MIDI channel', cc(120)),
    ('B15 CC123 ends only its MIDI channel', cc(123)),
    ('B16 CC120 during decode', pending(lambda a: a.midi(0xB0, 120))),
    ('B17 CC123 during decode', pending(lambda a: a.midi(0xB0, 123))),
]

failed = 0
with sync_playwright() as p:
    chrome = shutil.which('google-chrome')
    browser = p.chromium.launch(executable_path=chrome, args=['--autoplay-policy=no-user-gesture-required'])
    for title, scenario in SCENARIOS:
        app = None
        try:
            app = App(browser, as_zip=scenario is zip_bank)
            scenario(app)
            expect(app.errors, [], 'page errors')
            print('PASS', title, flush=True)
        except Exception as error:
            failed += 1
            print('FAIL', title, '-', str(error).splitlines()[0], flush=True)
        finally:
            if app: app.page.close()
    browser.close()
server.shutdown()
print(f'{len(SCENARIOS) - failed}/{len(SCENARIOS)} passed')
sys.exit(1 if failed else 0)

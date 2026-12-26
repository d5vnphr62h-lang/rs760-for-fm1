"""Loads the real page: imports WAVs and plays keys in headless Chromium."""
import functools, math, struct, tempfile, threading, wave
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
from playwright.sync_api import sync_playwright

WEB = Path(__file__).resolve().parents[2] / 'web'
TMP = Path(tempfile.mkdtemp())

def write_wav(name):
    path = TMP / name
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(44100)
        w.writeframes(b''.join(struct.pack('<h', int(9000 * math.sin(i / 15))) for i in range(44100)))
    return str(path)

class Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *args): pass

server = ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=str(WEB)))
threading.Thread(target=server.serve_forever, daemon=True).start()
try:
    with sync_playwright() as p:
        browser = p.chromium.launch()
        page = browser.new_page(viewport={'width': 844, 'height': 390})
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.add_init_script("""
          window.__starts = 0;
          const start = AudioBufferSourceNode.prototype.start;
          AudioBufferSourceNode.prototype.start = function (...a) { window.__starts++; return start.apply(this, a); };
          const decode = BaseAudioContext.prototype.decodeAudioData;
          BaseAudioContext.prototype.decodeAudioData = function (...a) {
            return new Promise(r => setTimeout(r, 300)).then(() => decode.apply(this, a));
          };
        """)
        page.goto(f'http://127.0.0.1:{server.server_port}/index.html')
        page.wait_for_function("document.querySelector('#mainMessage').textContent.startsWith('SELECT A PART')")
        message = lambda: page.locator('#mainMessage').text_content()
        def key(note, kind):
            page.locator(f'.key[data-note="{note}"]').dispatch_event(kind, {'pointerId': 1})
        def tap(note, hold=60):
            key(note, 'pointerdown'); page.wait_for_timeout(hold); key(note, 'pointerup')

        # A key with an assigned but missing sample names the file to import.
        for note in range(60, 87):
            tap(note)
            if message().startswith('WAV REQUIRED · '):
                break
        assert message().startswith('WAV REQUIRED · '), message()
        wanted, mapped_note = message()[len('WAV REQUIRED · '):], note

        # Released while decoding: no voice may start afterwards.
        page.set_input_files('#wavFile', write_wav(wanted))
        page.wait_for_function("document.querySelector('#mainMessage').textContent.includes('MAPPED')")
        tap(mapped_note, hold=50)
        page.wait_for_timeout(800)
        assert page.evaluate('__starts') == 0, 'released key still started a voice'
        tap(mapped_note, hold=600)
        assert page.evaluate('__starts') == 1

        # An unmatched single WAV plays on every key.
        page.set_input_files('#wavFile', write_wav('own sound.wav'))
        page.wait_for_function("document.querySelector('#mainMessage').textContent.startsWith('SINGLE WAV READY')")
        before = page.evaluate('__starts')
        for note in range(60, 87):
            tap(note)
        assert page.evaluate('__starts') - before == 27

        # Selecting a different Volume must leave single-WAV audition and restore graph routing.
        page.locator('.mode-button[data-mode="disk"]').click()
        volume = page.locator('#volumeSelect')
        if volume.locator('option').count() > 1:
            volume.select_option(index=1)
            page.wait_for_timeout(100)
            graph_message = ''
            for graph_note in range(60, 87):
                tap(graph_note)
                partial_state = page.locator('#partialMessage').text_content()
                if partial_state != 'SINGLE WAV AUDITION':
                    graph_message = partial_state
                    break
            assert graph_message, 'Volume selection did not leave single-WAV audition mode'

        assert not errors, errors
        browser.close()
finally:
    server.shutdown()
print('S-760 WAV import and keys browser test passed')

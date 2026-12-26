"""Verify the mobile orientation gate and interactive FM-1 surface."""
import functools
import threading
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
from playwright.sync_api import sync_playwright

WEB = Path(__file__).resolve().parents[2] / "web"

class Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

server = ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=str(WEB)))
threading.Thread(target=server.serve_forever, daemon=True).start()

try:
    with sync_playwright() as p:
        browser = p.chromium.launch()
        page = browser.new_page(viewport={"width": 390, "height": 844}, device_scale_factor=3, is_mobile=True)
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))

        for width, height in [(390, 844), (844, 390), (375, 667), (667, 375), (430, 932), (932, 430)]:
            page.set_viewport_size({"width": width, "height": height})
            page.goto(f"http://127.0.0.1:{server.server_port}/index.html")
            page.wait_for_timeout(80)
            page.wait_for_function("document.querySelector('#stage').style.transform.includes('scale(') && document.querySelector('#viewport').dataset.scale", timeout=5000)
            rect = page.locator("#stage").evaluate("""el => {
              const r = el.getBoundingClientRect();
              return {left:r.left, top:r.top, right:r.right, bottom:r.bottom,
                      width:r.width, height:r.height,
                      centerX:r.left+r.width/2, centerY:r.top+r.height/2,
                      transform:getComputedStyle(el).transform};
            }""")
            if height > width:
                expected_width = min(width, height * 675 / 1200)
                expected_height = min(height, width * 1200 / 675)
            else:
                expected_width = min(width, height * 1200 / 675)
                expected_height = min(height, width * 675 / 1200)
            assert abs(rect["centerX"] - width / 2) <= 1, (width, height, rect)
            assert abs(rect["centerY"] - height / 2) <= 1, (width, height, rect)
            assert page.locator("#viewport").evaluate("el => getComputedStyle(el).position") == "fixed"
            assert abs(rect["width"] - expected_width) <= 2, (width, height, rect)
            assert abs(rect["height"] - expected_height) <= 2, (width, height, rect)
            assert page.locator(".fm1-chassis").is_visible()
            assert page.locator("#keyboard .key").count() == 27
            print(f"PASS {width}x{height}: rotated/scaled chassis {rect['width']:.1f}x{rect['height']:.1f}, centered")


        page.set_viewport_size({"width": 844, "height": 390})
        page.goto(f"http://127.0.0.1:{server.server_port}/index.html")
        page.wait_for_timeout(100)
        assert page.locator("[data-encoder='master']").is_visible()
        assert page.locator(".function-plate button").count() == 12
        master = page.locator("[data-encoder='master']")
        box = master.bounding_box()
        page.mouse.move(box["x"] + box["width"] / 2, box["y"] + box["height"] / 2)
        page.mouse.down()
        page.mouse.move(box["x"] + box["width"] / 2, box["y"] + box["height"] / 2 - 30, steps=4)
        page.mouse.up()
        assert int(page.locator("#master").input_value()) > 80, "master encoder drag must increase master gain"
        for name in ['select','presets','algorithm','root','tune','velocity','loop']:
            control = page.locator(f"[data-encoder='{name}']")
            box = control.bounding_box()
            page.mouse.move(box['x'] + box['width']/2, box['y'] + box['height']/2)
            page.mouse.down()
            page.mouse.move(box['x'] + box['width']/2, box['y'] + box['height']/2 - 12, steps=3)
            page.mouse.up()
        plate = page.locator('.function-plate')
        assert plate.evaluate("el => getComputedStyle(el).display") == 'grid'
        assert plate.evaluate("el => getComputedStyle(el).gridTemplateColumns.split(' ').length") == 6
        page.locator("[data-function='edit']").click()
        assert page.locator("[data-page='patch']").evaluate("el => el.classList.contains('active')")
        page.locator("#octaveUp").click()
        assert page.locator("#octaveValue").inner_text() == "+1"
        assert not errors, errors
        browser.close()
finally:
    server.shutdown()

print("S-760 responsive layout and control-surface browser test passed")

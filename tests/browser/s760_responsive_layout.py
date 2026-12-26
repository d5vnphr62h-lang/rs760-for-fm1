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
        page.goto(f"http://127.0.0.1:{server.server_port}/index.html")
        page.wait_for_function("document.querySelector('#stage') && document.querySelector('#viewport')")

        for width, height in [(390, 844), (844, 390), (375, 667), (667, 375), (430, 932), (932, 430)]:
            page.set_viewport_size({"width": width, "height": height})
            page.wait_for_timeout(100)
            if height > width:
                assert page.locator("#viewport").evaluate("el => el.classList.contains('portrait-mode')")
                assert not page.locator("#stage").is_visible()
                assert page.locator("#rotate-banner").is_visible()
                print(f"PASS {width}x{height}: portrait gate shown; miniature chassis hidden")
                continue

            page.wait_for_function("document.querySelector('#stage').style.transform.includes('scale(')")
            rect = page.locator("#stage").evaluate("""el => {
              const r = el.getBoundingClientRect();
              return {left:r.left, top:r.top, right:r.right, bottom:r.bottom,
                      width:r.width, height:r.height,
                      centerX:r.left+r.width/2, centerY:r.top+r.height/2,
                      position:getComputedStyle(el).position};
            }""")
            assert rect["position"] == "fixed", (width, height, rect)
            assert rect["left"] >= -1 and rect["top"] >= -1, (width, height, rect)
            assert rect["right"] <= width + 1 and rect["bottom"] <= height + 1, (width, height, rect)
            assert abs(rect["centerX"] - width / 2) <= 1, (width, height, rect)
            assert abs(rect["centerY"] - height / 2) <= 1, (width, height, rect)
            assert abs(rect["width"] / rect["height"] - 1200 / 675) < 0.01, (width, height, rect)
            assert page.locator(".fm1-chassis").is_visible()
            assert page.locator("#keyboard .key").count() == 27
            print(f"PASS {width}x{height}: full chassis {rect['width']:.1f}x{rect['height']:.1f}, centered")

        page.set_viewport_size({"width": 844, "height": 390})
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
        page.locator("[data-function='disk']").click()
        assert page.locator("[data-page='disk']").evaluate("el => el.classList.contains('active')")
        page.locator("#octaveUp").click()
        assert page.locator("#octaveValue").inner_text() == "+1"
        assert not errors, errors
        browser.close()
finally:
    server.shutdown()

print("S-760 responsive layout and control-surface browser test passed")

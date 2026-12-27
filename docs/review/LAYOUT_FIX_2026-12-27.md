# S-760 webplayer: layout- en knobfix (2026-12-27)

Branch: `fix/s760-fm1-layout-2026-12-26` (gebaseerd op `work/s760-virtual-instrument-alpha-0.1` @ db9f0b0). Niet gemerged, geen `main`-wijziging.

## Gemeld door gebruiker
1. Vaste layout (1200x675) is onaanvaardbaar en lijkt niet op een echte FM-1.
2. Knoppen op de virtuele FM-1 doen niets.
3. Staand: niets zichtbaar.
4. Liggend: chassis afgesneden rechtsonder; in-/uitzoomen centreert niet.

## Oorzaken (gelezen in broncode)
- `#viewport` was een CSS-grid met `place-items:center` rond een vaste `#stage` van 1200x675. Op een telefoon is het grid smaller dan het item; het item start links en loopt rechts over. `fitStage()` schaalde daarna om het midden en telde visualViewport-offsets op, waardoor het chassis rechtsonder belandde.
- Staand toonde alleen een "ROTATE TO LANDSCAPE"-banner.
- Knoppen waren `<div class="knob-cap"><i></i></div>` zonder enige event handler. De F1-F12-plaat bestaat niet op een echte FM-1.
- De bestaande test `s760_fm1_surface.test.mjs` controleerde alleen strings uit de foute code (1200x675, formule-strings). CI was dus groen terwijl de pagina kapot was. Dit was een testgat, geen bewijs van correct gedrag.

## Wijzigingen
- Paneel is nu 880x420 met FM-1-geometrie: 4 encoders links (MASTER, PERF, BANK, PART), OCT-/OCT+, scherm in bezel, 4 encoders rechts (ROOT, TUNE, LOOP, PAGE), 3x3 knoppen, 27 toetsen onderaan.
- `web/s760-stage-fit.js` (nieuw, puur): expliciete translate+scale met origin 0 0; staand wordt het hele paneel 90 graden gedraaid zodat het het scherm vult. Geen grid-centrering meer.
- `web/s760-knobs.js` (nieuw): encoders sturen de bestaande DOM-controls aan (slepen, wiel, pijltoetsen).
- `web/app.js`: nieuwe fit, octaafverschuiving (keyBase 24..96, `stopAll()` bij wissel).
- Tests: `tests/s760_fm1_surface.test.mjs` herschreven naar gedrag (fit voor 5 liggende en 3 staande viewports: volledig zichtbaar + gecentreerd; elke encoder heeft een actie; acties wijzigen echte controls en klemmen).

## Bewijs
- `npm run test:web`: 29/29 geslaagd.
- Playwright/Chromium, echte render: 844x390, 667x375, 932x430, 390x844, 768x1024, 1280x800. Chassis volledig binnen viewport, gecentreerd, `scrollWidth == innerWidth`, geen pageerrors.
- Interactie op 844x390: slepen aan MASTER wijzigt waarde; PAGE/SAMPLE-knop wisselt pagina; OCT+ verschuift toetsen (C5 - D7).
- Screenshots: `docs/review/shots/`.

## Niet gedaan / open
- Live site verandert pas na merge naar `work/s760-virtual-instrument-alpha-0.1` en een run van workflow `deploy-s760-alpha.yml` (workflow_dispatch). Dat kan ik niet uitvoeren.
- Niet getest op een fysiek toestel of in Safari/iOS; alleen Chromium.
- Geluid via Web Audio niet beluisterd in deze omgeving.
- Geen vergelijking met echte FM-1-foto's of -maten; geometrie is een benadering uit eerder geaccepteerd paneel.


## Follow-up viewport correction (2026-12-27)

The iPhone Chrome screenshot supplied after the original layout work showed the chassis positioned partly outside the visible landscape viewport. The original implementation used `viewport.clientWidth/clientHeight` and only subscribed to `visualViewport.resize`; it did not use the visual viewport's dimensions or offsets.

The follow-up changes:
- `fitStage()` now uses `visualViewport.width/height` when available, falling back to the viewport element dimensions.
- The visual viewport's `offsetLeft/offsetTop` are included in the stage origin.
- Safe-area padding is subtracted from the available dimensions and added to the origin.
- Refit is scheduled on window resize, orientation change, visual viewport resize and visual viewport scroll, plus screen orientation changes.
- Refit events are coalesced through one `requestAnimationFrame`.

New tests cover non-zero viewport origins and mobile viewport event wiring. The first two CI attempts exposed brittle test expectations (floating-point exactness and a malformed regex); these were corrected. The final web-host workflow run #297 is green on exact commit `abcff2ea8279fc9d92d5fc6ae7367e1863d66f07`: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/52099806628

**Evidence boundary:** CI verifies the pure fit calculation, source wiring and existing host suites. It does not prove the actual iPhone Chrome/Safari visual viewport behavior. A physical-device check in both browsers and orientations remains required before replacing the published version.


## Claude rebuild of the fit (2026-12-27, after Chrome-vs-Safari report)

User report: Chrome (iPhone and Android) still wrong after the visualViewport rework; Safari fine; same URL.

Change (commit follows this note): position is pure CSS, JS only sets scale.
- `index.html`: `#viewport > #safe > #stage`. `#safe` is the safe-area box (`env(safe-area-inset-*)` as top/right/bottom/left).
- `styles.css`: `#stage{left:50%;top:50%;transform:translate(-50%,-50%)}`, transform-origin centre. `#viewport` uses `100dvw/100dvh` under `@supports`, `100%` otherwise. `text-size-adjust:100%`. `overscroll-behavior:none`.
- `s760-stage-fit.js`: returns `{scale, portrait, transform}` only. No origin parameters.
- `app.js`: `fitStage()` measures `#safe.getBoundingClientRect()`; `ResizeObserver` on `#safe`, window `resize`/`orientationchange` as fallback. No `visualViewport`, no `offsetLeft/offsetTop`.
- Tests: surface test now asserts CSS centring, absence of visualViewport/offset use, fit for 6 landscape and 4 portrait sizes, degenerate sizes.

Evidence: `npm run test:web` 30/30. Chromium mobile emulation (is_mobile, touch, DPR 2.6 and 3): chassis centre equals `#safe` centre (dx, dy under 1.5 px), fully inside, no horizontal scroll, for 844x390, 915x412, 667x375, 390x844, 412x915, plus a live resize sequence that imitates a collapsing toolbar (844x390 to 844x340 and back, rotation, 320x200, 2000x1000). No page errors.

Not shown: WebKit and Firefox are not installed in this sandbox, and no physical iPhone/Android Chrome run was possible. The root cause in real Chrome is therefore a hypothesis (offset double-counting / differing viewport reports). The new design removes every input that could differ between Chrome and Safari except the container size, which both report correctly. If Chrome still fails, send a screenshot plus the Chrome version; then the next step is a debug overlay (`?debug`) that prints `#safe` size, `innerWidth/Height`, `visualViewport` size and `devicePixelRatio` on screen.

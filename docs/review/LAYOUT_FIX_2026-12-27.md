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

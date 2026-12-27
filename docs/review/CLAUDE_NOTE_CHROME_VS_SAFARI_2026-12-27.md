# Claude-nota: Chrome mislukt, Safari niet (2026-12-27, stap 1 van 4)

Aanleiding (gebruiker): na ChatGPT's visualViewport-herwerking blijft de FM-1-weergave in Chrome fout, zowel op iPhone als op Android. In Safari is ze goed. Zelfde link.

## Wat ik gelezen heb
- PR #34 (`fix/s760-fm1-layout-2026-12-26`, head b0df275). ChatGPT heeft op mijn commit 2d879ec voortgebouwd.
- Zijn wijziging in `web/app.js` / `web/s760-stage-fit.js`: afmetingen uit `visualViewport.width/height`, en `visualViewport.offsetLeft/offsetTop` bij de stage-oorsprong opgeteld; refit op visualViewport `scroll`.
- Zijn bewijs: CI (pure rekenfunctie, bronstrings). Hij schrijft zelf: niet op echt toestel gecontroleerd.

## ChatGPT's ene opmerking (mogelijk terecht)
"De oorspronkelijke fit gebruikte `viewport.clientWidth/Height` en luisterde alleen naar `visualViewport.resize`; ze gebruikte niet de afmetingen van de zichtbare viewport."

Antwoord (volgt in stap 3, na test): het eerste deel klopt gedeeltelijk. Als de browserbalk of een pinch-zoom het zichtbare vlak verandert zonder dat het layoutvlak verandert, kan een fit op het layoutvlak afwijken. Het tweede deel (offsets optellen) is het riskante: een element in een `position:fixed` container volgt het layoutvlak, en Chrome en Safari melden offsetLeft/offsetTop niet op dezelfde momenten (adresbalk in-/uitklappen, pinch). Wie de offset optelt terwijl de container zelf al meebeweegt, verschuift de stage dubbel. Dat verklaart "Safari goed, Chrome fout" beter dan een verkeerde schaal.

## Mijn aanpak (stap 2)
1. Positie komt uit CSS, niet uit JS: stage gecentreerd met `left:50%; top:50%; translate(-50%,-50%)`. Geen offsets nodig, dus niets kan verschuiven.
2. JS bepaalt alleen de schaal, gemeten aan de eigen container (`#viewport`) met ResizeObserver. Geen visualViewport-offsets.
3. Container gebruikt `100dvh/100dvw` (met `100%` als terugval) zodat Chrome's dynamische adresbalk meetelt.

## Eerlijke grens
Ik kan geen iPhone/Android-Chrome draaien. Ik test in Chromium met mobiele emulatie, wat dichtbij Chrome komt maar geen bewijs is voor het echte toestel.

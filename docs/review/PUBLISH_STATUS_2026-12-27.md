# Publicatiestatus FM-1 layoutfix (2026-12-27, stap 4)

Toestemming van de eigenaar om te publiceren: gegeven 2026-12-27 ~17:00.

## Gedaan
- Alpha-branch `work/s760-virtual-instrument-alpha-0.1` fast-forward gezet van db9f0b0 naar 2d92afb (de layoutfix; PR #34-inhoud). Geen merge-commit, geen `main`-wijziging. CI op 2d92afb: web-and-pcm-host success, package-preview success.
- Workflow `deploy-s760-alpha.yml` met `workflow_dispatch` gestart op alpha: runs 52133969837 (per ongeluk vóór de fast-forward, oude code) en 52134035159 (nieuwe code).

## Resultaat: beide runs mislukt, geen publicatie
Annotatie van de job: `Branch "work/s760-virtual-instrument-alpha-0.1" is not allowed to deploy to github-pages due to environment protection rules.`
De job faalt voordat er een stap draait. De code is niet de oorzaak. De eerdere geslaagde runs (51878655588, 51879941080) draaiden vanaf ref `main`. De huidige `main` bevat het deploy-workflowbestand niet meer.
De live pagina is dus ongewijzigd (oude versie).

## Twee wegen om te publiceren
A. Eigenaar: GitHub, Settings, Environments, `github-pages`, Deployment branches, voeg `work/s760-virtual-instrument-alpha-0.1` toe. Daarna start Claude de workflow opnieuw. Raakt `main` niet.
B. `deploy-s760-alpha.yml` als nieuw bestand op `main` zetten (checkt alpha uit, publiceert `./web`) en vanaf `main` starten. Dit is een wijziging op `main`; alleen op uitdrukkelijk verzoek van de eigenaar.

Claude kan environment-instellingen niet wijzigen (API geblokkeerd).


## Update: gepubliceerd (optie B, "doe B" van de eigenaar, 2026-12-27 ~17:05)
- `main`: een enkel nieuw bestand, `.github/workflows/deploy-s760-alpha.yml`, commit 04d5022 (b905622 -> 04d5022). Verder niets op `main` gewijzigd.
- Workflow gestart op ref `main`: run 52134384147, conclusion success. Hij checkt alpha uit (met layoutfix 2d92afb of nieuwer) en publiceert `./web`.
- Niet zelf geverifieerd: de live pagina. De sandbox mag `d5vnphr62h-lang.github.io` niet bereiken (proxy 403), dus geen render van de live URL. Bewijs is de geslaagde run plus de lokale Chromium-test van dezelfde code.
- Eigenaar controleert op toestel: https://d5vnphr62h-lang.github.io/rs760-for-fm1/ (eventueel hard verversen of de site-data van Chrome wissen: Pages cachet tot 10 minuten).
- Als Chrome nog faalt: screenshot + Chrome-versie, dan `?debug`-overlay.

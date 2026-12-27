# Roland S-760 × FM-1 — roadmap WebPlayer → native FM-1 firmware

**Datum:** 27 december 2026  
**Status:** roadmap / voorstel voor gefaseerde uitvoering; geen implementatie- of flashautorisatie.  
**Repository:** `d5vnphr62h-lang/rs760-for-fm1`  
**Basis bij aanmaak:** repository `main` HEAD `04d502291ac5858332b512bccf198064a9c63f97`.  
**Projectgrens:** dit project blijft volledig gescheiden van FM Tune/FM1UNE en Moog Modeler 55.

## 1. Productdoel

Bouw een native FM-1 sampler/workstation dat de kernarchitectuur en werkwijze van de Roland S-760 modelleert. Dit project is nadrukkelijk **geen WAV-player**. De WebPlayer is een companion library manager, editor, import-/packagingtool en testharness; de fysieke FM-1-firmware wordt de primaire realtime sampler en gebruikersinterface.

De S-760 objecthiërarchie blijft leidend:

`Volume → Performance → Patch → Partial → Sample`

Een Partial gebruikt de SMT-structuur met maximaal vier mono samples of twee stereo sampleparen. De firmware moet de objectrelaties, key/velocity zones, sampleparameters, performance routing en note lifecycle als één samenhangend model behouden.

## 2. Harde hardware- en productgrenzen

- FM-1 target: PI32v2 / AC791N-platform; gebruik de gepinde platformbron en exacte toolchain.
- Fysiek scherm: 240×240 landscape; de exacte driver/framebuffer API moet uit de gepinde SDK worden bevestigd.
- 27 fysieke pianotoetsen blijven altijd muzikale Note On/Off input; nooit menu-shortcuts.
- Iedere fysieke functietoets, encoder/knob en alle 27 toetsen moeten een expliciete, betekenisvolle en geteste mapping krijgen.
- FM-1 heeft geen standaard SD-kaartslot. De samplelibrary is daarom extern beheerd; geen SD-afhankelijk firmwareontwerp.
- De FM-1 interne opslag is beperkt. Gebruik interne flash alleen voor begrensde firmware-/metadata-/sample-slotfuncties waarvoor het opslagcontract expliciet is ontworpen.
- Behoud de Roland hiërarchie en S-760-semantiek; geen generieke synth- of WAV-player UI.
- De bestaande S-760 kleur-/chassisrichting blijft gelden: donker antraciet/zwart, witte opschriften en een ingetogen groen monochroom-geïnspireerd display. Geen mint/turquoise of decoratieve dashboardkleuren.
- Geen merge, main-branchwijziging, deployment, flash, bootloader-/stockfirmwarewijziging of licentiewijziging zonder afzonderlijke expliciete toestemming.

## 3. Bestaande basis die behouden moet blijven

### 3.1 WebPlayer en objectmodel

- Web UI met zes S-760-domeinen: Performance, Patch, Partial, Sample, Disk en System.
- Objecthiërarchie en relaties, sample metadata, key zones, SMT en performance/part context.
- WAV/sample packer en library intake; samplelibrary blijft host-side en mag niet stilzwijgend naar interne flash worden gekopieerd.
- MIDI input, 27-key audition, note ownership, key state, event queue en diagnostics.
- WebPlayer blijft uitgebreide library-/beheerinterface; firmware UI blijft compact maar functioneel gelijkwaardig in betekenis en state.

### 3.2 Firmware C-basis

De repository bevat al native C-bouwstenen:
- `firmware/common/s760_pcm.c/.h`: PCM playback engine, sample descriptors en voice ownership API.
- `firmware/common/s760_audio_cmd.c/.h`: bounded SPSC command queue voor main-loop → audio-ISR commando's.
- `firmware/common/s760_sample_page.c/.h`: S7PG v1 page parser.
- `firmware/fm1/s760_fm1_app.c`: FM-1 applicatieslice voor UI/MIDI/app integratie.
- host tests, benchmarks, parser/packer fixtures en PI32v2 compile/link workflows.

Deze bouwstenen zijn niet allemaal in de live firmware app geactiveerd. De huidige app `app_audio()` is in de onderzochte auditbasis bewust stil; de afzonderlijke PCM/queue/sample-page link-probes bewijzen compile-/linkcompatibiliteit, niet werkende sample playback.

## 4. Platform- en targetbewijs: huidige status

### 4.1 Dinghy / FM-1 platformbaseline

De portability-audit onderzoekt Dinghy 0.6.1 en een gepinde FM-1 PI32v2 toolchain. De relevante platform-/SDK- en compilerpins moeten per build opnieuw in het evidence register worden vastgelegd. De officiële JieLi toolchain en de open PI32v2 LLVM-toolchain zijn niet onderling uitwisselbaar; noteer exact welke wordt gebruikt.

### 4.2 Bewezen target build/link

De audit bevat bewijs voor:
- S-760 UI/MIDI app ELF-link met pinned Dinghy startup/platform/linker inputs.
- PCM engine afzonderlijke link-probe.
- PCM + bounded SPSC queue link-probe.
- S7PG parser, outer slot-load chain en acht sample-page buffers in een afzonderlijke link-probe.
- PI32v2 compiler-helper audit en verwijdering van een eerdere 64-bit division blocker.
- target object/ELF/map/symbol/disassembly artifacts en memory-region gates.
- host strict C99, deterministic benchmark, ASan/UBSan en parser/packer tests op exacte HEADs.

Voorbeeld van de laatst vastgelegde probe-begroting met acht sample-page buffers:
- RAM: 17,428 B
- POOL: 161,696 B
- RAMTEXT: 2,948 B
- XIP image extent: 35,852 B
- acht payloadbuffers: 130,976 B totaal (8 × 16,372 B)
- resterende POOL volgens die probe: 182,368 B

**Cruciale beperking:** dit zijn link-probe cijfers, niet de complete live-app runtime-begroting. De acht buffers zijn niet in de live app geïntegreerd. Stack high-water, echte DMA/WCET en hardwaregedrag zijn niet gemeten.

### 4.3 Realtime concurrency contract

De pinned platform startup start audio/TIMER5 en enable interrupts vóór `app_main()`. Daarom:
- PCM engine en voice handles moeten audio-ISR-owned zijn.
- Main-loop/MIDI/key code stuurt bounded commands via de SPSC queue.
- Audio ISR draint commands aan block boundary.
- Main loop mag niet gelijktijdig mutable PCM state uitlezen of wijzigen.
- Sample descriptors en PCM payloads blijven immutable/pinned zolang voices of queued commands ze kunnen refereren.
- Cache eviction wacht tot actieve voices én pending references nul zijn.
- Flash erase/write gate moet actieve/releasing voices, command queue en sample ownership controleren; de bestaande silent placeholder is geen productiebeveiliging.
- Worst-case 1–4 voice render en nested TIMER5/ALNK0 stack use moeten gemeten worden vóór hoorbare playback wordt ingeschakeld.

## 5. Roadmap en werkpakketten

### R0 — Baseline en feature/object inventory

- Pin de branch/HEAD, firmware C-bron, WebPlayer bron, object fixtures, sample packs en exacte CI evidence.
- Maak een feature matrix: WebPlayer functie → S-760 object/model → portable C module → FM-1 HAL/UI/control → tests.
- Classificeer functies als portable, firmware adapter, host-only/library management, hardware-dependent of not implemented.
- Leg de S-760 object lifecycle en reference ownership vast: Volume, Performance, Patch, Partial, Sample.
- Leg sample formats, rates, loop modes, stereo pairing, key/velocity zones en resource constraints vast.
- Inventariseer alle open correctness issues: natural sample-end voice counter, ZIP entry counting, macOS `__MACOSX`, RIFF edge cases en eventuele loader/parser gaps.

**Exit:** source-to-feature map en evidence register met exacte SHAs; geen feature wordt firmware-ready genoemd zonder testbewijs.

### R1 — Platform/firmware shell en control/display contract

- Pin Dinghy/BSP/SDK/compiler/linker inputs en package tooling.
- Bevestig fysieke display resolution/orientation, framebuffer, pixel format en DMA behavior uit de source.
- Verifieer alle hardware key/button/encoder IDs en push/long-press semantics.
- Definieer één semantic event layer voor 27 keys, functietoetsen, encoders, MIDI en system events.
- Maak een static diagnostic screen met boot, clock, audio, memory, MIDI and sample-storage status.
- Zorg dat display updates niet blokkeren in de audio ISR.
- Behoud alle fysieke controls als beheerde functies; geen placeholders of onbeheerde knoppen.

**Exit:** compile/linkbare firmware shell met complete hardware event inventory en statische UI smoke tests; nog geen actieve sample playback.

### R2 — Sample storage and external-library architecture

- Houd de volledige samplelibrary extern in de WebPlayer/host-side library.
- Definieer een stabiele sample directory/object manifest met hash, format, sample rate, frames, channels, root key, loop metadata en source provenance.
- Gebruik interne flash slots uitsluitend als begrensde cache-/staging-/presetdata volgens het gevalideerde platformcontract.
- Behoud de S7PG v1 page parser en outer Dinghy slot-load/CRC chain als gecontroleerde interne opslagformaatlaag.
- Verifieer de maximale payload per slot en alignment; de onderzochte limiet is 16,372 B PCM payload per 16 KiB slot na outer record overhead.
- Maak import/packaging offline reproduceerbaar en valideer exact dezelfde grenzen in host packer en C parser.
- Definieer expliciete cache residency, buffer pinning, eviction, stale-reference handling en storage-full behavior.
- Geen streaming uit een browser/host veronderstellen zolang de USB/storage transportservice en protocol niet ontworpen en bewezen zijn.

**Exit:** sample metadata/packaging contract, parser/packer parity en memory/storage budget met expliciete grenzen.

### R3 — Portable PCM engine integration

- Houd `s760_pcm` als portable C engine met geen FM-1 register-, display- of filesystemcalls.
- Integreer engine in live app uitsluitend via audio-ISR-owned state.
- Main loop vertaalt fysieke keys/MIDI naar bounded SPSC commands.
- Audio ISR verwerkt Note On/Off, panic, voice state en render op block boundaries.
- Publiceer active voice count en sample-slot reference mask als compacte snapshots; geen concurrent reads van mutable engine state.
- Implementeer sample descriptor/buffer pinning en release protocol.
- Voeg natural-end, note-off, release-tail, voice reuse, queue overflow/panic en buffer lifetime tests toe.
- Meet 1–4 voice WCET, worst-case sample access, interpolation, release paths en interrupt nesting.
- Behoud de bestaande sampler voice policy; verander polyphony/voice count alleen met expliciet productbesluit.

**Exit:** hoorbare PCM playback in de firmware app op host/simulator en daarna target; geen fysieke flash tot aparte toestemming.

### R4 — Sample load, page selection and voice lifecycle

- Koppel object graph (Volume → Performance → Patch → Partial → Sample) aan sample page IDs.
- Definieer welke sample slots bij de geselecteerde Performance/Patch/Partial resident moeten zijn.
- Koppel key zones/velocity zones aan juiste Partial/SMT slots.
- Houd maximaal vier mono sample slots of twee stereo sampleparen per Partial.
- Maak preload/prefetch policy expliciet; geen filesystem/flash read in hard audio callback.
- Load sample pages via bounded background/main-loop service; publish pas na volledige validatie.
- Bij sample replacement: pin oude data tot alle voices/queued commands klaar zijn.
- Test missing/corrupt sample, incomplete slot, CRC failure, out-of-range loop metadata, memory exhaustion en interrupted import.
- Resolveer Roland loop-mode semantics voordat raw S-760 loop metadata wordt omgezet in actieve playback loop points.

**Exit:** deterministische sample selection/playback voor fixtures, zonder stale pointers, truncation of audio-thread blocking.

### R5 — S-760 synthesis/playback semantics and editing

- Implementeer Partial SMT: maximaal 4 mono samples / 2 stereo pairs.
- Implementeer sample gain/balance/pan, velocity/key selection/crossfade waar het model en targetbudget dat ondersteunen.
- Implementeer TVF/TVA, envelopes, LFO en controllers volgens de S-760 objectsemantiek en bestaande project scope.
- Implementeer Performance Parts, MIDI channels, level/pan/output routing.
- Behoud exact object graph references bij edit/save/reload.
- Houd audio processing in bounded DSP code; UI/editor code mag geen realtime engine state muteren buiten command/config handoff.
- Test deterministic render fixtures, parameter bounds, stereo pairing, note release and sample boundary behavior.

**Exit:** kern S-760 performance playback en edit state met host parity en target WCET evidence.

### R6 — FM-1 native UI and physical controls

- Maak compact 240×240 landscape display met zes domeinen: Performance, Patch, Partial, Sample, Disk, System.
- Performance Play is de default/home page.
- Gebruik charcoal shell, white legends en muted green monochrome-inspired LCD.
- Alle 27 keys blijven muzikale input en audition; navigation mag Note On/Off niet stelen.
- Elke functietoets, encoder en KNOB1–KNOB4 heeft zichtbare label/value/action op het actieve scherm.
- MASTER blijft master output level; SELECT/SEL semantiek moet overeenkomen met de werkelijk bevestigde hardware-event type.
- Contextuele functies mogen niet doen alsof niet-geïmplementeerde Roland features bestaan.
- SAVE heeft dirty-state/confirm en beschermt factory data; destructive overwrite vraagt expliciete bevestiging.
- Display redraw en meter updates zijn begrensd en niet blocking voor audio.

**Exit:** volledige physical control map met testcases en WebPlayer/firmware state consistency.

### R7 — WebPlayer companion parity and library workflow

- Behoud browser als grote library manager/editor, sample packer, metadata editor, waveform/loop editor en diagnostics.
- WebPlayer en firmware delen canonical object schema, IDs, units, validation and serialization.
- Web-only file APIs blijven host-side; firmware ontvangt alleen gedefinieerde manifests/pages via een expliciet transport of vooraf geladen interne slots.
- Maak state sync voor geselecteerde Performance/Patch/Partial/Sample en parameter edits.
- Gebruik bestaande UI screenshots/specs als acceptance fixtures; scherm mag compact zijn maar niet semantisch afwijken.
- Maak export/package manifest reproduceerbaar, hash-verifieerbaar en compatibel met firmware storage limits.

**Exit:** round-trip import → edit → pack → firmware load → export/inspect met behoud van object IDs en parameter values.

### R8 — MIDI/USB/BLE and transport integration

- Houd MIDI note ownership en SPSC command queue als aparte, geteste contracten.
- Test alle 27 fysieke toetsen, externe MIDI Note On/Off, channel changes, panic, queue saturation and reconnect.
- Definieer MIDI routing per Performance Part and receive channel.
- Bepaal USB-MIDI/BLE-MIDI capability uit de gekozen firmware platformconfiguratie; niet aannemen dat beide tegelijk beschikbaar zijn.
- Houd sample-transfer/control protocol gescheiden van realtime MIDI event queue.
- Als een SysEx/transportprotocol nodig is, gebruik de afzonderlijke fm1-interop-specs als protocolreferentie; wijzig die repo niet vanuit deze roadmap en maak geen projectcode afhankelijk van onvoltooide/proposal-only onderdelen zonder expliciete besluitvorming.
- Meet LCD-refresh impact op MIDI queue pressure and service latency.

**Exit:** bounded MIDI and transport behaviour, no stuck notes, no queue corruption or starvation.

### R9 — Firmware package, emulator and CI

- Bouw een echte `.fwsc` met gepinde native toolchain/vendor packaging assets.
- Leg source SHA, toolchain/compiler hash, linker script, config, package hash and component SBOM vast.
- Run exact package unchanged in fm1-emu; test boot, display, controls, MIDI, sample-page parser/load, audio and storage lifecycle.
- Houd WASM/host simulator evidence apart van `.fwsc` emulator evidence.
- Voeg target link/memory-region gates, undefined-symbol/helper audit, strict C99 tests, ASan/UBSan, parser/packer tests, deterministic PCM benchmarks and UI/control tests toe.
- Geen package wordt als flash-ready gezien zonder rollback/recovery gate en expliciete goedkeuring.

**Exit:** reproduceerbare firmwarepackage en emulator/CI evidence op exact dezelfde HEAD.

### R10 — Physical FM-1 validation and release gate

Alleen na expliciete toestemming:
- controleer device revision, flash ID, bootloader/firmware baseline en recovery route;
- maak en verifieer backup; voer geen erase/write uit vóór goedgekeurde rollback;
- meet audio clock, DMA callback cadence, WCET, stack, RAM/POOL, sample load latency and underrun behaviour;
- test alle physical keys/controls, screen, MIDI, sample playback, USB/BLE and reconnect;
- voer langdurige sample streaming/cache churn, voice overlap, worst-case polyphony and storage-full tests uit;
- leg package hash, hardware ID, testinstrumenten, ruwe logs en testconfig vast.

**Exit:** HARDWARE-PROVEN voor exact firmware package/device; anders blijft hardwarestatus PENDING.

## 6. Kritieke architectuurcontracten

### 6.1 Audio ownership

Audio ISR is de enige eigenaar van mutable PCM engine state. Main loop en MIDI/key handlers mogen alleen commands publiceren. Geen direct concurrent access.

### 6.2 Sample ownership

Een sample payload blijft gepind zolang:
- een actieve/releasing voice ernaar verwijst;
- een queued command de sample kan selecteren;
- een prefetch/load publish nog niet afgerond is.

Eviction is pas toegestaan na nul actieve én pending references. Buffer publication moet atomic/consistent zijn volgens de target memory model; compiler barriers alleen zijn geen hardware fences.

### 6.3 Storage safety

Flash erase/write mag alleen plaatsvinden als:
- actieve voices nul zijn;
- release tails beëindigd zijn;
- command queue leeg is;
- geen sample buffer/slot references pending zijn;
- geen DMA/read operation het slot gebruikt.

De bestaande `s760_voices_silent()` placeholder is niet voldoende voor deze gate.

### 6.4 Object-model integrity

Object IDs, parent references, Partial SMT slots en sample metadata moeten stabiel blijven door import, edit, save, reload en transfer. Geen firmware UI mag objecten loskoppelen van de hiërarchie.

## 7. Acceptatie- en bewijsclassificatie

- `SOURCE-READ`: bron/documentatie geïnspecteerd.
- `HOST-CI-PROVEN`: host tests op exact HEAD geslaagd.
- `TARGET-OBJECT-PROVEN`: target object compile geslaagd.
- `TARGET-LINK-PROVEN`: target ELF link + memory-region gate geslaagd.
- `FIRMWARE-PACKAGE-PROVEN`: vendor package `.fwsc` gebouwd en hash vastgelegd.
- `EMULATOR-PROVEN`: exact `.fwsc` draait in fm1-emu met afgesproken integratietests.
- `HARDWARE-PROVEN`: exact package fysiek gevalideerd op FM-1.
- `UNVERIFIED`: onvoldoende bewijs.

Een compile-only PCM object is geen target link. Een target link-probe die niet door de app wordt aangeroepen is geen live playback. Een parser link-probe is geen flash load test. Een emulatorrun is geen fysieke audio-/DMA-validatie.

## 8. Licentie, repository en projectgrenzen

- De repo is GPL-3.0 volgens de huidige repository metadata. Dit roadmapdocument wijzigt de licentie niet.
- Elke upstream SDK/BSP/toolchain/binary dependency moet exact worden gepind en apart worden geaudit vóór distributie.
- Geen code uit Moog55 of FM1UNE kopiëren of linken vanuit dit project zonder aparte provenance-/licentiecontrole.
- fm1-interop-specs blijft een afzonderlijke documentatie-/testvectorrepository; geen firmwarecode wordt daarheen verplaatst door deze roadmap.
- Geen merge, deployment, stock firmware change, firmware flash of licentiewijziging is geautoriseerd.

## 9. Relatie met bestaande documenten

Deze roadmap bouwt voort op:
- `docs/fm1-hardware-audit-and-firmware-slice.md`
- `docs/fm1-pi32v2-portability-audit.md`
- `docs/fm1-platform-verification-and-p0-p1-patch.md`
- `docs/fm1-s760-ui-spec.md`
- `docs/s760-pcm-engine-p0.md`
- `docs/s760-pcm-p1-voice-ownership.md`
- `docs/s760-sample-storage-design.md`
- `docs/architecture-consistency-audit-2026-12-21.md`

De roadmap vervangt deze technische auditdocumenten niet. Tijdens uitvoering moeten hun exacte commit-/run-/artifact evidence in één actueel evidence register worden samengebracht, met onderscheid tussen probe, app-integratie, package, emulator en hardware.

## 10. Eerste aanbevolen uitvoeringsvolgorde

1. R0: baseline/evidence register bijwerken vanaf de exacte actieve PR/branch HEADs.
2. R1: platform shell/control inventory afronden.
3. R2: sample storage contract en buffer ownership valideren.
4. R3: PCM engine + SPSC queue live integreren in app met audio ISR als enige state owner.
5. R4: sample page load/publish/eviction integreren.
6. R5: S-760 Partial/Performance semantics koppelen aan playback.
7. R6–R8: native UI, companion parity en MIDI/transport afronden.
8. R9: echte `.fwsc` package, emulator en CI.
9. R10: fysieke FM-1-validatie na afzonderlijke expliciete toestemming.

**Governance:** deze roadmap is documentatie-only. Ze wijzigt geen firmware-/WebPlayer-implementatie, sample assets, workflow, licentie of bestaande PR. Geen merge, deployment of firmwareflash uitgevoerd.

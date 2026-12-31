# S-760 G3 + FM-1 combined link probe — 31 Dec 2026

**Branch:** `integration/s760-g3-fm1-link-probe-2026-12-31`
**Base:** current `work/s760-fm1-platform-p0-p1-patch` branch at branch-creation time.
**Scope:** compile/link and static RAM/stack evidence only. No app callback activation, no storage reads, no firmware package, no flash, no PR merge.

## What this branch contains

The branch starts from the candidate Dinghy 0.6.1 FM-1 platform work and imports the isolated G3 translation units without replacing the existing platform app or contiguous PCM implementation:

- paged PCM engine;
- page cache and FM-1 IRQ adapter;
- page request queue;
- main-loop page request consumer;
- S7DR sample directory parser.

The existing platform branch's `s760_pcm.c` and `s760_pcm.h` are deliberately retained. They differ from the G3 branch revisions, but the inspected `s760_pcm_pitch_step()` implementation is identical in both revisions. G3 uses that shared helper; no second PCM implementation is introduced into the combined link.

## Link probe design

`tests/s760_g3_app_link_probe.c` defines static instances for the G3 directory, cache, request queue, consumer workspace, consumer statistics, and paged engine.

The retained `s760_g3_app_link_probe()` function:
1. initializes the queue, cache and consumer workspace;
2. initializes the G3 engine at 44.1 kHz;
3. calls the consumer with an empty queue and a fail-closed storage stub;
4. calls the G3 renderer.

The function is retained as a linker root but is not called by startup, `app_main()`, or `app_audio()`. It does not read storage or activate playback. The real candidate application remains unchanged and its `app_audio()` callback remains silent.

## Combined workflow

`.github/workflows/s760-g3-fm1-app-link-probe.yml`:
- verifies the pinned PI32v2 toolchain archive SHA-256;
- checks out the pinned Dinghy 0.6.1 source commit and applies the existing pre-IRQ-init patch in the temporary CI checkout only;
- compiles the candidate app translation unit and G3 production translation units;
- links them together with Dinghy startup/vector objects and the pinned linker script;
- checks undefined-symbol closure and required retained G3/app symbols;
- emits a linker map, ELF section report, symbol table, disassembly, stack-usage report and SHA-256 manifest.

The workflow has push, pull-request and manual-dispatch triggers. Its existence is not evidence that it has run. The first successful exact-head run is required before reporting combined link or memory results.

## Open limitations

- The G3 probe instances are initialized only if the probe function is explicitly called; the real application startup still initializes the legacy contiguous runtime only.
- No G3 note-command ingress is wired from local keys or incoming MIDI.
- No validated directory loader or physical storage-offset adapter is connected.
- The link probe's fail-closed storage stub is not a storage implementation.
- Linker section accounting does not prove complete interrupt or storage-consumer stack bounds.
- A successful link does not establish ISR WCET, physical timing, cache coherency on hardware, storage latency, or playback continuity.

Next step: run the workflow on this exact branch head, inspect the ELF and map, then decide whether the static G3 object graph fits alongside the existing app. Do not remove the legacy runtime or wire G3 into `app_audio()` until the link, RAM, stack and command-routing evidence has been reviewed.

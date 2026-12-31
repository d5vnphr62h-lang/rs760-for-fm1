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


## 5. First exact-head combined link evidence — 31 Dec 2026

**Exact source HEAD:** `bc37f60a489f1dba9d1553000f46d97a163fe3ae`.

- [Combined FM-1/G3 PI32v2 link run #53001301040](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53001301040) — success.
- The actual candidate FM-1 app translation unit compiled against pinned Dinghy 0.6.1.
- All five G3 production translation units plus the retained G3 app link probe compiled for PI32v2.
- Combined application/G3 diagnostic ELF linked with the pinned Dinghy startup objects and linker script.
- Linked ELF undefined-symbol report is empty.
- Linker memory-range audit passed.
- Link probe was retained but never called. `app_audio()` remains silent; no sample directory was loaded, no physical storage read was performed, and no playback was activated.

### Measured linked memory

| Region | Used | Available |
|---|---:|---:|
| RAM (linker audit) | 45,264 B | 98,304 B |
| Pool | 30,720 B | 344,064 B |
| RAM text | 2,948 B | 24,576 B |

ELF sections: `.text` 34,428 B; `.ram_text` 2,948 B; `.data` 8 B; `.bss` 45,232 B; `.pool` 30,720 B; `.noinit` 76 B.

The six retained G3 static objects are present in the linked ELF:

| Object | Linked size |
|---|---:|
| Request queue | 396 B |
| Page cache | 8,488 B |
| Consumer workspace | 1,156 B |
| Paged PCM engine | 448 B |
| Sample directory | 16,392 B |
| Consumer statistics | 44 B |
| **G3 static subtotal** | **26,924 B** |

The legacy contiguous runtime remains in the same ELF at 1,428 B. The total RAM figure therefore includes both the existing app/runtime state and the G3 probe instances. This is a conservative static integration snapshot, not the final RAM layout.

### Static stack-usage observations

- `s760_paged_pcm_render`: 160 B
- `s760_page_request_consumer_process`: 272 B
- `process_one_request`: 100 B
- `s760_g3_app_link_probe`: 40 B
- `s760_pre_irq_init`: 4 B

These are compiler-reported individual function frames. They do not prove complete call-chain stack usage, platform interrupt entry/exit cost, or a real storage callback's stack. The consumer's nested process path alone includes at least the 272 B consumer frame plus the 100 B `process_one_request` frame, before any storage-adapter frame.

### Artifact integrity

- Artifact: `s760-g3-fm1-combined-link-probe-no-playback`
- Artifact ZIP SHA-256: `e05e7aa89920eb2b4b99489b0fa335b090aded3ed3b850d14211960c97bb5257`
- Combined ELF SHA-256: `b4a3ee320ce9d2b722d60c80297ff93a75628370e29d6a67a268bcbd34def156`

This closes the compile/link and first static memory-fit probe only. It does not close G4. The real application still does not initialize G3, route note commands to it, load a directory, service real storage requests, or render G3 audio from `app_audio()`. Physical ISR/WCET, complete stack bounds, storage latency, audio continuity and hardware playback remain open.


## 6. G3 host parity on the platform PCM implementation — 31 Dec 2026

The G3 host test source was copied into this integration branch and the combined workflow was extended to run both strict C99 and ASan/UBSan tests against the **platform branch's existing** `s760_pcm.c`, rather than the G3 branch's separate PCM source snapshot.

Exact integration HEAD: `f318f960f15d3bbd78ab129a76ffacf974a69e85`.

- [Combined integration run #53001616618](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53001616618) — success.
- Candidate FM-1 app compile — success.
- G3 PI32v2 translation-unit compile — success.
- G3 strict C99 host suite using platform `s760_pcm.c` — success.
- G3 ASan/UBSan suite using platform `s760_pcm.c` — success.
- Combined app/G3 PI32v2 ELF link and undefined-symbol closure — success.
- Combined RAM/POOL/RAMTEXT range audit — success.

The host suite prints `S-760 paged PCM G3 tests: PASS` in both normal and sanitizer executions. This verifies the paged engine's host fixtures and contiguous-renderer parity against the platform branch's PCM implementation. It does not validate target timing or actual app event routing.

Latest artifact ZIP SHA-256: `6c089dbf7145d57051d5d6f54e6b838f25c87fc391e7a07a3e5bdb645f6404ce`.

The combined memory figures remain RAM 45,264/98,304 B, POOL 30,720/344,064 B, and RAMTEXT 2,948/24,576 B. The G3 objects are statically linked for accounting only; they are not initialized by the real application startup and the G3 link probe is not invoked.

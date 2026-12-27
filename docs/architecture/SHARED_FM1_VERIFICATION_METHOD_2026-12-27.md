# Shared FM-1 verification method

Date: 2026-12-27  
Status: documentation-only engineering method; project-specific acceptance criteria remain authoritative.

## Purpose

M55, FM Tune and Roland S-760 × FM-1 use the same staged verification method to find defects before physical hardware work. They do **not** share one implementation, DSP design, protocol, feature set, or product acceptance contract.

## Verification stages

| Stage | Build / test target | Required evidence | Does not prove |
|---|---|---|---|
| V0 | Portable C, native host | Unit/contract tests, deterministic fixtures, sanitizers, boundary and negative tests | MCU ABI, target linker layout, physical peripherals |
| V1 | Portable C/app compiled to WASM and run in FM-1 browser simulator | Same canonical vectors, behavioural checks, simulated UI/input/state/audio, exact build identity | Real MCU timing, actual USB/BLE stacks, analog path, physical display/controls |
| V2 | Native PI32v2 target build | Exact compiler/SDK/BSP lock, compile/link, ELF/map/sections/symbols, RAM/POOL/RAMTEXT/flash budgets, stack analysis, helper scan, package identity and hashes | Boot, runtime stack high-water, physical free SRAM, audio WCET, USB streaming |
| V3 | Simulator execution of target package | **Blocked / unsupported for .fwsc in the pinned fm1-emu.** See below. Do not mark this stage passed using app.wasm. | Hardware properties not modelled by the simulator |
| V4 | Physical FM-1 | Exact unit/package identity; controlled boot/recovery, clock, audio, USB/BLE, controls/display, timing, soak and rollback evidence | Features or profiles not exercised on the device |

## Important fm1-emu artifact boundary

At pinned fm1-base commit ef33f45cd9ed0b999e897378cb549922cf6f0176, the browser emulator is built from the host simulator (host/plat_host.c) and app source using tools/build.py APP_DIR --web. Its optional WASM loader accepts an app.wasm with emulator exports such as web_boot, web_render, web_out_l, web_out_r, web_fb and memory. It does not load or execute a native PI32v2 .fwsc package.

Therefore V1 is a WASM build of the app running in fm1-emu; V2 is a separate native PI32v2 build that produces the target package. A V1 pass and V2 pass can be compared through source SHA, configuration, canonical vectors and behavioural reports, but V1 is not execution of the exact V2 binary.

V3 remains **BLOCKED / NOT SUPPORTED** until an emulator demonstrably accepts and executes the actual .fwsc package. A package parser, checksum check, install audit, or matching app source is not equivalent to executing the package. If a future emulator adds genuine .fwsc execution, record its exact version, supported package format, hardware model coverage and known exclusions before enabling V3.

## Cross-stage parity rules

1. Pin and record exact project/core commits, compiler/toolchain, SDK, BSP, build configuration and test-vector version for every run.
2. Run the same canonical input vectors through portable native and WASM builds. Compare defined outputs with project-specific tolerances; do not demand bit identity where floating-point/compiler differences are expected without a justified numeric contract.
3. For PI32v2, distinguish compile/link evidence from runtime evidence. Preserve ELF, map/section/symbol reports, size summaries, disassembly where relevant, build logs and artifact hashes.
4. Label simulated USB, BLE, display, key, storage and audio behaviour as simulated, never physical.
5. Keep each project's independent feature, DSP, memory, latency, UI and transport acceptance criteria. This method supplies test stages, not shared pass thresholds.
6. Hardware validation must identify the exact package, physical unit, power/USB topology, firmware baseline, test profile and recovery route.
7. Classify evidence precisely: SOURCE-INSPECTED, HOST-TESTED, WASM-SIMULATED, TARGET-BUILT, PACKAGE-AUDITED, HARDWARE-TESTED, NOT-RUN or HARDWARE-PENDING.

## Project boundaries

- **FM Tune:** use the firmware-first feature/parameter model and its own F0–F8 roadmap. This method does not alter F0/F1 exit gates or authorize DSP integration/flash.
- **M55:** preserve the approved System 55-oriented parallel sound-path direction and duophonic/Two Note Keyboard target. Eight-voice polyphony remains HOLD and is not an acceptance target.
- **Roland S-760 × FM-1:** preserve Volume → Performance → Patch → Partial → Sample, sample-host constraints and Roland-specific sound/streaming criteria. Do not reduce the project to a WAV player.

## Governance

Documentation and test infrastructure do not authorize product-code changes, branch replacement, merge, firmware flashing, release or licence changes. Each requires existing project approval. No protocol-specific Interspecs v0.3 wire constants or behaviours are inherited unless separately adopted.

## Pinned fm1-emu references

- fm1-base: ef33f45cd9ed0b999e897378cb549922cf6f0176
- web/emu/emu_web.c describes the host simulator compiled to WASM and run in an AudioWorklet.
- web/emu/parts/wasm.js accepts a .wasm file and checks the emulator export contract.
- README.md documents tools/build.py APP_DIR --web and the shared app running in the host simulator/browser emulator.


## Roland S-760-specific roadmap application

This method is additive to docs/roland-s760-reference-architecture.md, the existing project architecture and current PR #20 acceptance/tests. It does not replace Roland-specific acceptance criteria.

- Preserve the Volume → Performance → Patch → Partial → Sample hierarchy. Do not flatten the product into a WAV player.
- V0/V1 must use deterministic sample/metadata fixtures and verify object references, RIFF/ZIP parsing, voice lifecycle, loop semantics, MIDI routing and sound-path behaviour as those modules are implemented.
- V1's browser emulator validates the app against simulated fm1-base services; it does not validate real sample streaming, physical audio I/O, USB/BLE timing or actual hardware storage.
- V2 must separately report the Roland target build, exact package identity, linker/memory/stack evidence and the project-specific storage/streaming configuration. The FM Tune or M55 target build is not Roland evidence.
- V3 remains blocked until fm1-emu can execute the actual .fwsc package. An app.wasm run is V1 only.
- V4 must validate the exact external sample-host transport, streaming jitter/throughput, disconnect/reconnect, audio timing, physical 27-key/control mapping and recovery path. Do not assume a custom PCM host transport exists until platform interfaces and physical endpoints prove it.

Roland's own source, sample-library provenance, transport design and acceptance matrix remain authoritative. No protocol from Interspecs, M55 or FM Tune is inherited by this project.

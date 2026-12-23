# Revolution 760 source-generation checkpoint

**Date:** 2026-12-23  
**Project:** Roland S-760 × M-VAVE FM-1  
**Branch:** `work/s760-original-signature-presets-2026-12-23`  
**Validation commit:** `d0cdb03b7635f34d9eb99a05e849b065afc45d71`  
**CI:** [Run 51414513258 — PASS](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51414513258)

## Scope completed

The Revolution 760 procedural source generator now emits five original mono PCM16 audition sources:

- kick one-shot;
- snare one-shot;
- closed-hat one-shot;
- bass pluck;
- chord stab.

The generated manifest carries stable design-time IDs and explicit ownership links:

`Volume → Performance → Part → Patch → Partial → SMT slot → Sample`.

The object graph records one mono sample in SMT slot 0 for each Partial. This is a deliberately small first source set, not a reconstruction of a complete S-760 Performance and not a firmware-loadable preset.

## Changes

- `tools/generate_revolution760_sources.py`: adds the explicit Volume/Performance/Part/Patch/Partial/SMT/Sample design map to the local manifest and records per-source IDs, role, pitch model and SHA-256.
- `tests/test_revolution760_sources.py`: verifies deterministic WAV hashes and manifest bytes, object-reference resolution, unique sample IDs, bounded SMT slot indices, and compatibility with the current draft S7PG host packer.
- No generated WAV, PCM payload, slot image or bank archive is committed.

## Exact validation

GitHub Actions run **51414513258**, head SHA `d0cdb03b7635f34d9eb99a05e849b065afc45d71`, completed with **success**.

All job steps passed:
- strict C99 host tests;
- signature-preset metadata validator and Python unit tests, including the Revolution 760 source tests;
- Dinghy entry wrapper static contract;
- deterministic host benchmark;
- AddressSanitizer / UndefinedBehaviorSanitizer suites.

The new packer integration test calls `build_slot_image()` in a temporary directory and checks the 16 KiB slot image, 44-byte draft S7PG header and PCM payload length. This proves host-side packer-contract compatibility only.

## Evidence boundary

Not proven by this checkpoint:
- S7PG parser or firmware playback compatibility;
- sample rate / loop semantics against original Roland records;
- TVF, TVA, LFO or full SMT mixing;
- multi-Partial / multitimbral routing;
- physical FM-1 build, RAM/CPU budget, audio timing or hardware playback;
- any firmware flash or storage write.

The generated WAVs remain local working assets. The repository test creates them in temporary directories and verifies their structure and deterministic hashes; it does not preserve or publish the audio files.

## Next implementation sequence

1. Build a host audition integration that consumes the generated WAVs and the explicit object graph without pretending it is the FM-1 firmware renderer.
2. Keep the existing browser Alpha renderer and firmware PCM core as separate evidence lanes; do not infer parity between them.
3. Validate source audition and levels, then decide whether additional original Revolution 760 source variants are needed.
4. Proceed to Run in Black and We Run Free source generation only after the shared source/manifest contract is stable.
5. Keep S7PG marked draft until the firmware parser and round-trip tests exist.

No PR was merged, no deployment occurred, no firmware was flashed, no sample payload was committed, and no licence was changed.

# S7 PR #4 remediation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Harden S7 SysEx v1 protocol validation and storage lifecycle without target flash integration.

**Architecture:** Keep framing and validation in portable C and Python host tools. Use explicit storage-quiescence callbacks and a fail-closed lifecycle state.

**Tech Stack:** Strict C99, Python 3 standard library, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-21-s7-pr4-remediation-design.md`

## Global Constraints
- Base exactly `667ffa998facaa0d23cff0c24d29e27ee293ab4a`.
- No merge, flash adapter, hardware writes, firmware flash, deployment, overwrite, or license change.
- Slot image 16,384 bytes; DATA max 192 bytes; sequence range 0..16,383.
- PR #4 remains open and draft.

## Review Focus
- BEGIN sequence at 16296, 16297, and 16383.
- Quiesce timeout rolls back gate and reopens Note On.
- Uncertain quiesce and failed restore never report NORMAL.
- 24.8 loop boundaries, sentinel, reversed pair, and overflow.
- ACK slot/header/payload offset mismatch and malformed ZIP/JSON.

### Task 1: Sequence and storage lifecycle
Files: `firmware/common/s760_s7_sysex.h`, `.c`, `tests/s760_s7_sysex_test.c`, `docs/s760-s7-sysex-protocol.md`.
- [x] Add max_valid, max_valid+1, 16383 regression tests.
- [x] Add timeout rollback, restore success/failure tests.
- [x] Implement sequence admission and lifecycle.
- [x] Run strict C99/Python and sanitizer CI (current-head runs recorded below).

### Task 2: S7PG 24.8 validation
Files: `tools/s760_sample_pack.py`, `tools/s760_s7_upload.py`, C validator, Python/C tests.
- [x] Define zero/zero sentinel and `0 < start < end <= frames << 8`.
- [x] Validate start point and overflow-safe frame bound in all validators.
- [x] Add invalid and boundary tests; run host suite.

### Task 3: ACK and archive hardening
Files: `tools/s760_s7_upload.py`, `tests/test_s760_s7_protocol.py`.
- [x] Decode echoed slot and validate command/status/slot/header offset/payload offset.
- [x] Bound ZIP entries, bank.json size, slot image sizes, duplicate names, and JSON types.
- [x] Add malformed ACK/archive tests; run host suite.

### Task 4: Canonical framing and ABORT recovery
Files: C parser, Python uploader, C/Python tests, protocol documentation.
- [x] Reject unused final-group 7-bit high-map bits in C and Python.
- [x] Reject CRC16 wire values with nonzero unused upper bits in C and Python.
- [x] Define ABORT as empty payload, zero offset, and sequence within inclusive BEGIN-to-next-expected window.
- [x] Ensure ABORT cannot clear FAULTED; attempt ABORT after lost BEGIN ACK.
- [x] Add C/Python regression tests for canonical encoding, lost ACK, and ABORT bounds.

## Final verification
- [x] Strict C99/Python host suite passed.
- [x] AddressSanitizer and UndefinedBehaviorSanitizer passed.
- [x] Compare branch against immutable base; 10 intended files, 551 insertions / 92 deletions.
- [x] Draft PR #5 created/updated; no merge.
- Current validated source head before final documentation-only plan/spec synchronization: `29fee0add28eff4e1d6f01f3d2a2d230d138e75f`; push run `50903934632`, PR run `50903943192`.
- Hardware, target compiler, flash, audio timing, and license claims remain unverified.

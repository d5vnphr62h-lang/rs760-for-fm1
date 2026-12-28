# S-760 G2 readiness-publication contract — 2026-12-28

**Status:** Implemented as an isolated gate and host-tested. Not connected to the application or ISR producer. No live-audio readiness claim.
**PR:** #37 Draft/open.
**Scope:** Defines the one-shot publication primitive only. It does not initialize the queue/cache, validate the directory, select storage, or connect audio.

## Startup constraint

The pinned Dinghy startup sequence enables interrupts before `app_main()`. Therefore queue/cache initialization from `app_main()` cannot be assumed to precede every interrupt. The G2 queue must remain inaccessible to an ISR producer until all objects are initialized and the directory has passed validation.

## Gate contract

`s760_page_pipeline_ready_t` is a one-byte, volatile readiness flag. The gate must:
1. Have static storage duration and be zero-initialized by C startup.
2. Remain zero while queue, cache, workspace and directory validation are incomplete.
3. Be checked by the ISR before it accesses any queue/cache/directory/pipeline pointer.
4. Be published once by main-loop code only after initialization and validation are complete.
5. Never be reset or reinitialized while interrupts can observe it.

The publication function places a release-side compiler memory barrier before the volatile one-byte ready store. The ISR read function places an acquire-side compiler memory barrier after it observes `ready == 1`, preventing subsequent pipeline reads from moving before the successful gate check. The intended single-core ordering is: complete all prior main-loop writes, then publish ready; an ISR that observes ready may then access those initialized objects.

This is a narrow publication contract, not a proof of all PI32v2 memory-order semantics. It relies on the target's single-core interrupt execution model and byte-sized flag access being indivisible. Exact PI32v2 disassembly/ABI review and a target interleaving proof remain required before ISR connection.

## Failure-safe behavior

A null gate is never ready. A zero-initialized gate reports not-ready. Publication is one-shot: a second publication is rejected. There is deliberately no reset API, no dynamic allocation, no hidden initialization, and no global singleton.

## Host tests

`tests/s760_page_pipeline_ready_test.c` checks:
- static zero initialization blocks ISR access;
- simulated ISR probes remain blocked at each initialization milestone;
- publication changes the observable state only after the final validation milestone;
- publication is one-shot;
- null arguments are rejected.

These are deterministic contract tests. They do not simulate actual interrupt preemption or establish target memory ordering.

## Integration rule

Do not wire `s760_page_pipeline_ready_isr()` or the queue producer into `app_audio()` yet. Before integration:
- identify the actual application-owned static instances and their initialization order;
- ensure every ISR producer checks the gate before touching any pipeline object;
- validate the directory before publication;
- inspect target disassembly for both publication and ISR-side acquire barriers;
- prove queue SPSC publication and cache pin/unpin interleaving;
- review linker map and total RAM ownership.

The existing app remains silent. No physical storage adapter, paged PCM resolver, voice integration, flash mapping, hardware playback, firmware flash or merge is part of this change.

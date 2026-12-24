# S-760 sample-slot loader investigation — 2026-12-24

Status: source audit / implementation gate. No flash writes, no sample payloads, no merge.

## Pinned Dinghy storage API — verified

Reviewed upstream Dinghy commit 14cda7a85d867d9fce7fdc1359b811866cad360e, specifically firmware/src/store.h, firmware/src/platform.c, and docs/API.md.

- slot_load(uint32_t i, void *p, uint32_t n) and slot_save(...) are static functions in platform.c. The S-760 entry includes platform.c before s760_fm1_app.c, so the app translation unit can call them without vendoring Dinghy code.
- FM-1 storage exposes eight slots, four 4 KiB sectors each. SLOT_MAX is 16,372 bytes including the payload but excluding the platform's 12-byte outer record header.
- Slot outer record is checked by Dinghy: magic 0x544F4C53 XOR STORE_MAGIC, exact payload length and CRC32. The S-760 project must set its own STORE_MAGIC before including platform.c. The packer currently proposes 0x30363753 ("S760"); this remains a candidate and must be pinned consistently in the build and host packer before any storage compatibility claim.
- Critical difference from settings/blob: slot_load reads directly into the caller's buffer. If the read, header, length or CRC check fails, the destination may already contain invalid/partial bytes. It must always load into an inactive staging buffer; never into the buffer currently referenced by a voice.
- The underlying st_read reads at most 256 bytes per transaction, masking/restoring interrupts for each chunk. This is a main-loop API only. Its worst-case latency and effect on audio scheduling still need physical measurement.
- slot_save erases four sectors. It remains prohibited while audio voices/release tails are active. This investigation does not authorize slot writes.

## Existing S7PG packer versus page metadata

The current tools/s760_sample_pack.py emits one whole-sample S7PG v1 record followed by raw PCM16_LE. Its 44-byte header includes a sample index, sample rate, frame count, key, raw loop fields and PCM byte count.

The existing s760_sample_page.h/.c contract is different: it describes independently indexed 512-frame pages with their own CRC and byte offsets. No firmware parser currently connects these two formats. Do not treat the packer's S7PG header as a serialized s760_sample_page_t; they are not wire-compatible.

The S7PG loop fields are explicitly raw/provisional. They must not be converted into active PCM loop points until the source format's semantics and units are validated. The source manifest's sample-rate assumption is also provisional; the parser must preserve the WAV's actual rate recorded by the packer and retain the uncertainty flag.

## Safe first playback slice

For the first bounded, non-streaming vertical slice, prefer one complete resident sample per active working slot:

1. Main loop selects a slot and calls slot_load(slot, inactive_slot_buffer, expected_payload_bytes).
2. Dinghy validates the outer header, exact length and outer CRC. The inactive buffer is considered untrusted unless the return code is zero.
3. A portable parser validates S7PG magic/version/codec, exact header size, sample index, sample rate, frame count, PCM byte count, total payload length, key range and supported flags. It separately checks arithmetic overflow and any inner checksum if the format later adds one.
4. Only after every check succeeds, construct a stable s760_pcm_sample_t whose pcm points into the validated PCM region. Keep descriptor and backing buffer in the same inactive bank.
5. Publish the descriptor/bank to the main-loop producer using an explicit ownership transition. The ISR must only receive the already-published pointer through the existing bounded command queue.
6. Do not reuse the previous bank until no queued command or active/releasing voice can reference it. A single bank is simplest but cannot safely replace a sample while voices reference it. Two banks require explicit reference/pin accounting and a bounded retirement path; no pointer swap alone is sufficient.
7. Failed load or parse leaves the current active bank untouched and reports a load error to the UI.

A one-slot PCM16 sample can contain at most 16,328 PCM bytes after the 44-byte S7PG header, i.e. 8,164 mono frames (about 185 ms at 44.1 kHz). Longer samples do not fit in the current one-slot S7PG v1 format. This is a real capacity limit, not a reason to truncate. Paging or compression is a later separate design.

## Memory and concurrency gates

- One 16,372-byte staging buffer is the minimum practical first implementation. Two complete banks consume roughly 32.7 KiB before descriptors and other state. The final linked map must confirm .bss/pool placement and headroom; do not assume an allocator or pool API that has not been verified.
- Keep the slot buffer out of the audio callback. No flash read, CRC scan, parser, page copy or descriptor construction runs in the ISR.
- The queue contract currently requires the descriptor and PCM to remain immutable/resident until every queued command and voice using them has retired. Existing voice state stores a raw sample pointer; replacing a bank while a voice is active would be a use-after-replacement.
- Current s760_active_pcm_sample is not bound to a production sample. The current callback/queue integration remains silent unless a valid descriptor is deliberately bound. Do not enable it from unvalidated slot contents.
- The app currently has no sample-load state machine or UI load command. Add those only after the parser and ownership tests are complete.

## Required host tests before app binding

1. Valid S7PG header and payload parse to the exact PCM offset, frame count and sample rate.
2. Reject wrong magic, unsupported version/codec, short header, trailing bytes, truncated PCM, mismatched byte count, zero rate/frames and out-of-range key.
3. Reject arithmetic overflow and malformed raw loop metadata; until loop semantics are validated, keep playback loop disabled.
4. Simulate slot_load failure after writing garbage into staging and prove the previously published descriptor and PCM remain unchanged.
5. Prove a new bank cannot be reused while a queued Note On or active/releasing voice references it.
6. Test failed reload, successful reload after retirement, and stale-generation rejection.
7. Run strict C99, ASan/UBSan, host wrapper and non-flashing PI32v2 link on the exact branch head; inspect the resulting linker map for the added buffers.

## Explicit non-claims

No S7PG parser, sample-slot loader, production descriptor binding, sample playback, live streaming, flash write, firmware flash, physical latency measurement or hardware test is implemented by this note. PR #10 remains Draft and unmerged.

## Parser implementation and validation — 2026-12-24

Added firmware/common/s760_sample_slot.h and .c plus tests/s760_sample_slot_test.c.

- Parser accepts only S7PG v1, PCM16_LE codec 0, the current exact two-flag combination, nonzero sample rate/frame count, MIDI root key 0..127, and an exact 44-byte header plus frames*2 PCM payload.
- It checks pointer alignment for int16 PCM and uses explicit little-endian reads; no packed-struct aliasing or unaligned integer loads.
- It retains all five raw 24.8 loop position fields and raw loop mode but sets the runtime PCM descriptor loop_enabled=0. It does not infer loop semantics.
- It builds a local parsed view and copies it to the caller only after all checks pass; failed parsing leaves the caller's prior view unchanged.
- The returned PCM pointer borrows the caller's input buffer. It does not own, pin, copy or publish the buffer; caller lifetime management remains mandatory.
- The strict host suite, wrapper contract, deterministic benchmark and ASan/UBSan all passed in GitHub Actions run 51542667678: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51542667678
- The non-flashing PI32v2 build that includes the parser is run 51542673545: https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51542673545. At the time of this note it had passed checkout/dependency setup and was still installing the JieLi toolchain; compile/link was not yet confirmed.

The parser is a validated standalone component, not a sample-slot loader. No app binding, bank ownership manager, flash write, firmware flash or hardware test is claimed.


## Dual-bank ownership foundation — 2026-12-24

Added `s760_sample_bank.h/.c` as a bounded two-bank staging/publication primitive. Each bank owns its 16,372-byte S7PG payload and parsed descriptor view. The loader receives a writable pointer only for the inactive bank, then calls finish-load; the parser validates the exact S7PG record before the bank becomes READY. Failed parse marks only the staging bank EMPTY and leaves the active bank and its PCM bytes untouched. Generation tokens reject stale finish/cancel/commit calls.

Publication is deliberately quiescent, not live: commit requires both an empty PCM command queue (including no pending resync) and a silent PCM engine (no active or releasing voices). Only then is the old active bank retired and the new bank published. This is the first safe ownership slice; it does not yet call `slot_load`, bind the bank into the app, or implement concurrent live voice refcounts. The two fixed payload arrays consume 32,744 bytes plus descriptors and must be checked in the complete target link/map before app integration.

Added `s760_pcm_is_silent()` and `s760_pcm_queue_is_empty()` as explicit barrier predicates, and host tests cover initial publication, rejection when either barrier is false, failed reload preserving active sample data, and stale generation rejection. The target workflow now compiles and links the bank manager. No flash read/write or firmware flash has been performed.


### CI checkpoint for dual-bank foundation — 2026-12-24

- Host CI run `51591144203` completed **SUCCESS** on the ownership changes: strict C99 tests, Dinghy entry wrapper contract, deterministic benchmark and ASan/UBSan all passed. https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51591144203
- Isolated PI32v2 PCM portability probe `51591144212` completed **SUCCESS**, but it compiles only the production PCM translation unit; it is not evidence that the new bank manager is target-compatible. https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51591144212
- Full non-flashing Dinghy 0.6.1 target build `51591136847` was still in dependency installation at last check. The bank manager's compile/link and final memory-section evidence are therefore pending. https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51591136847


### Full target build and app reservation — 2026-12-24

The full Dinghy 0.6.1 PI32v2 non-flashing target build `51591136847` completed **SUCCESS**, including compilation/link of `s760_sample_bank.c`. Artifact `s760-dinghy-pi32v2-build-probe` (artifact ID `17769986971`) was inspected. Before app reservation, the linked image reported `.bss = 0x4398` (17,304 bytes), `.pool = 0x7800` (30,720 bytes), `.ram_text = 0x0b6c` (2,924 bytes). At that stage the bank manager's sections were garbage-collected because no production symbol referenced it; that build therefore proved compile/link compatibility, not bank RAM reservation.

The app now owns a static `s760_sample_bank_manager_t` and obtains Note On's sample descriptor through `s760_sample_bank_active_sample()`. The former independent raw `s760_active_pcm_sample` pointer has been removed. The app host fixture now places its test sample into bank 0's active view, preserving the existing ISR-only PCM mutation contract. The manager remains uninitialized/invalid-active by static initializer until a loader publishes a bank; no sample slot is loaded yet.

Tests now cover a successful second-bank publication, preservation of the first active sample while staging the second, rejection without silence, reuse of the retired bank, stale generation rejection and failed reload isolation. A compile-time-exercised host assertion bounds the manager object to 33,000 bytes. Host and target workflows have been triggered by the app integration; their results are pending at this note revision.

No `slot_load()` integration yet: the pinned Dinghy `slot_load(i,p,n)` interface requires the exact payload length, while the current S7PG v1 payload length is variable. A safe loader therefore still needs a verified way to discover the stored inner payload length without attempting a destructive/partial read into an active buffer. The bank API currently accepts a known validated length; it must not be wired to `slot_load()` with a guessed full-capacity length.


### App integration CI and sanitizer correction — 2026-12-24

- Full target run `51593974197` completed **SUCCESS** on app-integrated commit `557b0c9afc25291256568cc2f81ab6f43dd8c3a7`. Artifact `s760-dinghy-pi32v2-build-probe` (ID `17771995267`) was inspected. The linked sections are `.text = 0x8254`, `.ram_text = 0x0b6c`, `.data = 0x806c` (32,876 bytes), `.bss = 0x4398` (17,304 bytes), `.pool = 0x7800` (30,720 bytes), `.noinit = 0x4c`. The `.data + .bss` total is 50,180 bytes, below the 96 KiB RAM region. The static bank manager is retained: the ELF contains `s760_sample_bank_active_sample`, and its large initialized bank storage accounts for the `.data` reservation. This is static link/map evidence only; it is not runtime memory or audio timing evidence.
- PI32v2 portability run `51593974363` completed **SUCCESS**. https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51593974363
- Host run `51593974237` failed only in the sanitizer phase's app-key fixture link. The preceding strict C99 suite, bank/queue/parser tests, wrapper test and deterministic host benchmark passed. The sanitizer app commands omitted `s760_sample_bank.c` and `s760_sample_slot.c` after the app fixture began calling `s760_sample_bank_active_sample`; linker output was `undefined reference to s760_sample_bank_active_sample`. This is a workflow source-list defect, not a sanitizer-detected memory violation.
- Corrected both enabled and silent app-key sanitizer compile commands in `.github/workflows/s760-pcm-host-tests.yml` to include `s760_sample_bank.c` and `s760_sample_slot.c`. The correction is committed as `4646a6ec53bf7a2da788753b4ad9e345e9c17618`; rerun result is pending. No firmware behavior or storage API was changed by this correction.
- The duplicate target run `51593965456` also completed **SUCCESS**. https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51593965456



### Exact outer-slot length discovery — source audit — 2026-12-24

The pinned Dinghy source provides a bounded read-only way to discover the exact inner payload length without asking `slot_load()` to guess:

1. `platform.c` defines `static uint8_t flash_ok`, `static int st_read(uint32_t off, void *dst, uint32_t n)`, and `static int area_load(...)`. The S-760 entry includes `platform.c` in the same translation unit, so these static names are visible later in that translation unit.
2. `area_load()` reads a 12-byte `uint32_t h[3]` outer header: `h[0]` magic, `h[1]` exact payload length, `h[2]` CRC32. It requires `flash_ok`, checks `n <= max`, checks magic and exact length, reads payload, then checks CRC.
3. `store.h` defines `SLOTS_AT`, `NSLOT=8`, `SLOT_SECT=4`, and `SLOT_MAX=16372`. The slot base for index `i` is `SLOTS_AT + i * SLOT_SECT * 0x1000u`; the outer magic is `0x544F4C53u ^ STORE_MAGIC`.
4. A future loader can, on the main loop only, first require `flash_ok`, validate `i < NSLOT`, read only the 12-byte outer header with `st_read(slot_base, header, sizeof header)`, check the expected outer magic and `0 < header[1] <= SLOT_MAX`, and then call `slot_load(i, inactive_bank_payload, header[1])`. `slot_load`/`area_load` repeats the header checks and validates the complete outer CRC before the S7PG parser runs. Any failure leaves the staging buffer untrusted and must not publish it.
5. Do not duplicate `SLOTS_AT` arithmetic or outer magic in a generic common module; this belongs in the Dinghy-specific app wrapper, where the pinned platform definitions are visible. Do not read the header before `flash_ok` is established. `st_read` performs 256-byte-or-smaller transactions with IRQ masking per transaction; the 12-byte header is one transaction, but total slot-load latency still requires hardware measurement.

This resolves the variable-length discovery question at source level. It does not yet implement or execute a loader, and no flash contents have been read on hardware or written. The next implementation should isolate the header-length helper, test malformed magic/zero/oversize length and read failure through a host seam, then integrate the exact-length `slot_load` call into a main-loop-only staging state machine. Production playback remains disabled until full CRC, parser, bank commit and queue/voice quiescence tests pass.


### Outer-header length validator implemented — 2026-12-24

Added `s760_sample_slot_outer_length()` to the portable sample-slot module. It accepts exactly a 12-byte header, validates the caller-supplied expected outer magic, rejects zero or over-capacity payload lengths, and only writes the returned length after validation succeeds. It does not perform I/O or trust the outer CRC; `slot_load()` must still repeat the record checks and verify CRC before the inner S7PG parser is called.

Added host tests for valid length extraction, wrong magic, zero length, capacity overflow, wrong header size and null input. This is a tested-unit candidate pending CI on the current head `d1e1a47c924e3619d01e31238585c408678d1d29`. Host run `51598063593` and full non-flashing target run `51598063658` are queued/in progress. The app does not yet invoke the helper or `slot_load()`; no physical flash read/write has occurred.


### Follow-up: parser overflow boundary and target dependency failure — 2026-12-24

Added an explicit host regression case with an S7PG frame count of 0x80000000. This exercises the frames-to-PCM-byte-count overflow boundary and expects the parser to reject the record before it can be accepted as a valid PCM view. The test is committed as 782bd78af70173471f6aa7efbae38b846a823bc1; host CI for this new commit is pending.

The full non-flashing target workflow 51598063658 did not reach compilation. It successfully installed the pinned PI32v2 toolchain, then failed while cloning the pinned AC79 SDK from Gitee with `Recv failure: Connection reset by peer`. This is an external dependency-fetch failure, not a compiler or source-code diagnostic. No target-build result is claimed for the outer-header validator commit. Retry the target workflow after the SDK source is reachable; do not infer target success from host CI.

The sample-slot loader remains unintegrated in app_main. No button is repurposed for loading: existing controls retain their current meanings until a deliberate UI mapping is approved. No flash read/write or firmware flash has occurred.


### Overflow test expectation correction — 2026-12-24

The first run of the new overflow regression test failed because the test expected the wrong error category. The parser correctly rejects `frames > UINT32_MAX / 2` as invalid metadata before evaluating the PCM byte-count/length relationship. The test expectation was corrected to `S760_SAMPLE_SLOT_ERR_METADATA` in commit 747e9870b583ff54be4b0b910169ff053d0de8e4. No parser implementation change was needed. Host CI for the corrected expectation is pending.


### Dinghy main-loop slot loader helper — 2026-12-24

Added `firmware/fm1/s760_dinghy_slot_loader.inc` and included it from the S-760 app translation unit after the fail-closed voice-silence predicate.

The helper `s760_load_sample_slot(slot_index)` is main-loop-only and currently has no UI caller:
- rejects unavailable flash and out-of-range slot indices before reading;
- reads only the 12-byte Dinghy outer header using the pinned `st_read` API;
- validates exact outer magic and bounded nonzero payload length through `s760_sample_slot_outer_length()`;
- obtains the inactive bank and calls `slot_load()` with the exact discovered payload length; Dinghy repeats outer checks and verifies CRC32;
- parses the S7PG payload into the inactive bank, then requires both an empty command queue and silent PCM engine before commit;
- cancels the staging generation on every failure path; failed/partial slot reads cannot replace the active bank.

Added static host contract assertions for the loader ordering and gates. The implementation deliberately does not add a button mapping, does not call the helper from app_main, and does not enable production playback. No physical flash read/write or firmware flash has occurred.

Commits:
- `f5e30036f299f20f649ff4c3b1c6436cb0f08db5` — loader helper.
- `dc5b5f05e87ce7c7b87d4c7f6da1ef8fd06ee4e1` — include helper in app translation unit.
- `e52718833ffa377042ea4e3567ac313de5803d37` — static contract tests.

CI for this change is pending at the time of this note: target run `51600518779`; PI32v2 portability run `51600541686`; host run `51600541683`. These must pass on the exact head before the helper is considered validated.


### Host-fixture portability correction — 2026-12-24

The first host CI run for the loader helper, `51600541683`, failed in the strict C99 app fixture because that fixture includes `s760_fm1_app.c` without the Dinghy platform translation unit. The loader include therefore saw platform-private symbols (`flash_ok`, `st_read`, `slot_load`, slot constants) that correctly exist only in the pinned Dinghy single-TU build. This was a build-context integration issue, not a parser or ownership-test failure: the standalone bank/queue/PCM/key tests preceding the app fixture passed.

Corrected the app to include `s760_dinghy_slot_loader.inc` only when `S760_DINGHY_PLATFORM_SOURCE` is defined. The real target wrapper defines this macro and includes the platform source first; the host fixture does not, so it now compiles without unresolved platform declarations. Added a static contract assertion for the conditional include.

Commits:
- `40812e50baeffa8a0b54c70d8644b2df11026ee1` — guard the platform-specific include.
- `7d635647da460c530bec1c6f51a9d20dade8dfd3` — assert the guard in the host contract test.

The earlier target build `51600518779` is still in progress at the pinned AC79 SDK checkout and predates this guard. Fresh CI for the correction is required before considering the helper validated. No flash read/write or firmware flash has occurred.


### Mocked Dinghy loader end-to-end tests — 2026-12-24

Added `tests/s760_dinghy_slot_loader_test.c`, a host seam that compiles the actual `s760_dinghy_slot_loader.inc` against mocked Dinghy `st_read()` and `slot_load()` functions, while using the production sample-bank manager, S7PG parser and PCM queue.

Coverage:
- successful header discovery, exact-length slot load, S7PG parse and bank publication;
- flash unavailable and out-of-range slot rejected before loading;
- outer-header read failure, wrong magic, zero length and capacity overflow;
- `slot_load()` failure after deliberately dirtying the staging buffer (models Dinghy read/CRC rejection);
- successful outer load followed by malformed S7PG rejection;
- non-empty PCM queue and non-silent voice engine block publication;
- every failure after an existing active sample is installed proves its descriptor pointer, PCM pointer, frame count, sample rate and PCM contents remain unchanged.

The mock treats a successful `slot_load()` return as “Dinghy outer CRC accepted”; it does not reimplement or independently test Dinghy's CRC32 algorithm. The pinned real Dinghy implementation remains responsible for CRC validation in target integration.

Wired the test into `tests/run_s760_pcm_tests.sh`, the ASan/UBSan host workflow, and the Dinghy entry contract checks.

CI run `51606110527` completed **SUCCESS** on commit `0962b809e311acc5e6c62ebf131a10291b94735b`: strict C99 suite (including the mocked loader), wrapper contract, deterministic benchmark and ASan/UBSan all passed. https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51606110527

The subsequent contract-only commit `8d53f58d81946652af6c1acbb8343b7b0a729b52` adds assertions that the mock test and runner are present; its CI run is pending. No firmware flash, physical flash read/write, UI remapping, or production sample playback was performed.


### Storage identity pinning correction — 2026-12-24

A source-level cross-check of the pinned Dinghy platform.c against the S-760 packer found an integration mismatch: Dinghy store.h defaults STORE_MAGIC to 0x59474E44 (DNGY), while tools/s760_sample_pack.py defaults to 0x30363753 (S760). The loader derives the expected slot outer magic from SLOT_MAGIC ^ STORE_MAGIC; without an explicit override, valid S-760 packed slots would therefore be rejected by the platform header check.

Pinned STORE_MAGIC to 0x30363753u in s760_dinghy_entry.c, before including the external platform source, and added a preprocessor error if a build supplies a conflicting value. Added a static entry-contract assertion for both ordering and value. The packer and target entry now share the same explicit storage identity.

Source evidence: upstream Dinghy commit 14cda7a85d867d9fce7fdc1359b811866cad360e, firmware/src/store.h and firmware/src/platform.c; repository packer tools/s760_sample_pack.py. This was a real compatibility defect in the previous target build configuration: successful compilation did not detect the wrong storage identity.

Commits:
- a912d98a98ea3c1590862a88867330a6bc20df65 — pin S-760 storage magic before the platform include.
- f3d24da04f2fe1958cfce420c531f958eb18a952 — assert the storage identity in the wrapper contract test.

Fresh host and non-flashing target CI are required on the updated head. No flash has been read or written on hardware, and no firmware has been flashed.


### Pinned Dinghy CRC32 source validation — 2026-12-24

Added tests/test_dinghy_crc_source.py. It extracts the exact crc32() function from the pinned upstream firmware/src/platform.c at commit 14cda7a85d867d9fce7fdc1359b811866cad360e, compiles that source verbatim with the host C compiler, and checks the empty-input, standard CRC-32 check string, and a binary fixture. It also checks that the pinned area_load() compares the computed CRC against the stored header and that slot_load() routes through area_load() with SLOT_MAGIC XOR STORE_MAGIC. This does not reimplement Dinghy CRC32.

The non-flashing target workflow now verifies the Dinghy checkout SHA and runs this test before installing the target toolchain or compiling the app. Workflow run 51661279871 and the PR-triggered run 51661287933 both reported the CRC validation step as SUCCESS; their full target builds were still running when this note was prepared. Host run 51661287928 and PI32v2 portability run 51661288103 were also pending/in progress. No firmware flash or physical storage operation was performed.


### Target workflow network resilience — 2026-12-24

The target run 51661279871 passed the pinned CRC32 source validation and PI32v2 toolchain installation, but failed before compilation because the Gitee connection reset during the AC79 SDK clone. This is an external checkout/network failure, not a source compile failure. Updated the target workflow to retry the pinned SDK clone/fetch/checkout up to five times, with increasing delays and clean retry directories. The SDK tag and required file check remain unchanged. Commit f6ce14de57a63965fe3c02c12abbf983731b764d. The PR-triggered target run 51661287933 was still running at the time of this note.


### Python packer to C parser parity regression — 2026-12-24

Added a cross-language regression fixture using a generated four-frame mono PCM16 WAV. The test invokes the existing Python packer, validates the Dinghy outer magic, bounded payload length and CRC32, then passes the exact emitted S7PG payload to the production C parser. The C bridge checks sample index, sample rate, frame count, root key, supported flags, disabled loop playback and all four PCM values. A mutated payload is also checked to ensure the stored outer CRC no longer matches.

The bridge and test are `tests/s760_sample_pack_parser_bridge.c` and `tests/test_s760_pack_parser_parity.py`. The test is wired into `tests/run_s760_pcm_tests.sh`, so the existing host CI runs it. This is host-side packer/parser compatibility evidence only; it does not validate flash transport, actual Dinghy slot writes, hardware playback, or loop semantics. No sample audio is committed; the fixture is generated at test time.

Commits:
- ad8ea9811dd15dfc08e38822005550318b3715b5 — C parser bridge.
- da47cfb08291edff9ffee10f05092c1fffe40eea — parity test.
- d7cbf08672841894a789803ec8b83b54c660bccb — fix packer import path.
- 9f0f65ebe48b059a7511b7d57d9f41ef0496463e — host runner integration.

Fresh host CI is required to establish PASS on this test. No firmware flash, physical flash read/write, PR merge, or UI mapping change was performed.


### Fresh parity and full target build results — 2026-12-24

The Python packer -> production C S7PG parser parity regression passed in host run [51672190122](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51672190122). The same commit's non-flashing PI32v2 Dinghy application build passed in [51672190120](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51672190120), including pinned Dinghy checkout, exact CRC32 source validation, PI32v2 toolchain setup, pinned AC79 SDK checkout and final compile/link.

Target artifact `s760-dinghy-pi32v2-build-probe` (artifact ID 17803660791; SHA-256 `27952203c6906644a281d8c8099a99e342a98051cf75aabf13eb20ce245925cb`) was downloaded and inspected. It contains the final `s760-dinghy.elf`, section table, symbol table, disassembly, link evidence and .text binary. Section sizes: .text 0x8254 (33,364 bytes), .ram_text 0x0b6c (2,924 bytes), .data 0x806c (32,876 bytes), .bss 0x4398 (17,304 bytes), .pool 0x7800 (30,720 bytes), .noinit 0x4c (76 bytes). Static symbols show `s760_sample_banks` at .data address 0x1c08000, size 0x8064 (32,868 bytes), `s760_pcm_queue` at .bss address 0x1c13d80, size 200 bytes, and `s760_pcm_engine` at .bss address 0x1c13e48, size 208 bytes. This is link-time placement and size evidence only, not a runtime alignment, memory-pressure, timing, or hardware test.

PR #10 head advanced to `f297bed936311496d1415cc1b5fb75c70e6d4a1e`; its PR-triggered checks all passed: PI32v2 portability run [51672196750](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51672196750), host run [51672196856](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51672196856), and Dinghy target build [51672196791](https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/51672196791). PR #10 remains open, Draft, unmerged.

No physical flash read/write, firmware flash, runtime playback test, UI remapping, or licence change was performed. These results do not validate sample-bank loading on hardware or actual audio callback timing.


### Loader reachability / UI gate audit — 2026-12-24

Inspected the target-linked app source after the successful target link. `s760_dinghy_slot_loader.inc` defines a main-loop-only static helper `s760_load_sample_slot(slot_index)`, but `s760_fm1_app.c` currently has no call site for it. The DISK screen still explicitly says the sample storage backend is not implemented. Therefore the successful link proves the integration source compiles in the target application translation unit; it does not prove a user-accessible sample load operation or that the helper is retained/reachable in the final link.

This is intentional: the loader include documents that no key/button is assigned until an explicit control contract is approved. No existing FM-1 button, encoder, or mode mapping was changed. Do not infer sample selection, automatic boot loading, or operational slot loading from the presence of the helper.

Next implementation boundary is a separately reviewed sample-load interaction contract: how the user selects one of the eight Dinghy slots, how loading is initiated/cancelled, what UI state/errors are shown, and how the main loop prevents new note producers while the loader's queue-empty/silent barrier is checked. This must preserve the existing 27-key musical keyboard and all current controls. Until that contract is approved, keep the loader uncalled and sample playback unavailable from production UI.

No firmware flash, physical flash read/write, or control mapping change was performed.


### Main-loop / audio-ISR quiescence audit — 2026-12-24

A follow-up concurrency review examined the loader's final publication barrier against the actual queue and PCM engine definitions.

- The queue is explicitly SPSC: the main loop is the only producer and the audio ISR is the only consumer. Its head, tail and resync flag are volatile byte fields; command entries are published before advancing head through a compiler memory barrier.
- While the synchronous loader helper runs on the main loop, that producer cannot enqueue a new Note On. If the queue is observed empty, the ISR can only finish draining already-published commands; it cannot originate a new command. This supports the intended no-new-voice condition at the application-architecture level.
- However, s760_pcm_active_voices() reads engine->voices[i].active while the audio ISR may concurrently modify those fields in s760_pcm_render(). The voice fields are ordinary non-volatile C objects, and the loader does not mask the audio interrupt around the final queue/voice check and bank publication. A compiler barrier in the queue does not synchronize the PCM engine state. Therefore the current queue-empty + voices-silent check is not a formally synchronized snapshot of ISR-owned engine state.
- The current mocked loader test checks a pre-set silent/non-silent result; it does not model an interrupt interleaving between the voice scan and bank commit. It must not be cited as proof that this race is closed.

**Disposition: HOLD the loader commit barrier as not yet concurrency-proven.** Do not wire the helper to the UI or enable production sample playback. Next code change should use a verified Dinghy interrupt critical-section primitive to take the final quiescence snapshot and publish the bank without an audio-ISR interleave, or introduce an explicit ISR/main-loop handshake with equivalent ownership guarantees. First verify the exact primitive and restore semantics in the pinned platform source; do not guess an IRQ API or disable interrupts across the flash read. Add a deterministic host seam for the final critical section and retain the existing queue-empty / all-voices-silent requirements. No UI mapping, flash operation or firmware flash was performed by this audit.


### IRQ-masked loader publication barrier — 2026-12-24

Resolved the previously identified ISR/main-loop publication race in the candidate loader. The exact pinned Dinghy source was inspected: platform.c includes fm1_flash.h; that header defines irq_save() as CLI with a compiler memory clobber and irq_restore() as CSYNC + STI. platform.c itself uses this pair around bounded flash transactions. The pair does not preserve a prior interrupt-mask state (irq_save returns 0 and irq_restore ignores its argument), so the S-760 helper contract is explicitly main-loop-only and assumes the normal app loop has interrupts enabled. It must not be called from an ISR or an already IRQ-masked context.

The loader now performs flash header read, slot_load CRC validation, and S7PG parsing with interrupts enabled. Only the final queue-empty check, ISR-owned voice-silence snapshot, and sample-bank pointer publication are inside the short irq_save()/irq_restore() critical section. Every failure path restores interrupts before cancelling the inactive staging bank. This prevents the audio ISR from changing voice state between the silence check and bank commit, without holding interrupts off during storage I/O or parsing.

The host loader seam now mocks the IRQ pair and asserts that the voice-silence snapshot occurs with the critical section held, that the critical section is restored after success/failure, and that save/restore counts balance. This is a deterministic contract test, not a hardware timing measurement. The code and test are committed as 08282e11ccc580977ec23ee743593b0fb49c93cc and dea62b54e52c28c074acf3193c5f8ba2e6424385 respectively. Fresh host and non-flashing target CI on the resulting head are required before treating the correction as validated. No UI mapping, flash operation, firmware flash or merge was performed.


### Target-probe dependency cleanup — 2026-12-24

The two post-barrier target-probe runs remained blocked in the retrying Gitee checkout step. Inspection of the exact workflow showed that AC79_SDK was only assigned as an environment variable and its checkout was followed by a single file-existence assertion; no subsequent compile, link, or artifact command consumed AC79_SDK. The actual probe compiles/links against the pinned Dinghy source tree and JieLi PI32v2 toolchain. Removed the unused SDK checkout and documented why, avoiding an unrelated external dependency in this non-flashing probe. Workflow change commit: 5c856fe0b1d69dc56aa66fb6a47ab796546a111b. This does not change firmware source or target flags. New CI runs must validate the updated workflow.

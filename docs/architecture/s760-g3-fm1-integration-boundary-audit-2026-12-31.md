# S-760 G3 to FM-1 application integration boundary audit — 31 Dec 2026

**Status:** source-level integration mapping only. No application callback changes, no audio activation, no firmware image, no flash, and no merge.
**G3 branch inspected:** `feat/s760-g3-paged-pcm-engine-2026-12-31`, HEAD `60297b0dbe3fc9157b65ced746fc6947f460217f`.
**Candidate FM-1 platform branch:** `work/s760-fm1-platform-p0-p1-patch`. The inspected platform source snapshot includes commit `1c95df40a05c12b3e900203c462ec139fbb11c80`; re-check the branch head before integration.
**Pinned platform:** Dinghy 0.6.1, source commit `14cda7a85d867d9fce7fdc1359b811866cad360e`.

## 1. Repository and PR identity correction

The G3 branch is not the head of PR #37. The current PR #37 is an open Draft based on `main`, with head branch `docs/s760-page-request-pipeline-contract-2026-12-28` at `c4fcec7b9bee35f087bec2e3772765fde6e00edd`. Its scope is the earlier G1/G2 page-request pipeline contract and isolated probe work.

The G3 branch is a separate branch. The compare against `main` reports 280 commits ahead and no commits behind; its files are additions to the main baseline. Do not describe PR #37 as carrying G3, and do not assume the G3 branch has a PR until one is explicitly created.

The G3 branch and candidate FM-1 platform branch are **diverged**, with merge base `c5527065b3471e3b0ace48bf74fcdc5970bd0f64`: the platform branch has 51 unique commits and G3 has 285 unique commits relative to that comparison. Do not merge either complete branch into the other as an integration shortcut. Reconcile only reviewed, necessary changes on a dedicated integration branch.

## 2. Current application callback and startup boundary

The candidate application source is `firmware/fm1/s760_fm1_app.c`.

Observed behaviour:
- `S760_AUDIO_OUTPUT_RATE_HZ` is fixed at 44,100 Hz and compile-time checked against Dinghy's `FS`.
- `s760_pre_irq_init()` runs through the fork-specific pre-global-IRQ hook and initializes `s760_audio_runtime_t`, the older contiguous-PCM command/runtime layer.
- Its boot slot table contains eight `NULL` entries. The application therefore starts with no sample descriptors.
- `app_audio(int32_t *out, uint32_t frames)` is currently a no-op. The platform clears the output buffer before invoking the callback.
- The application does not currently service the G3 page-request consumer from its main loop.
- The current MIDI receive drain records incoming note information for display and consumes note-off messages; it does not dispatch MIDI note events to a sample renderer. Local keyboard events are sent as MIDI output.
- Backup-stop handling currently releases held MIDI keys. It does not yet send a voice-engine panic or account for release tails.

The candidate platform timing configuration documents 256 stereo frames per ALNK0 DMA half-buffer: 256 / 44,100 = approximately 5.805 ms per block. This is a candidate platform configuration, not proof of G3 integration or physical playback.

The existing platform workflow compiles and links the old contiguous PCM runtime and application. It explicitly reports that `app_audio` remains silent. Its separate PCM link probe is not an executable runtime integration and does not include G3.

## 3. G3 objects and ownership required

The G3 implementation requires one coherent static instance set, initialized before audio interrupts are enabled:

| Object | PI32v2 ABI size |
|---|---:|
| `s760_sample_directory_t` | 16,392 B |
| `s760_page_cache_t` | 8,488 B |
| `s760_page_request_consumer_workspace_t` | 1,156 B |
| `s760_page_request_queue_t` | 396 B |
| `s760_paged_pcm_engine_t` | 448 B |
| `s760_page_request_consumer_stats_t` | 44 B |
| **G3-owned subtotal** | **26,924 B** |

The 12-byte `s760_paged_pcm_source_t` is embedded in the engine and must not be added again. This subtotal excludes platform audio/DMA buffers, other application globals, the legacy contiguous runtime if retained, stacks, heap reservations, and any directory input/temporary parse buffer. It is not a full application RAM budget.

The integration should choose exactly one long-lived playback engine. Keeping both `s760_audio_runtime_t` and `s760_paged_pcm_engine_t` permanently resident is not the default: the old runtime contains a second four-voice engine and its command/ownership state. If the G3 engine replaces the old renderer, the legacy engine should be removed from the production instance graph only after the new command routing and shutdown semantics are fully covered by tests. Do not simply initialize both.

## 4. Required lifecycle and call-context split

### Before global IRQ enable

1. Obtain and validate the S7DR directory bytes through an approved storage source; do not invent a physical flash address.
2. Parse into the statically allocated `s760_sample_directory_t`; keep the parsed directory immutable while sample descriptors or voices reference it.
3. Initialize the page request queue.
4. Initialize the page cache with the active generation.
5. Initialize the page-request consumer workspace and statistics.
6. Construct `s760_paged_pcm_source_t` from pointers to the immutable directory, cache, and queue.
7. Initialize `s760_paged_pcm_engine_t` with output rate 44,100 Hz and the selected release duration.
8. Publish a ready/failure status for the application; do not enable audio rendering if any preceding step failed.

All of these objects must have static or otherwise lifetime-stable storage. The existing pre-IRQ hook is the correct architectural location, but its present implementation initializes only the contiguous runtime.

### Audio ISR / ALNK0 callback

The intended callback shape is limited to:

- call `s760_paged_pcm_render(&engine, out, frames)`;
- preserve the 256-frame maximum and reject unexpected callback sizes safely;
- perform no storage I/O, directory parsing, CRC calculation, allocation, or page copying;
- preserve the G3 ISR-only pin/unpin contract.

G3 currently returns silence for frames whose page is not READY while phase and release time advance. The callback must not try to repair a miss synchronously.

### Main loop

Call `s760_page_request_consumer_process()` with the queue, immutable directory, cache, fixed workspace, statistics, and a storage-read adapter. The consumer is main-loop-only and performs a bounded maximum of eight attempts per call. The adapter must translate the directory's logical storage offset into the approved physical storage layer and return the exact requested byte count; short reads are failures.

The directory/storage adapter is a blocking integration dependency: the current candidate application does not yet provide a G3-compatible S7DR directory loader or a reviewed mapping from directory offsets to the FM-1 storage API. Keep the mapping abstract until the storage layout is owner-approved.

## 5. Control-event routing still required

Before audible integration:
- Local 27-key Note On/Off must enqueue bounded engine commands or use a reviewed equivalent. Preserve captured MIDI channel/note ownership across key release and octave/part changes.
- Incoming MIDI Note On/Off must be routed to the same engine, not merely displayed or discarded.
- Backup-stop, all-notes-off and panic paths must release all engine voices and page pins, including release-tail policy.
- Sample selection must resolve to a validated G3 descriptor (generation/sample ID/page range); there is no direct mapping from the current eight NULL contiguous boot slots to G3 descriptors.
- Queue-full and page-miss behaviour must remain bounded and observable.

G3 currently exposes direct note-on/off APIs, while the older runtime provides a main-loop command queue. A dedicated G3 command dispatcher may be required to preserve the established ISR ownership rule. Do not call G3 voice-mutating APIs directly from main-loop MIDI/key handlers if those calls race the audio ISR. The existing G3 queue is specifically for page requests, not note commands.

## 6. Integration risks and acceptance gates

1. **Second-engine RAM duplication:** quantify and remove or justify the legacy contiguous runtime before claiming RAM fit.
2. **Directory and sample source:** implement and validate S7DR loading and logical-offset storage reads; no physical address assumptions.
3. **Note-command concurrency:** design a bounded SPSC command path for main-loop events to the audio ISR, or otherwise prove a safe ownership model. The page-request queue is not that command path.
4. **Pre-IRQ readiness:** guarantee all G3 objects and immutable descriptors are ready before the first ALNK0 callback.
5. **Main-loop service budget:** measure worst-case storage read, CRC, cache copy, eviction and retry work; the eight-attempt bound is not a time bound.
6. **Full application linker map:** link the actual application with G3 and all required dependencies; report section totals and remaining RAM margin.
7. **Full stack path:** include interrupt entry/exit, callback caller, G3 render call chain, and storage adapter/consumer call chain.
8. **Physical timing:** measure the actual non-silent callback on FM-1, with timer-read overhead calibration and worst-case voice/page pressure.
9. **Playback continuity:** verify storage latency, page service latency, underruns, failure recovery and sustained playback on hardware.

## 7. Recommended next implementation sequence

1. Create a dedicated integration branch from a reviewed common base; do not merge the diverged G3 and platform branches wholesale.
2. Port/reconcile only the platform pre-IRQ hook and app scaffold changes required to build the candidate application.
3. Add a compile/link-only integration target that instantiates the G3 static objects and calls the real G3 render function from a retained callback symbol, while keeping output muted and the storage adapter non-operational.
4. Generate the complete linker map, symbol closure, section audit and stack-usage report for that integrated ELF.
5. Add and test the main-loop storage adapter and command-routing design separately.
6. Only after owner review, create a diagnostic activation build. Physical flash and playback remain separate explicit approvals.

## 8. Evidence boundary

The G3 branch's exact-head host and isolated PI32v2 workflows pass on `60297b0dbe3fc9157b65ced746fc6947f460217f` (Actions runs 52995893170 and 52995893215). This proves the G3 source tests and isolated object compilation/ABI evidence at that revision. It does not prove a linked FM-1 application, real storage, live ISR operation, WCET, or audible output.

No source in the candidate FM-1 application was changed by this audit. No branch was merged, no PR was created or retargeted, and no firmware was flashed.


## 9. Additional link dependency found

The G3 implementation reuses `s760_pcm_pitch_step()` from the existing contiguous PCM module. The isolated G3 PI32v2 workflow compiles the G3 translation unit and dependent page/cache/queue/directory units, but it does not compile and link `firmware/common/s760_pcm.c` into a final application ELF. Therefore, a real G3 application link must either:

- compile/link `s760_pcm.c` and confirm section garbage collection retains only the pitch-step helper and any truly required support; or
- move the shared pitch-step calculation into a small standalone module with its own parity tests, then link that module into both renderers.

Do not count the existing `s760_pcm_engine_t` as required runtime RAM merely because the shared pitch helper is linked. Conversely, do not claim link closure until the exact integrated ELF has no unresolved symbols and the retained sections are inspected.

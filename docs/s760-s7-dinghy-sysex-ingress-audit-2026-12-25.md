# S7 SysEx ingress audit — Dinghy platform

Date: 2026-12-25  
Repository: `zvenson/dinghy`  
Inspected upstream commit: `14cda7a85d867d9fce7fdc1359b811866cad360e`  
Status: **source-level feasibility established; no FM-1 adapter implemented; no target build or hardware validation**

## 1. Finding

The earlier conclusion that the normal application MIDI API cannot receive SysEx remains correct:

- `midi_get(&status, &d1, &d2)` returns channel messages and selected realtime clock/transport messages.
- The Dinghy API explicitly says SysEx is consumed by the platform updater and does not reach `midi_get()`.
- The FM-1 TRS MIDI parser (`midi_uart.c`) explicitly drops SysEx.

However, the pinned Dinghy source exposes an internal, single-translation-unit transport seam used by its backup feature:

- `usb.c` assembles complete USB-MIDI SysEx messages into a bounded `sx_frame[640]` buffer.
- `ota_frame_get(&p, &n)` returns one pending frame's 7-bit body, excluding F0/F7.
- `ota_frame_done()` releases that frame.
- `ota_wire_send(p, n)` queues one complete F0..F7 reply for USB-MIDI transmission.
- These functions are static implementation details in the same translation unit, not a documented public API. `platform.c` includes `usb.c`; the normal Dinghy build defines `FELUCCA_OTA 1`.

This is a plausible USB-only ingress/egress seam for S7, subject to pinning and re-auditing the exact platform revision. It does not provide TRS SysEx.

## 2. Critical dispatch requirement

The raw frame seam is **not safe to poll directly from the app**.

The platform's `platform_poll()` calls `ota_service()`. The updater service calls `ota_take()`, which consumes a pending frame before deciding whether it is an updater command. If the S7 app polls `ota_frame_get()` first and the frame is not S7, it has already removed an unrelated SysEx message from the updater's queue; there is no public push-back/peek operation. Conversely, if the app does not poll first, `ota_service()` consumes and drops non-updater SysEx frames.

Therefore a safe integration needs a **single-owner dispatcher hook inside the platform's existing OTA service path**, not a second consumer:

1. Add a narrowly scoped application callback (compile-time hook) at the point where `ota_service()` has acquired one complete SysEx frame but before the updater decoder consumes it.
2. The hook receives the body (7-bit bytes, excluding F0/F7) and returns “claimed” only for the exact S7 prefix `7D 53 37`.
3. If claimed, the platform releases the frame once and does not pass it to `ota_take()`; the app reconstructs F0/F7, calls `s760_s7_handle()`, and sends any complete reply via `ota_wire_send()`.
4. If not claimed, the hook leaves ownership untouched and the existing updater path processes the frame exactly as before.
5. The hook must be disabled while the updater is in an active install session; updater ownership takes precedence.
6. Keep the existing UBOOT and M-UPGRADE special commands unchanged. Add regression tests proving those requests still reach the updater unchanged.

The USB collector is single-frame, stop-and-wait: while `sx_ready` is set, another SysEx frame is not collected. This aligns with the S7 uploader's request/ACK sequence, but queue-full, disconnect, timeout, malformed-packet, and reply-loss cases still require dedicated transport tests.

The TRS MIDI parser explicitly drops SysEx, so this path is USB-only. The backup feature (`kit_backup.h`) consumes the same private OTA frame seam, but its `DY`/`OB` tags and address-bearing erase/write protocol are not S7 and must not be reused. If backup support is enabled in the S-760 build, it must share the same dispatcher rather than polling the frame queue independently.

The updater's special `F0 22 24 35 7F F7` request is distinct from S7's `F0 7D 53 37 ... F7` prefix. Do not route updater commands into S7 or modify updater ownership.

## 3. S7 frame adaptation

The S7 core contract requires a complete MIDI SysEx message including F0/F7. Dinghy's `ota_frame_get()` supplies only the body. The adapter must therefore add the two boundary bytes and check:

- body length plus two does not exceed `S760_S7_FRAME_MAX` (256);
- every body byte is 7-bit clean;
- the message starts with F0 and ends with F7 after reconstruction;
- no untrusted frame can overrun the local message or reply buffer.

Dinghy's USB frame buffer is 640 bytes, larger than S7's 256-byte core limit. Do not raise the S7 limit merely to match the platform buffer.

## 4. Potential storage adapter — not approved or implemented

Dinghy's documented app storage abstraction has `slot_save(i, p, n)` and `slot_load(i, p, n)`, eight slots, and a 16 KiB record with a 12-byte header. Its payload limit is 16,372 bytes, exactly S7's `S760_S7_SLOT_PAYLOAD_MAX`.

The S7 image also has a 12-byte header. In principle, an adapter could validate the S7 image, pass only `image + 12` and the validated payload length to `slot_save()`, then call `slot_load()` and compare the payload for readback. This avoids hardcoding a flash address in the S7 adapter and lets Dinghy's platform storage layer own the physical mapping.

Important blockers before that approach can be accepted:

- Dinghy's default `STORE_MAGIC` is `0x59474E44` ("DNGY"), while S7 uses `0x30363753` ("S760"). The target build must deliberately set the S-760 store identity so the platform-generated slot header matches S7's expected record magic. This must be compile-time verified, not assumed.
- The exact Dinghy `store.h`, `fm1_flash_map.h`, target board revision, JEDEC ID and linker/flash layout must be reviewed together. Do not copy the historical address map into this project as an approval.
- Dinghy's `slot_save()` erases four sectors. The platform source documents roughly 50 ms per sector with interrupts disabled. A four-sector save can therefore disrupt audio for a substantial interval. The S7 quiesce/restore callbacks must establish a proven safe state for the audio engine and input admission before this is used.
- `s760_voices_silent()` in the current app is a silent-engine placeholder. It is not a valid quiescence implementation.
- No target compile, RAM/linker budget, physical write, readback, power-loss, or playback test has been performed.

## 5. Exact upstream evidence

All files below were fetched from the same upstream commit `14cda7a85d867d9fce7fdc1359b811866cad360e`:

| File | Blob SHA |
|---|---|
| `firmware/src/platform.c` | `dbd8b685ab01dc92ef6571293851ec9c42795677` |
| `firmware/src/usb.c` | `42b0f36761d96b684cb17a925ed514d306f68e73` |
| `firmware/src/ota.c` | `70996a9c15560ce8fa318d335e3a057791aa2e63` |
| `firmware/src/kit_backup.h` | `9a4d854380ef546ddff2ce0b8b10c1bab583f893` |
| `firmware/src/store.h` | `f26deb96cdbe4196ec84a1577323c4572daa3170` |
| `docs/API.md` | `e04813ccb3760789701a80cea106bb3e0dff3038` |

Relevant source facts:

- `platform.c` sets `FELUCCA_OTA 1` and includes `usb.c`.
- `usb.c` owns the USB SysEx collector and the static `ota_frame_get`, `ota_frame_done`, and `ota_wire_send` functions.
- `kit_backup.h` consumes the same OTA frame seam for its own tagged backup protocol; it is not the S7 protocol and its address-bearing erase/write commands must not be reused.
- `store.h` defines the platform's logical slot abstraction and storage bounds.
- `docs/API.md` documents that SysEx does not reach `midi_get()`.

## 6. Next implementation slice

Proceed only on the dedicated S-760 work branch:

1. Specify and review the minimal OTA-service dispatch hook so S7 can claim only its own prefix while non-S7 and updater messages remain owned by the existing updater path.
2. Add a transport-only adapter behind that hook; reconstruct bounded S7 messages and keep flash callbacks unset/fail-closed.
3. Add host tests for HELLO request/reply, malformed/oversized frames, non-S7 passthrough, updater-command non-interference, active-updater suppression, queue-full and send failure.
3. Keep the S7 storage callbacks unset / fail-closed in this slice. No COMMIT may report success without a real approved writer.
4. Separately review the `slot_save/slot_load` route, store identity, quiescence and audio interruption. Do not implement flash writes until that review and target evidence are complete.

No merge, firmware flash, physical flash write, license change, or claim of hardware validation is authorized by this audit.

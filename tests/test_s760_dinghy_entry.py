#!/usr/bin/env python3
"""Static contract test for the external Dinghy single-TU entry wrapper."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
entry = (root / "firmware/fm1/s760_dinghy_entry.c").read_text()
app = (root / "firmware/fm1/s760_fm1_app.c").read_text()
workflow = (root / ".github/workflows/s760-pcm-host-tests.yml").read_text()

assert entry.index("#define STORE_MAGIC 0x30363753u") < entry.index("#include S760_DINGHY_PLATFORM_SOURCE")
assert "STORE_MAGIC != 0x30363753u" in entry
assert entry.index("#define LCD_IDLE s760_lcd_idle_hook") < entry.index("#include S760_DINGHY_PLATFORM_SOURCE")
assert entry.index("#include S760_DINGHY_PLATFORM_SOURCE") < entry.index('#include "s760_fm1_app.c"')
assert "if (s760_lcd_idle_allowed())" in entry
assert "s760_midi_drain();" in entry
assert "platform_poll" not in entry
assert "midi_send" not in entry
assert "static void s760_lcd_idle_hook(void);" in entry
assert "static int s760_lcd_idle_allowed(void)" in app
assert "static void s760_midi_drain(void)" in app
assert "LCD_IDLE" in workflow or "s760_dinghy_entry.c" in workflow

loader = (root / "firmware/fm1/s760_dinghy_slot_loader.inc").read_text()
assert '#if defined(S760_DINGHY_PLATFORM_SOURCE)' in app
assert '#include "s760_dinghy_slot_loader.inc"' in app
assert "if (!flash_ok || slot_index >= NSLOT)" in loader
assert "st_read(slot_offset, outer_header, sizeof outer_header)" in loader
assert "SLOT_MAGIC ^ STORE_MAGIC" in loader
assert "slot_load(slot_index, staging_payload, payload_length)" in loader
assert "s760_sample_bank_finish_load" in loader
assert "!s760_pcm_queue_is_empty(&s760_pcm_queue) || !s760_voices_silent()" in loader
assert "s760_sample_bank_commit" in loader
assert "s760_load_sample_slot(" in loader

loader_test = (root / "tests/s760_dinghy_slot_loader_test.c").read_text()
runner = (root / "tests/run_s760_pcm_tests.sh").read_text()
assert "S-760 mocked Dinghy slot-loader end-to-end tests: PASS" in loader_test
assert "mock_header_read_fails" in loader_test
assert "mock_slot_load_fails" in loader_test
assert "assert_active_unchanged" in loader_test
assert "s760_dinghy_slot_loader_test.c" in runner
print("S-760 Dinghy entry and slot-loader contracts: PASS")

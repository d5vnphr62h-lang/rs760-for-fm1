#!/usr/bin/env python3
"""Apply the narrowly scoped G2 diagnostic overlay to the pinned Dinghy tree."""
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()
dinghy = root / "firmware/src/dinghy.c"
platform = root / "firmware/src/platform.c"

def replace_once(path: Path, old: str, new: str) -> None:
    data = path.read_text()
    count = data.count(old)
    if count != 1:
        raise SystemExit(f"{path}: expected exactly one patch anchor, found {count}: {old[:90]!r}")
    path.write_text(data.replace(old, new, 1))

replace_once(
    dinghy,
    '#define LCD_MIRROR 1                            /* what is painted also goes to FM-1 Mirror: kit_mirror.h */\n',
    '#ifndef S760_DIAGNOSTIC_APP\n'
    '#define LCD_MIRROR 1                            /* what is painted also goes to FM-1 Mirror: kit_mirror.h */\n'
    '#endif\n',
)

replace_once(
    dinghy,
    '#include "platform.c"\n#if BOARD_SMK37\n',
    '#include "platform.c"\n#ifdef S760_DIAGNOSTIC_APP\n'
    '#include "s760_g2_diagnostic_app.inc"\n'
    '#else\n'
    '#if BOARD_SMK37\n',
)
with dinghy.open("a") as f:
    f.write("\n#endif /* S760_DIAGNOSTIC_APP */\n")

replace_once(
    platform,
    'static volatile uint8_t in_audio;\nvoid fm1_timer5_irq(void)\n',
    'static volatile uint8_t in_audio;\n'
    '#ifdef S760_DIAGNOSTIC_APP\n'
    'volatile uint32_t s760_diag_timer5_entries;\n'
    'volatile uint32_t s760_diag_timer5_during_audio;\n'
    '#endif\n'
    'void fm1_timer5_irq(void)\n',
)
replace_once(
    platform,
    '    fm1_timer5_ack();\n    fm1_input_tick();\n',
    '    fm1_timer5_ack();\n'
    '#ifdef S760_DIAGNOSTIC_APP\n'
    '    s760_diag_timer5_entries++;\n'
    '#endif\n'
    '    fm1_input_tick();\n',
)
replace_once(
    platform,
    '    if (in_audio) {\n        if (usb_due)\n',
    '    if (in_audio) {\n'
    '#ifdef S760_DIAGNOSTIC_APP\n'
    '        s760_diag_timer5_during_audio++;\n'
    '#endif\n'
    '        if (usb_due)\n',
)
print("G2 diagnostic overlay applied; startup and ISR ownership remain in Dinghy platform.c")

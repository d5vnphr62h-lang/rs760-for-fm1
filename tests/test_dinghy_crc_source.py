#!/usr/bin/env python3
"""Compile and test the exact CRC32 routine from the pinned Dinghy platform.c."""
from pathlib import Path
import re
import subprocess
import tempfile
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: test_dinghy_crc_source.py <pinned-dinghy-root>")

platform = Path(sys.argv[1]) / "firmware/src/platform.c"
source = platform.read_text()
match = re.search(
    r"static uint32_t crc32\\(const uint8_t \\*p, uint32_t n\\)\\s*\\{.*?\\n\\}",
    source,
    re.S,
)
if not match:
    raise SystemExit("could not locate pinned Dinghy crc32 implementation")

area_load = source[source.find("static int area_load"):source.find("static int area_save")]
slot_load = source[source.find("static int slot_load"):source.find("static int slot_save")]
if "crc32(p, n) == h[2]" not in area_load:
    raise SystemExit("Dinghy area_load no longer verifies the payload CRC")
if "SLOT_MAGIC ^ STORE_MAGIC" not in slot_load or "area_load(" not in slot_load:
    raise SystemExit("Dinghy slot_load no longer routes through the CRC-checked area_load")

harness = r"""
#include <stdint.h>
#include <stdio.h>
""" + match.group(0) + r"""
int main(void)
{
    static const uint8_t standard[] = "123456789";
    static const uint8_t binary[] = {0x00, 0x01, 0x7f, 0x80, 0xfe, 0xff};
    if (crc32((const uint8_t *)"", 0u) != 0x00000000u) return 1;
    if (crc32(standard, 9u) != 0xCBF43926u) return 2;
    if (crc32(binary, (uint32_t)sizeof binary) != 0xF9F600E7u) return 3;
    puts("Pinned Dinghy CRC32 source tests: PASS");
    return 0;
}
"""

with tempfile.TemporaryDirectory(prefix="s760-dinghy-crc-") as tmp:
    c_file = Path(tmp) / "crc_test.c"
    exe = Path(tmp) / "crc_test"
    c_file.write_text(harness)
    subprocess.run(
        ["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", str(c_file), "-o", str(exe)],
        check=True,
    )
    subprocess.run([str(exe)], check=True)

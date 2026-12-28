#!/usr/bin/env python3
"""Golden S7DR byte-vector parity between Python construction and C parser."""
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = struct.Struct("<4sHHHHIII")
SAMPLE = struct.Struct("<IIIIIIIBbH")
PAGE = struct.Struct("<IIIIHHII")


def make_vector():
    sample = SAMPLE.pack(42, 0, 2, 513, 44100, 100, 500, 60, 0, 1)
    page0 = PAGE.pack(42, 0, 0, 0, 512, 0, 1024, 0x11111111)
    page1 = PAGE.pack(42, 1, 512, 1024, 1, 0, 2, 0x22222222)
    records = sample + page0 + page1
    header = HEADER.pack(b"S7DR", 1, 24, 1, 32, 2, 24 + len(records), zlib.crc32(records))
    return header + records


def main():
    vector = make_vector()
    with tempfile.TemporaryDirectory(prefix="s760-s7dr-") as tmp:
        tmp = Path(tmp)
        exe = tmp / "s7dr_bridge"
        blob = tmp / "directory.bin"
        subprocess.run([
            "cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2",
            str(ROOT / "tests/s760_sample_directory_bridge.c"),
            str(ROOT / "firmware/common/s760_sample_directory.c"),
            "-o", str(exe),
        ], check=True)
        blob.write_bytes(vector)
        result = subprocess.run([str(exe), str(blob)], check=True, capture_output=True, text=True)
        if result.stdout.strip() != "OK 1 2 42 513 512":
            raise SystemExit(f"unexpected C parser result: {result.stdout!r}")
    print("S7DR Python/C golden-vector parity: PASS")


if __name__ == "__main__":
    main()

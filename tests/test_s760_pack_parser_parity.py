#!/usr/bin/env python3
"""Cross-language regression: Python slot packer output is consumed by C parser."""
import io
import struct
import subprocess
import tempfile
import wave
import zlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

from s760_sample_pack import (
    DEFAULT_STORE_MAGIC, SLOT_HEADER_BYTES, SLOT_MAGIC, build_slot_image,
)

ROOT = Path(__file__).resolve().parents[1]
EXPECTED_PCM = struct.pack("<hhhh", 0x1234, -292, 1, -32768)


def make_wav():
    stream = io.BytesIO()
    with wave.open(stream, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(44100)
        wav.writeframes(EXPECTED_PCM)
    return stream.getvalue()


def sample():
    return {
        "index": 7, "directory_name": "Synthetic parity fixture",
        "wav": "synthetic.wav", "bytes": len(EXPECTED_PCM), "frames": 4,
        "original_key_midi": 60, "loop_mode_raw": 0,
        "start_point_24_8": 0, "sustain_loop_start_24_8": 0,
        "sustain_loop_end_24_8": 0, "release_loop_start_24_8": 0,
        "release_loop_end_24_8": 0,
    }


def main():
    image, _ = build_slot_image(7, sample(), make_wav())
    magic, length, crc = struct.unpack_from("<III", image)
    if magic != (SLOT_MAGIC ^ DEFAULT_STORE_MAGIC):
        raise SystemExit("outer record magic mismatch")
    if length <= 0 or length > len(image) - SLOT_HEADER_BYTES:
        raise SystemExit("outer record length invalid")
    payload = image[SLOT_HEADER_BYTES:SLOT_HEADER_BYTES + length]
    if (zlib.crc32(payload) & 0xFFFFFFFF) != crc:
        raise SystemExit("outer record CRC mismatch")

    with tempfile.TemporaryDirectory(prefix="s760-pack-parser-") as tmp:
        tmp = Path(tmp)
        bridge = tmp / "s7pg_bridge"
        payload_file = tmp / "payload.bin"
        bad_crc_image = bytearray(image)
        bad_crc_image[SLOT_HEADER_BYTES + 44] ^= 0x01
        bad_payload = bytes(bad_crc_image[SLOT_HEADER_BYTES:SLOT_HEADER_BYTES + length])
        if (zlib.crc32(bad_payload) & 0xFFFFFFFF) == crc:
            raise SystemExit("negative CRC fixture unexpectedly validated")

        payload_file.write_bytes(payload)
        subprocess.run([
            "cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic",
            "-O2", str(ROOT / "tests/s760_sample_pack_parser_bridge.c"),
            str(ROOT / "firmware/common/s760_sample_slot.c"),
            "-o", str(bridge),
        ], check=True)
        subprocess.run([str(bridge), str(payload_file)], check=True)

    print("S7PG outer header/CRC and cross-language parity: PASS")


if __name__ == "__main__":
    main()

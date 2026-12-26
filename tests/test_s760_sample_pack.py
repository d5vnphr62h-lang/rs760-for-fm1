import io
import json
import struct
import sys
import tempfile
import unittest
import wave
import zipfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from s760_sample_pack import (  # noqa: E402
    DEFAULT_STORE_MAGIC,
    PAGE_HEADER,
    SLOT_BYTES,
    SLOT_HEADER_BYTES,
    SLOT_MAGIC,
    PackError,
    build_bank,
    build_slot_image,
)


def make_wav(frames=4, channels=1, width=2, rate=44100):
    raw = bytes(frames * channels * width)
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wav:
        wav.setnchannels(channels)
        wav.setsampwidth(width)
        wav.setframerate(rate)
        wav.writeframes(raw)
    return buf.getvalue()


def sample_record(index=7, frames=4):
    return {
        "index": index,
        "directory_name": "Test sample",
        "wav": "test.wav",
        "bytes": frames * 2,
        "frames": frames,
        "original_key_midi": 60,
        "loop_mode_raw": 0,
        "start_point_24_8": 0,
        "sustain_loop_start_24_8": 0,
        "sustain_loop_end_24_8": 0,
        "release_loop_start_24_8": 0,
        "release_loop_end_24_8": 0,
    }


class SamplePackTests(unittest.TestCase):
    def test_slot_record_has_platform_header_crc_and_page_metadata(self):
        sample = sample_record()
        image, summary = build_slot_image(7, sample, make_wav())
        self.assertEqual(len(image), SLOT_BYTES)

        outer_magic, payload_len, crc = struct.unpack_from("<III", image)
        self.assertEqual(outer_magic, SLOT_MAGIC ^ DEFAULT_STORE_MAGIC)
        payload = image[SLOT_HEADER_BYTES:SLOT_HEADER_BYTES + payload_len]
        self.assertEqual(zlib.crc32(payload) & 0xFFFFFFFF, crc)

        fields = PAGE_HEADER.unpack_from(payload)
        self.assertEqual(fields[0], b"S7PG")
        self.assertEqual(fields[1], 1)
        self.assertEqual(fields[2], 0)  # PCM16_LE
        self.assertEqual(fields[3], 7)
        self.assertEqual(fields[4], 44100)
        self.assertEqual(fields[5], 4)
        self.assertEqual(fields[-1], 8)
        self.assertEqual(summary["payload_bytes"], payload_len)

    def test_rejects_sample_that_exceeds_one_slot(self):
        sample = sample_record(frames=8200)
        sample["bytes"] = 8200 * 2
        with self.assertRaises(PackError):
            build_slot_image(7, sample, make_wav(frames=8200))


    def test_rejects_raw_loop_fields_outside_sample_frame_range(self):
        sample = sample_record(frames=4)
        sample["sustain_loop_end_24_8"] = 5 << 8
        with self.assertRaises(PackError):
            build_slot_image(7, sample, make_wav(frames=4))

        sample = sample_record(frames=4)
        sample["start_point_24_8"] = -1
        with self.assertRaises(PackError):
            build_slot_image(7, sample, make_wav(frames=4))

    def test_rejects_stereo_and_non_pcm16(self):
        sample = sample_record(frames=4)
        with self.assertRaises(PackError):
            build_slot_image(7, sample, make_wav(channels=2))
        with self.assertRaises(PackError):
            build_slot_image(7, sample, make_wav(width=1))

    def test_builds_zip_with_bounded_slot_images(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            wav_zip = root / "source.zip"
            manifest_path = root / "manifest.json"
            output = root / "test.s7bank"
            sample = sample_record()
            manifest_path.write_text(json.dumps({"samples": [sample]}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("folder/test.wav", make_wav())

            result = build_bank(manifest_path, wav_zip, [7], output)
            self.assertEqual(result["slots_used"], 1)
            with zipfile.ZipFile(output, "r") as bank:
                self.assertEqual(len(bank.read("slots/slot_00.bin")), SLOT_BYTES)
                meta = json.loads(bank.read("bank.json"))
                self.assertEqual(meta["samples"][0]["sample_index"], 7)

    def test_rejects_more_than_eight_or_duplicate_indices(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            manifest_path = root / "manifest.json"
            wav_zip = root / "source.zip"
            output = root / "out.s7bank"
            manifest_path.write_text(json.dumps({"samples": []}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w"):
                pass
            with self.assertRaises(PackError):
                build_bank(manifest_path, wav_zip, list(range(9)), output)
            with self.assertRaises(PackError):
                build_bank(manifest_path, wav_zip, [1, 1], output)


if __name__ == "__main__":
    unittest.main()

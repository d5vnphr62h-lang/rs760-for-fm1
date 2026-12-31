import io
import json
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from s760_paged_sample_pack import (  # noqa: E402
    DIRECTORY_HEADER,
    PAGE_ENTRY,
    SAMPLE_ENTRY,
    PackError,
    build_paged_bank,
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


def sample_record(index, wav_name, frames):
    return {
        "index": index,
        "directory_name": f"Sample {index}",
        "wav": wav_name,
        "bytes": frames * 2,
        "frames": frames,
        "original_key_midi": 60 + (index % 12),
        "fine_tune_cents": -7,
        "loop_mode_raw": 1,
        "start_point_24_8": 0,
        "sustain_loop_start_24_8": 0,
        "sustain_loop_end_24_8": frames << 8,
        "release_loop_start_24_8": 0,
        "release_loop_end_24_8": 0,
    }


class PagedSamplePackTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._temp = tempfile.TemporaryDirectory()
        cls.validator = Path(cls._temp.name) / "s760_paged_directory_validate"
        subprocess.run(
            [
                "cc",
                "-std=c99",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-pedantic",
                "-O2",
                "-I",
                str(ROOT / "firmware/common"),
                str(ROOT / "tests/s760_paged_directory_validate.c"),
                str(ROOT / "firmware/common/s760_sample_directory.c"),
                "-o",
                str(cls.validator),
            ],
            check=True,
            cwd=ROOT,
        )

    @classmethod
    def tearDownClass(cls):
        cls._temp.cleanup()

    def test_builds_paged_bundle_accepted_by_firmware_c_parser(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            manifest_path = root / "manifest.json"
            wav_zip = root / "source.zip"
            output = root / "test.s7paged"
            samples = [
                sample_record(7, "seven.wav", 513),
                sample_record(2, "two.wav", 3),
            ]
            manifest_path.write_text(json.dumps({"samples": samples}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("source/seven.wav", make_wav(frames=513))
                archive.writestr("source/two.wav", make_wav(frames=3))

            result = build_paged_bank(manifest_path, wav_zip, [7, 2], output)
            self.assertEqual(result["sample_count"], 2)
            self.assertEqual(result["page_count"], 3)
            self.assertEqual(result["page_payload_bytes"], 1032)
            self.assertEqual(
                result["storage_offset_base"],
                "byte offset 0 at the start of pages.pcm",
            )
            self.assertEqual(
                result["physical_storage_mapping"],
                "not defined; adapter integration required",
            )

            with zipfile.ZipFile(output, "r") as bank:
                directory = bank.read("directory.s7dr")
                pages = bank.read("pages.pcm")
                meta = json.loads(bank.read("bank.json"))

            fields = DIRECTORY_HEADER.unpack_from(directory)
            self.assertEqual(fields[0], b"S7DR")
            self.assertEqual(fields[1], 1)
            self.assertEqual(fields[2], 24)
            self.assertEqual(fields[3], 2)
            self.assertEqual(fields[4], 32)
            self.assertEqual(fields[5], 3)
            self.assertEqual(fields[6], len(directory))
            self.assertEqual(
                fields[7],
                zlib.crc32(directory[24:]) & 0xFFFFFFFF,
            )

            sample0 = SAMPLE_ENTRY.unpack_from(directory, 24)
            sample1 = SAMPLE_ENTRY.unpack_from(directory, 24 + 32)
            self.assertEqual(sample0[0], 3)  # source index 2 + 1
            self.assertEqual(sample1[0], 8)  # source index 7 + 1
            self.assertEqual(sample0[2], 1)
            self.assertEqual(sample1[2], 2)
            self.assertEqual(sample1[8], -7)
            self.assertEqual(sample1[9], 0)  # G3 v1 loop flag disabled
            self.assertEqual(sample1[5:7], (0, 0))

            page_base = 24 + 2 * 32
            page0 = PAGE_ENTRY.unpack_from(directory, page_base)
            page1 = PAGE_ENTRY.unpack_from(directory, page_base + 28)
            page2 = PAGE_ENTRY.unpack_from(directory, page_base + 56)
            self.assertEqual(page0[:7], (3, 0, 0, 0, 3, 0, 6))
            self.assertEqual(page1[:7], (8, 0, 0, 6, 512, 0, 1024))
            self.assertEqual(page2[:7], (8, 1, 512, 1030, 1, 0, 2))
            self.assertEqual(page0[7], zlib.crc32(pages[0:6]) & 0xFFFFFFFF)
            self.assertEqual(page1[7], zlib.crc32(pages[6:1030]) & 0xFFFFFFFF)
            self.assertEqual(page2[7], zlib.crc32(pages[1030:1032]) & 0xFFFFFFFF)
            self.assertEqual(len(pages), 1032)
            self.assertEqual(meta["samples"][1]["loop_playback"], "disabled in G3 v1")

            directory_path = root / "directory.s7dr"
            directory_path.write_bytes(directory)
            checked = subprocess.run(
                [str(self.validator), str(directory_path)],
                check=True,
                capture_output=True,
                text=True,
            )
            self.assertIn("S7DR C parser: PASS samples=2 pages=3", checked.stdout)

    def test_rejects_more_than_64_samples(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            manifest_path = root / "manifest.json"
            wav_zip = root / "source.zip"
            output = root / "out.s7paged"
            samples = [sample_record(i, "one.wav", 1) for i in range(65)]
            manifest_path.write_text(json.dumps({"samples": samples}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w"):
                pass
            with self.assertRaises(PackError):
                build_paged_bank(manifest_path, wav_zip, list(range(65)), output)

    def test_rejects_more_than_512_pages(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            manifest_path = root / "manifest.json"
            wav_zip = root / "source.zip"
            output = root / "out.s7paged"
            frames = 512 * 512 + 1
            sample = sample_record(0, "large.wav", frames)
            manifest_path.write_text(json.dumps({"samples": [sample]}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("large.wav", make_wav(frames=frames))
            with self.assertRaises(PackError):
                build_paged_bank(manifest_path, wav_zip, [0], output)

    def test_rejects_stereo_source(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            manifest_path = root / "manifest.json"
            wav_zip = root / "source.zip"
            output = root / "out.s7paged"
            sample = sample_record(0, "stereo.wav", 4)
            manifest_path.write_text(json.dumps({"samples": [sample]}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("stereo.wav", make_wav(frames=4, channels=2))
            with self.assertRaises(PackError):
                build_paged_bank(manifest_path, wav_zip, [0], output)

    def test_rejects_duplicate_selected_indices(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            manifest_path = root / "manifest.json"
            wav_zip = root / "source.zip"
            output = root / "out.s7paged"
            manifest_path.write_text(json.dumps({"samples": []}), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w"):
                pass
            with self.assertRaises(PackError):
                build_paged_bank(manifest_path, wav_zip, [1, 1], output)


if __name__ == "__main__":
    unittest.main()

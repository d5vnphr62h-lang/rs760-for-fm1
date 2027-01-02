import hashlib
import json
import struct
import tempfile
import unittest
import wave
import zipfile
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from s760_cdrom_extract import (
    BLOCK, CLUSTER_BYTES, DATA_BLOCK, FAT_BLOCK, SAMPLE_DIR_BLOCK,
    SAMPLE_PARAM_BLOCK, ExtractionError, extract_image,
)


def make_image(frames=4, cluster_count=1, fat_next=0xFFF8, stale_param_name=True):
    fs_blocks = DATA_BLOCK + cluster_count * 18
    image = bytearray(fs_blocks * BLOCK)
    image[4:14] = b"S770 MR25A"
    struct.pack_into("<I", image, 0x110, fs_blocks)
    struct.pack_into("<H", image, 0x11C, 1)

    directory = SAMPLE_DIR_BLOCK * BLOCK
    name = b"TEST:Sample\x7fL".ljust(16, b" ")
    image[directory:directory + 16] = name
    image[directory + 16] = 0x44
    struct.pack_into("<H", image, directory + 22, 64)  # directory ID, not ordinal
    struct.pack_into("<HH", image, directory + 28, 2, cluster_count)

    params = SAMPLE_PARAM_BLOCK * BLOCK
    parameter_name = b"OLD:STALE NAME".ljust(16, b" ") if stale_param_name else name
    image[params:params + 16] = parameter_name
    struct.pack_into("<IIIII", image, params + 16, 0, 256, frames << 8, 0, 0)
    image[params + 44] = 1
    image[params + 45] = 60

    fat = FAT_BLOCK * BLOCK
    struct.pack_into("<H", image, fat + 2 * 2, fat_next)
    pcm = struct.pack("<4h", 1, -2, 3, -4)
    data = DATA_BLOCK * BLOCK
    image[data:data + len(pcm)] = pcm
    return image, pcm


class CdromExtractTests(unittest.TestCase):
    def test_extracts_numbered_wav_and_manifest(self):
        image, pcm = make_image()
        with tempfile.TemporaryDirectory() as td:
            out, archive = Path(td) / "wav", Path(td) / "bank.zip"
            digest = hashlib.sha256(image).hexdigest()
            manifest = extract_image(image, "CDROM2.iso", digest, out, 44100, archive)
            filename = "001_TEST_Sample_L.wav"
            with wave.open(str(out / filename), "rb") as wav:
                self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()),
                                 (1, 2, 44100, 4))
                self.assertEqual(wav.readframes(4), pcm)
            sample = manifest["samples"][0]
            self.assertEqual((sample["index"], sample["directory_id"]), (0, 64))
            self.assertEqual(sample["directory_name"], "TEST:Sample\x7fL")
            self.assertEqual(sample["wav"], filename)
            self.assertEqual(sample["original_key_midi"], 60)
            self.assertEqual(sample["loop_mode_raw"], 1)
            self.assertTrue(sample["sample_rate_is_assumed"])
            self.assertEqual(manifest["source"]["sha256"], digest)
            with zipfile.ZipFile(archive) as z:
                self.assertIn(filename, z.namelist())
                self.assertEqual(json.loads(z.read("manifest.json"))["counts"]["samples"], 1)

    def test_directory_name_wins_when_parameter_name_is_stale(self):
        image, _ = make_image(stale_param_name=True)
        with tempfile.TemporaryDirectory() as td:
            manifest = extract_image(image, "fixture.iso", "0" * 64, Path(td) / "out")
            self.assertEqual(manifest["samples"][0]["directory_name"], "TEST:Sample\x7fL")

    def test_clamps_payload_to_declared_allocation(self):
        image, _ = make_image(frames=6000, cluster_count=1)
        with tempfile.TemporaryDirectory() as td:
            sample = extract_image(image, "fixture.iso", "0" * 64, Path(td) / "out")["samples"][0]
            self.assertTrue(sample["payload_clamped_to_allocation"])
            self.assertEqual(sample["bytes"], CLUSTER_BYTES)
            self.assertEqual(sample["frames"], CLUSTER_BYTES // 2)

    def test_rejects_chain_ending_before_declared_cluster_count(self):
        image, _ = make_image(cluster_count=2, fat_next=0xFFF8)
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaisesRegex(ExtractionError, "chain ends after 1 of 2"):
                extract_image(image, "fixture.iso", "0" * 64, Path(td) / "out")

    def test_rejects_chain_continuing_past_declared_cluster_count(self):
        image, _ = make_image(cluster_count=1, fat_next=3)
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaisesRegex(ExtractionError, "chain continues to 3"):
                extract_image(image, "fixture.iso", "0" * 64, Path(td) / "out")

    def test_rejects_non_mr25a_image(self):
        image, _ = make_image()
        image[4:14] = b"NOT A DISC!"
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaisesRegex(ExtractionError, "not a Roland"):
                extract_image(image, "fixture.iso", "0" * 64, Path(td) / "out")


if __name__ == "__main__":
    unittest.main()

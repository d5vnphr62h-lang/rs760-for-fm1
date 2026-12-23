from __future__ import annotations

import hashlib
import json
import tempfile
import unittest
import wave
from pathlib import Path

from tools.generate_revolution760_sources import (
    MAX_PCM_BYTES_PER_SLOT, SAMPLE_RATE, generate,
)


class Revolution760SourceTests(unittest.TestCase):
    def test_generates_five_original_slot_sized_pcm_sources(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = generate(Path(tmp))
            self.assertEqual(len(result["assets"]), 5)
            self.assertEqual(result["status"], "host_audition_source_only")
            for asset in result["assets"]:
                path = Path(tmp) / asset["file"]
                with wave.open(str(path), "rb") as wav:
                    self.assertEqual(wav.getnchannels(), 1)
                    self.assertEqual(wav.getsampwidth(), 2)
                    self.assertEqual(wav.getframerate(), SAMPLE_RATE)
                    self.assertEqual(wav.getnframes(), asset["frames"])
                self.assertLessEqual(asset["pcm_bytes"], MAX_PCM_BYTES_PER_SLOT)
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), asset["sha256"])

    def test_generation_is_deterministic(self):
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            a = generate(Path(first))
            b = generate(Path(second))
            self.assertEqual(
                [x["sha256"] for x in a["assets"]],
                [x["sha256"] for x in b["assets"]],
            )

    def test_manifest_is_written_and_explicitly_not_playable(self):
        with tempfile.TemporaryDirectory() as tmp:
            generate(Path(tmp))
            manifest = json.loads((Path(tmp) / "manifest.json").read_text(encoding="utf-8"))
            self.assertIn("not a playable preset", " ".join(manifest["warnings"]).lower())


if __name__ == "__main__":
    unittest.main()

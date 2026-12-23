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

    def test_generation_is_deterministic_including_manifest(self):
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            a = generate(Path(first))
            b = generate(Path(second))
            self.assertEqual(
                [x["sha256"] for x in a["assets"]],
                [x["sha256"] for x in b["assets"]],
            )
            self.assertEqual(
                (Path(first) / "manifest.json").read_bytes(),
                (Path(second) / "manifest.json").read_bytes(),
            )

    def test_manifest_is_written_and_explicitly_not_playable(self):
        with tempfile.TemporaryDirectory() as tmp:
            generate(Path(tmp))
            manifest = json.loads((Path(tmp) / "manifest.json").read_text(encoding="utf-8"))
            self.assertIn("not a playable preset", " ".join(manifest["warnings"]).lower())
            self.assertEqual(manifest["preset_id"], "REVOLUTION_760")
            self.assertEqual(manifest["object_graph"]["volume_id"], "REV760_VOLUME")
            self.assertEqual(manifest["object_graph"]["performance_id"], "REV760_PERF")

    def test_every_sample_resolves_through_partial_and_smt_slot(self):
        with tempfile.TemporaryDirectory() as tmp:
            manifest = generate(Path(tmp))
            graph = manifest["object_graph"]
            parts = {part["part_id"]: part for part in graph["parts"]}
            partials = {partial["partial_id"]: partial for partial in graph["partials"]}
            sample_ids = graph["sample_ids"]

            self.assertEqual(len(sample_ids), len(set(sample_ids)))
            self.assertEqual(len(partials), 5)
            for asset in manifest["assets"]:
                self.assertIn(asset["part_id"], parts)
                self.assertEqual(asset["patch_id"], parts[asset["part_id"]]["patch_id"])
                self.assertIn(asset["partial_id"], parts[asset["part_id"]]["partial_ids"])
                partial = partials[asset["partial_id"]]
                self.assertEqual(partial["patch_id"], asset["patch_id"])
                self.assertEqual(len(partial["smt_slots"]), 1)
                slot = partial["smt_slots"][0]
                self.assertEqual(slot["slot"], asset["smt_slot"])
                self.assertEqual(slot["sample_id"], asset["sample_id"])
                self.assertEqual(slot["channel_layout"], "mono")

    def test_each_partial_has_a_unique_bounded_smt_slot(self):
        with tempfile.TemporaryDirectory() as tmp:
            manifest = generate(Path(tmp))
            for partial in manifest["object_graph"]["partials"]:
                slots = [slot["slot"] for slot in partial["smt_slots"]]
                self.assertEqual(len(slots), len(set(slots)))
                self.assertTrue(all(0 <= slot < 4 for slot in slots))


if __name__ == "__main__":
    unittest.main()

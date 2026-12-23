from __future__ import annotations

import copy
import json
import unittest
from pathlib import Path

from tools.validate_signature_presets import ValidationError, validate

ROOT = Path(__file__).resolve().parents[1]


class SignaturePresetContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = json.loads((ROOT / "presets" / "signature-presets.v1.json").read_text(encoding="utf-8"))

    def test_approved_catalog_is_valid(self):
        validate(self.catalog)

    def test_duplicate_preset_id_is_rejected(self):
        data = copy.deepcopy(self.catalog)
        data["presets"][1]["id"] = data["presets"][0]["id"]
        with self.assertRaises(ValidationError):
            validate(data)

    def test_performance_must_reference_every_layer(self):
        data = copy.deepcopy(self.catalog)
        data["presets"][0]["performance"]["parts"].pop()
        with self.assertRaises(ValidationError):
            validate(data)

    def test_runtime_cannot_claim_playability(self):
        data = copy.deepcopy(self.catalog)
        data["presets"][0]["runtime_claims"]["playable"] = True
        with self.assertRaises(ValidationError):
            validate(data)

    def test_unreviewed_audio_asset_is_rejected(self):
        data = copy.deepcopy(self.catalog)
        data["presets"][0]["source_material"]["assets"].append("commercial-track.wav")
        with self.assertRaises(ValidationError):
            validate(data)

    def test_proposed_dsp_values_remain_non_executable(self):
        data = copy.deepcopy(self.catalog)
        data["presets"][0]["design_targets"][0]["implementation_status"] = "implemented"
        with self.assertRaises(ValidationError):
            validate(data)


if __name__ == "__main__":
    unittest.main()

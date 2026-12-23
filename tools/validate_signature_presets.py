#!/usr/bin/env python3
"""Validate the S-760 signature-preset design catalog using Python's stdlib.

This validates the deliberately limited design-metadata contract; it does not
validate executable DSP settings, firmware compatibility, or audio playback.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "presets" / "signature-presets.v1.json"
EXPECTED = {"REVOLUTION_760", "RUN_IN_BLACK", "WE_RUN_FREE"}
ID_RE = re.compile(r"^[A-Z][A-Z0-9_]{2,47}$")


class ValidationError(ValueError):
    pass


def validate(data: object) -> None:
    if not isinstance(data, dict) or set(data) != {"schema_version", "project", "status", "presets"}:
        raise ValidationError("catalog must contain exactly schema_version, project, status and presets")
    if data["schema_version"] != 1 or data["project"] != "roland-s760-fm1" or data["status"] != "design_only":
        raise ValidationError("unsupported schema/project/status")
    presets = data["presets"]
    if not isinstance(presets, list) or len(presets) != 3:
        raise ValidationError("exactly three preset records are required")

    seen_preset_ids: set[str] = set()
    seen_names: set[str] = set()
    for preset in presets:
        if not isinstance(preset, dict):
            raise ValidationError("each preset must be an object")
        required = {"id", "name", "status", "inspiration_scope", "performance", "layers",
                    "design_targets", "source_material", "runtime_claims", "acceptance"}
        if set(preset) != required:
            raise ValidationError(f"{preset.get('id', '<unknown>')}: unexpected or missing preset fields")
        pid, name = preset["id"], preset["name"]
        if not isinstance(pid, str) or not ID_RE.fullmatch(pid) or pid in seen_preset_ids:
            raise ValidationError("preset IDs must be unique stable identifiers")
        if not isinstance(name, str) or not name.strip() or name in seen_names:
            raise ValidationError("preset names must be non-empty and unique")
        seen_preset_ids.add(pid)
        seen_names.add(name)
        if preset["status"] != "design_only_not_playable":
            raise ValidationError(f"{pid}: runtime status must remain design_only_not_playable")

        perf = preset["performance"]
        if not isinstance(perf, dict) or set(perf) != {"id", "parts"}:
            raise ValidationError(f"{pid}: invalid Performance metadata")
        if not ID_RE.fullmatch(perf["id"]) or not isinstance(perf["parts"], list) or not perf["parts"]:
            raise ValidationError(f"{pid}: invalid Performance ID/Parts")
        layers = preset["layers"]
        if not isinstance(layers, list) or not layers:
            raise ValidationError(f"{pid}: at least one layer is required")
        layer_ids: set[str] = set()
        partial_ids: set[str] = set()
        for layer in layers:
            if not isinstance(layer, dict) or set(layer) != {"id", "role", "patch_id", "partial_ids", "notes"}:
                raise ValidationError(f"{pid}: invalid layer object")
            if not ID_RE.fullmatch(layer["id"]) or layer["id"] in layer_ids:
                raise ValidationError(f"{pid}: duplicate/invalid layer ID")
            if not ID_RE.fullmatch(layer["patch_id"]):
                raise ValidationError(f"{pid}: invalid Patch ID")
            if not isinstance(layer["partial_ids"], list) or not layer["partial_ids"]:
                raise ValidationError(f"{pid}: each Patch layer requires Partial references")
            if any(not isinstance(x, str) or not ID_RE.fullmatch(x) for x in layer["partial_ids"]):
                raise ValidationError(f"{pid}: invalid Partial reference")
            if partial_ids.intersection(layer["partial_ids"]):
                raise ValidationError(f"{pid}: duplicate Partial reference")
            partial_ids.update(layer["partial_ids"])
            layer_ids.add(layer["id"])
        if set(perf["parts"]) != layer_ids or len(perf["parts"]) != len(layer_ids):
            raise ValidationError(f"{pid}: Performance Parts must reference every layer exactly once")

        scope = preset["inspiration_scope"]
        if not isinstance(scope, dict) or set(scope) != {"reference", "permitted_attributes", "prohibited_material"}:
            raise ValidationError(f"{pid}: missing rights-boundary metadata")
        if not scope["permitted_attributes"] or not scope["prohibited_material"]:
            raise ValidationError(f"{pid}: inspiration scope must state allowed and prohibited material")

        source = preset["source_material"]
        if source != {"policy": "original_or_rights_cleared_only", "assets": [], "provenance_required": True}:
            raise ValidationError(f"{pid}: unreviewed source assets or provenance policy")

        targets = preset["design_targets"]
        if not isinstance(targets, list) or not targets:
            raise ValidationError(f"{pid}: design targets are required")
        for target in targets:
            if set(target) != {"target", "proposal", "implementation_status"}:
                raise ValidationError(f"{pid}: invalid design target")
            if target["implementation_status"] != "unmapped_unverified_design_guidance":
                raise ValidationError(f"{pid}: design guidance must not be presented as implemented parameters")
        if preset["runtime_claims"] != {
            "playable": False,
            "renderer": "not_implemented_or_not_qualified",
            "firmware_qualified": False,
        }:
            raise ValidationError(f"{pid}: unsupported runtime claim")
        if not isinstance(preset["acceptance"], list) or not preset["acceptance"]:
            raise ValidationError(f"{pid}: acceptance criteria are required")

    if seen_preset_ids != EXPECTED:
        raise ValidationError("catalog preset IDs do not match the approved three-preset set")


def main() -> int:
    try:
        data = json.loads(CATALOG.read_text(encoding="utf-8"))
        validate(data)
    except (OSError, json.JSONDecodeError, ValidationError) as exc:
        print(f"signature preset validation FAILED: {exc}", file=sys.stderr)
        return 1
    print(f"signature preset validation PASS: {len(data['presets'])} design-only records")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Build a logical S7DR directory plus raw paged PCM bundle for the G3 engine.

This is a host-side packaging format. storage_offset values are byte offsets
from the start of pages.pcm, not physical FM-1 flash addresses. No Dinghy slot
records, flash addresses, writes, or firmware images are produced.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zipfile
import zlib
from pathlib import Path, PurePosixPath

from s760_sample_pack import PackError, _read_wav

PAGE_FRAMES = 512
PAGE_BYTES = PAGE_FRAMES * 2
MAX_SAMPLES = 64
MAX_PAGES = 512
DIRECTORY_HEADER = struct.Struct("<4sHHHHIII")
SAMPLE_ENTRY = struct.Struct("<7IBbH")
PAGE_ENTRY = struct.Struct("<IIIIHHII")
DIRECTORY_MAGIC = b"S7DR"
DIRECTORY_VERSION = 1
DIRECTORY_HEADER_BYTES = 24
SAMPLE_ENTRY_BYTES = 32
PAGE_ENTRY_BYTES = 28


def _load_wav_members(wav_zip_path: Path) -> dict[str, str]:
    by_basename: dict[str, str] = {}
    with zipfile.ZipFile(wav_zip_path, "r") as source_zip:
        for member in source_zip.namelist():
            if member.lower().endswith(".wav"):
                basename = PurePosixPath(member).name
                if basename in by_basename:
                    raise PackError(f"duplicate WAV basename in archive: {basename}")
                by_basename[basename] = member
    return by_basename


def build_paged_bank(
    manifest_path: Path,
    wav_zip_path: Path,
    sample_indices: list[int],
    output_path: Path,
) -> dict:
    """Write a logical S7DR + raw PCM page bundle.

    Sample IDs are deterministically assigned as source manifest index + 1,
    reserving zero as invalid. Selected samples are sorted by source index
    because the firmware parser requires strictly increasing sample IDs.
    Loop metadata is intentionally not enabled: G3 v1 playback is non-looping.
    """
    if not sample_indices or len(sample_indices) > MAX_SAMPLES:
        raise PackError(f"select between 1 and {MAX_SAMPLES} sample indices")
    if len(set(sample_indices)) != len(sample_indices):
        raise PackError("sample indices must be unique")
    if any(index < 0 or index > 0xFFFF for index in sample_indices):
        raise PackError("sample indices must fit uint16")

    manifest_bytes = manifest_path.read_bytes()
    manifest = json.loads(manifest_bytes.decode("utf-8"))
    samples = manifest.get("samples", [])
    by_index: dict[int, dict] = {}
    for sample in samples:
        index = int(sample["index"])
        if index in by_index:
            raise PackError(f"duplicate sample index in manifest: {index}")
        by_index[index] = sample

    selected = sorted(sample_indices)
    missing = [index for index in selected if index not in by_index]
    if missing:
        raise PackError(f"sample indices not found in manifest: {missing}")

    wav_members = _load_wav_members(wav_zip_path)
    sample_entries: list[bytes] = []
    page_entries: list[bytes] = []
    page_payloads: list[bytes] = []
    summaries: list[dict] = []
    storage_offset = 0

    with zipfile.ZipFile(wav_zip_path, "r") as source_zip:
        for sample_index in selected:
            sample = by_index[sample_index]
            wav_name = sample.get("wav")
            member = wav_members.get(wav_name)
            if member is None:
                raise PackError(f"sample {sample_index}: WAV not found: {wav_name}")

            pcm, rate, frames = _read_wav(source_zip.read(member), sample)
            root_key = int(sample.get("original_key_midi", 60))
            fine_tune = int(sample.get("fine_tune_cents", 0))
            if frames <= 0 or rate <= 0 or rate > 192000:
                raise PackError(f"sample {sample_index}: unsupported frame count or sample rate")
            if not 0 <= root_key <= 127 or not -100 <= fine_tune <= 100:
                raise PackError(f"sample {sample_index}: invalid root key or fine tune")

            page_count = (frames + PAGE_FRAMES - 1) // PAGE_FRAMES
            if len(page_entries) + page_count > MAX_PAGES:
                raise PackError(
                    f"paged bank exceeds {MAX_PAGES} directory pages; "
                    f"sample {sample_index} would require {page_count} pages"
                )

            sample_id = sample_index + 1
            first_page_index = len(page_entries)
            first_frame = 0
            for page_index in range(page_count):
                frame_count = min(PAGE_FRAMES, frames - first_frame)
                byte_start = first_frame * 2
                byte_end = byte_start + frame_count * 2
                payload = pcm[byte_start:byte_end]
                if len(payload) != frame_count * 2 or not 1 <= frame_count <= PAGE_FRAMES:
                    raise PackError(f"sample {sample_index}: invalid page slice")
                page_entries.append(
                    PAGE_ENTRY.pack(
                        sample_id,
                        page_index,
                        first_frame,
                        storage_offset,
                        frame_count,
                        0,
                        len(payload),
                        zlib.crc32(payload) & 0xFFFFFFFF,
                    )
                )
                page_payloads.append(payload)
                storage_offset += len(payload)
                first_frame += frame_count

            if first_frame != frames:
                raise PackError(f"sample {sample_index}: page coverage mismatch")

            # G3 v1 does not implement loop playback. Keep loop fields disabled
            # even if the source manifest contains raw S-760 loop metadata.
            sample_entries.append(
                SAMPLE_ENTRY.pack(
                    sample_id,
                    first_page_index,
                    page_count,
                    frames,
                    rate,
                    0,
                    0,
                    root_key,
                    fine_tune,
                    0,
                )
            )
            summaries.append(
                {
                    "source_sample_index": sample_index,
                    "sample_id": sample_id,
                    "name": sample.get("directory_name", ""),
                    "wav": wav_name,
                    "sample_rate_hz": rate,
                    "frames": frames,
                    "root_key": root_key,
                    "fine_tune_cents": fine_tune,
                    "first_page_index": first_page_index,
                    "page_count": page_count,
                    "loop_playback": "disabled in G3 v1",
                }
            )

    if not page_entries:
        raise PackError("paged bank contains no PCM pages")

    entries = b"".join(sample_entries) + b"".join(page_entries)
    directory_bytes = DIRECTORY_HEADER_BYTES + len(entries)
    header = DIRECTORY_HEADER.pack(
        DIRECTORY_MAGIC,
        DIRECTORY_VERSION,
        DIRECTORY_HEADER_BYTES,
        len(sample_entries),
        SAMPLE_ENTRY_BYTES,
        len(page_entries),
        directory_bytes,
        zlib.crc32(entries) & 0xFFFFFFFF,
    )
    directory = header + entries
    pages_blob = b"".join(page_payloads)

    if len(directory) != directory_bytes or len(pages_blob) != storage_offset:
        raise PackError("internal directory or page-payload length mismatch")

    result = {
        "format": "S760-FM1-S7PAGED",
        "format_version": 1,
        "directory_format": "S7DR v1",
        "page_payload_format": "raw mono PCM16 little-endian",
        "page_frames_max": PAGE_FRAMES,
        "sample_count": len(sample_entries),
        "page_count": len(page_entries),
        "directory_bytes": len(directory),
        "page_payload_bytes": len(pages_blob),
        "storage_offset_base": "byte offset 0 at the start of pages.pcm",
        "physical_storage_mapping": "not defined; adapter integration required",
        "source_manifest_sha256": hashlib.sha256(manifest_bytes).hexdigest(),
        "samples": summaries,
        "warnings": [
            "This is a logical host-side bundle, not a physical FM-1 flash image.",
            "S7DR storage_offset values are relative to pages.pcm and require a reviewed storage adapter.",
            "The existing S7PG single-sample slot format is not used by this paged bundle.",
            "G3 v1 playback is non-looping; source loop metadata is not enabled.",
            "No sample audio is embedded in the repository.",
        ],
    }

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(
        output_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6
    ) as archive:
        archive.writestr("directory.s7dr", directory)
        archive.writestr("pages.pcm", pages_blob)
        archive.writestr("bank.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--wav-zip", type=Path, required=True)
    parser.add_argument("--sample-index", type=int, nargs="+", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = build_paged_bank(
            args.manifest, args.wav_zip, args.sample_index, args.output
        )
    except (OSError, KeyError, TypeError, ValueError, zipfile.BadZipFile, PackError) as exc:
        parser.error(str(exc))
    print(
        f"wrote {args.output}: {result['sample_count']} samples, "
        f"{result['page_count']} pages, {result['page_payload_bytes']} PCM bytes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

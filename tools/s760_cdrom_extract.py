#!/usr/bin/env python3
"""Extract numbered mono PCM16_LE WAV files from a Roland S-760 MR25A image.

The Sample rate is not stored in the 48-byte parameter record. The default
44.1 kHz output rate is therefore an explicit assumption recorded in the
manifest. No sample audio is committed to this repository.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import mmap
import re
import struct
import wave
import zipfile
from pathlib import Path

BLOCK = 512
MAGIC = b"S770 MR25A"
SAMPLE_DIR_BLOCK = 1644
SAMPLE_PARAM_BLOCK = 4780
FAT_BLOCK = 1028
DATA_BLOCK = 5548
ENTRY_BYTES = 32
PARAM_BYTES = 48
CLUSTER_BLOCKS = 18
CLUSTER_BYTES = CLUSTER_BLOCKS * BLOCK
FIRST_CLUSTER = 2
CHAIN_END = 0xFFF6
DEFAULT_RATE_HZ = 44100
END_FIELDS = (24, 28, 32)


class ExtractionError(ValueError):
    """Invalid source image, directory entry, or Sample FAT chain."""


def u16(data, offset):
    if offset < 0 or offset + 2 > len(data):
        raise ExtractionError(f"u16 outside image at byte {offset}")
    return struct.unpack_from("<H", data, offset)[0]


def u32(data, offset):
    if offset < 0 or offset + 4 > len(data):
        raise ExtractionError(f"u32 outside image at byte {offset}")
    return struct.unpack_from("<I", data, offset)[0]


def safe_filename(name, index):
    safe = re.sub(r"[^A-Za-z0-9._-]+", "_", name)
    safe = re.sub(r"_+", "_", safe).strip("_")
    return f"{index + 1:03d}_{safe}.wav"


def sha256_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def walk_chain(image, first, count, top, used, sample_index):
    if count <= 0 or first < FIRST_CLUSTER or first > top:
        raise ExtractionError(f"Sample {sample_index}: invalid first cluster/count")
    chain, seen, cluster = [], set(), first
    fat_base = FAT_BLOCK * BLOCK
    for pos in range(count):
        if cluster < FIRST_CLUSTER or cluster > top or cluster >= CHAIN_END:
            raise ExtractionError(f"Sample {sample_index}: cluster {cluster} outside data area")
        if cluster in seen:
            raise ExtractionError(f"Sample {sample_index}: FAT cycle at cluster {cluster}")
        if cluster in used:
            raise ExtractionError(f"Sample {sample_index}: cluster {cluster} shared by Samples")
        seen.add(cluster)
        chain.append(cluster)
        nxt = u16(image, fat_base + cluster * 2)
        if pos + 1 < count:
            if nxt >= CHAIN_END:
                raise ExtractionError(f"Sample {sample_index}: chain ends after {pos + 1} of {count} clusters")
            cluster = nxt
        elif nxt < CHAIN_END:
            raise ExtractionError(f"Sample {sample_index}: chain continues to {nxt} past declared length")
    used.update(seen)
    return chain


def extract_image(image, source_name, source_sha256, output_dir, rate_hz=DEFAULT_RATE_HZ, archive_path=None):
    if len(image) < (DATA_BLOCK + CLUSTER_BLOCKS) * BLOCK:
        raise ExtractionError("image too short for Sample data")
    if bytes(image[4:14]) != MAGIC:
        raise ExtractionError("not a Roland S-7xx MR25A image")
    fs_blocks = u32(image, 0x110)
    if fs_blocks * BLOCK > len(image) or fs_blocks <= DATA_BLOCK:
        raise ExtractionError("invalid filesystem size")
    top = min(FIRST_CLUSTER + (fs_blocks - DATA_BLOCK) // CLUSTER_BLOCKS - 1, CHAIN_END - 1)
    count = u16(image, 0x11C)
    dir_base, param_base = SAMPLE_DIR_BLOCK * BLOCK, SAMPLE_PARAM_BLOCK * BLOCK
    if dir_base + count * ENTRY_BYTES > len(image) or param_base + count * PARAM_BYTES > len(image):
        raise ExtractionError("Sample directory/parameter table outside image")
    if not 1 <= rate_hz <= 384000:
        raise ExtractionError("sample rate must be between 1 and 384000 Hz")

    output_dir.mkdir(parents=True, exist_ok=True)
    used, filenames, samples = set(), set(), []
    total_pcm_bytes = total_clusters = 0

    for index in range(count):
        off = dir_base + index * ENTRY_BYTES
        entry = bytes(image[off:off + ENTRY_BYTES])
        if entry[16] != 0x44 or entry[17] != 0:
            raise ExtractionError(f"Sample directory entry {index}: invalid class/reserved byte")
        name = entry[:16].split(b"\0", 1)[0].decode("ascii", "strict").rstrip(" ")
        if not name:
            raise ExtractionError(f"Sample directory entry {index}: empty name")
        # Directory +22 is retained as directory_id; it is not the Sample ordinal.
        directory_id = u16(entry, 22)
        first, clusters = u16(entry, 28), u16(entry, 30)
        chain = walk_chain(image, first, clusters, top, used, index)
        allocated = clusters * CLUSTER_BYTES

        record = bytes(image[param_base + index * PARAM_BYTES:param_base + (index + 1) * PARAM_BYTES])
        # Parameter records join directory entries by array position, never by name.
        start_raw, sustain_start, sustain_end, release_start, release_end = (
            u32(record, at) for at in (16, 20, 24, 28, 32)
        )
        declared_frames = max(u32(record, at) >> 8 for at in END_FIELDS)
        if declared_frames <= 0:
            raise ExtractionError(f"Sample {index} ({name}): missing usable end address")
        payload_bytes = min(declared_frames * 2, allocated)
        clamped = payload_bytes != declared_frames * 2
        if payload_bytes & 1:
            raise ExtractionError(f"Sample {index} ({name}): PCM payload not 16-bit aligned")

        pcm, remaining = bytearray(), payload_bytes
        for cluster in chain:
            if remaining <= 0:
                break
            data_off = DATA_BLOCK * BLOCK + (cluster - FIRST_CLUSTER) * CLUSTER_BYTES
            if data_off + CLUSTER_BYTES > len(image):
                raise ExtractionError(f"Sample {index} ({name}): cluster outside image")
            take = min(remaining, CLUSTER_BYTES)
            pcm.extend(image[data_off:data_off + take])
            remaining -= take
        if remaining:
            raise ExtractionError(f"Sample {index} ({name}): short PCM read ({remaining} bytes missing)")

        filename = safe_filename(name, index)
        if filename in filenames:
            raise ExtractionError(f"Sample {index}: duplicate generated filename {filename}")
        filenames.add(filename)
        with wave.open(str(output_dir / filename), "wb") as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(rate_hz)
            wav.writeframes(bytes(pcm))

        samples.append({
            "index": index,
            "directory_id": directory_id,
            "directory_name": name,
            "wav": filename,
            "bytes": len(pcm),
            "frames": len(pcm) // 2,
            "declared_frames": declared_frames,
            "allocated_bytes": allocated,
            "payload_clamped_to_allocation": clamped,
            "original_key_midi": record[45],
            "loop_mode_raw": record[44],
            "start_point_24_8": start_raw,
            "sustain_loop_start_24_8": sustain_start,
            "sustain_loop_end_24_8": sustain_end,
            "release_loop_start_24_8": release_start,
            "release_loop_end_24_8": release_end,
            "sample_rate_hz": rate_hz,
            "sample_rate_is_assumed": True,
            "pcm_sha256": hashlib.sha256(pcm).hexdigest(),
        })
        total_pcm_bytes += len(pcm)
        total_clusters += clusters

    manifest = {
        "format": "S-760 CD-ROM WAV extraction manifest",
        "schema_version": 1,
        "source": {
            "file": source_name,
            "sha256": source_sha256,
            "sample_rate_hz": rate_hz,
            "sample_rate_is_assumed": True,
            "sample_rate_note": "No sample-rate field exists in the 48-byte Sample parameter record; 44.1 kHz is a documented default assumption unless overridden.",
        },
        "counts": {"samples": len(samples)},
        "summary": {
            "total_pcm_bytes": total_pcm_bytes,
            "total_allocated_clusters": total_clusters,
            "samples_clamped_to_allocation": sum(s["payload_clamped_to_allocation"] for s in samples),
        },
        "samples": samples,
    }
    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    if archive_path:
        archive_path.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(archive_path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
            for filename in sorted(filenames):
                archive.write(output_dir / filename, filename)
            archive.write(manifest_path, "manifest.json")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--archive", type=Path)
    parser.add_argument("--rate-hz", type=int, default=DEFAULT_RATE_HZ,
                        help="WAV rate assumption (default 44100; the source does not encode it)")
    args = parser.parse_args()
    digest = sha256_file(args.iso)
    with args.iso.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as image:
        result = extract_image(image, args.iso.name, digest, args.output_dir, args.rate_hz, args.archive)
    print(json.dumps({
        "source_sha256": digest,
        "samples": result["counts"]["samples"],
        "total_pcm_bytes": result["summary"]["total_pcm_bytes"],
        "total_allocated_clusters": result["summary"]["total_allocated_clusters"],
        "samples_clamped_to_allocation": result["summary"]["samples_clamped_to_allocation"],
        "output_dir": str(args.output_dir),
        "archive": str(args.archive) if args.archive else None,
        "sample_rate_hz": args.rate_hz,
        "sample_rate_is_assumed": True,
    }, indent=2))


if __name__ == "__main__":
    main()

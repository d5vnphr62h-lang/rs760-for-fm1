#!/usr/bin/env python3
"""Build a bounded S-760 sample working-set image for FM-1 slot storage.

No sample audio is included in this repository. The tool consumes the user's
extracted WAV ZIP and manifest, and emits up to eight 16 KiB slot images.
The outer 12-byte record matches Dinghy's slot_store format when the S-760
wrapper uses the selected STORE_MAGIC. The inner S7PG page record is a draft
format and requires a matching firmware parser before it can be played.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import struct
import wave
import zipfile
import zlib
from pathlib import Path, PurePosixPath

SLOT_BYTES = 4 * 4096
SLOT_HEADER_BYTES = 12
SLOT_MAX = SLOT_BYTES - SLOT_HEADER_BYTES
MAX_MANIFEST_BYTES = 1 * 1024 * 1024
MAX_ZIP_ENTRIES = 10000
# Bound central-directory parsing before ZipFile constructs its in-memory index.
MAX_ZIP_ARCHIVE_BYTES = 512 * 1024 * 1024
MAX_ZIP_UNCOMPRESSED_BYTES = 512 * 1024 * 1024
MAX_WAV_FILE_BYTES = SLOT_MAX + 64 * 1024
SLOT_MAGIC = 0x544F4C53  # "SLOT"
DEFAULT_STORE_MAGIC = 0x30363753  # "S760" in little-endian bytes
PAGE_MAGIC = b"S7PG"
PAGE_VERSION = 1
CODEC_PCM16_LE = 0
FLAG_RATE_ASSUMED = 1 << 0
FLAG_LOOP_FIELDS_RAW = 1 << 1

# S7PG, version, codec, sample index, rate, frames, original key, raw loop mode,
# flags, start point, sustain start/end, release start/end, PCM byte count.
PAGE_HEADER = struct.Struct("<4sBBHII BBH IIIIII")


def validate_loop_metadata(frames: int, start_point: int, sustain_start: int,
                            sustain_end: int, release_start: int, release_end: int) -> None:
    if frames <= 0 or frames > 0xFFFFFFFF // 256:
        raise ValueError("frame count cannot be represented as unsigned 24.8 bounds")
    limit = frames << 8
    values = (start_point, sustain_start, sustain_end, release_start, release_end)
    if any(not isinstance(v, int) or isinstance(v, bool) or v < 0 or v > 0xFFFFFFFF for v in values):
        raise ValueError("24.8 loop positions must be uint32 values")
    if start_point > limit:
        raise ValueError("start point exceeds sample frame range")
    for label, start, end in (("sustain", sustain_start, sustain_end), ("release", release_start, release_end)):
        if (start == 0) != (end == 0):
            raise ValueError(f"{label} loop must use zero/zero sentinel or two positions")
        if start and (start >= end or end > limit):
            raise ValueError(f"{label} loop must satisfy start < end <= frames << 8")


class PackError(ValueError):
    """Invalid source sample or output slot."""


def _read_wav(wav_bytes: bytes, sample: dict) -> tuple[bytes, int, int]:
    if not isinstance(sample, dict):
        raise PackError("sample manifest entry must be an object")
    if len(wav_bytes) > MAX_WAV_FILE_BYTES:
        raise PackError(f"sample {sample.get('index')}: WAV exceeds {MAX_WAV_FILE_BYTES} byte input limit")
    try:
        with wave.open(io.BytesIO(wav_bytes), "rb") as wav:
            channels = wav.getnchannels()
            width = wav.getsampwidth()
            rate = wav.getframerate()
            frames = wav.getnframes()
            compression = wav.getcomptype()
            pcm = wav.readframes(frames)
    except (wave.Error, EOFError) as exc:
        raise PackError(f"invalid WAV for sample {sample.get('index')}: {exc}") from exc

    if channels != 1:
        raise PackError(f"sample {sample.get('index')}: expected mono WAV, got {channels} channels")
    if width != 2 or compression != "NONE":
        raise PackError(f"sample {sample.get('index')}: expected uncompressed 16-bit PCM")
    if rate <= 0 or frames <= 0 or frames > 0xFFFFFFFF:
        raise PackError(f"sample {sample.get('index')}: invalid WAV rate or frame count")
    if len(pcm) != frames * 2:
        raise PackError(f"sample {sample.get('index')}: truncated PCM payload")
    manifest_frames = sample.get("frames")
    manifest_bytes = sample.get("bytes")
    if (type(manifest_frames) is not int or type(manifest_bytes) is not int or
            manifest_frames != frames or manifest_bytes != len(pcm)):
        raise PackError(f"sample {sample.get('index')}: WAV length differs from manifest")
    return pcm, rate, frames


def _strict_int(label: str, value, lo: int, hi: int) -> int:
    """Accept only a real int (not bool/float/str) inside [lo, hi]."""
    if type(value) is not int:
        raise PackError(f"{label} must be an integer, got {type(value).__name__}")
    if not lo <= value <= hi:
        raise PackError(f"{label} out of range {lo}..{hi}: {value}")
    return value


def build_slot_image(sample_index: int, sample: dict, wav_bytes: bytes,
                     store_magic: int = DEFAULT_STORE_MAGIC) -> tuple[bytes, dict]:
    """Return a complete 16 KiB slot image and a JSON-safe summary."""
    sample_index = _strict_int("sample index", sample_index, 0, 0xFFFF)
    store_magic = _strict_int("store_magic", store_magic, 0, 0xFFFFFFFF)
    pcm, rate, frames = _read_wav(wav_bytes, sample)
    original_key = _strict_int(f"sample {sample_index}: original_key_midi",
                               sample.get("original_key_midi", 60), 0, 127)
    loop_mode = _strict_int(f"sample {sample_index}: loop_mode_raw",
                            sample.get("loop_mode_raw", 0), 0, 255)
    pos = {}
    for k in ("start_point_24_8", "sustain_loop_start_24_8", "sustain_loop_end_24_8",
              "release_loop_start_24_8", "release_loop_end_24_8"):
        pos[k] = _strict_int(f"sample {sample_index}: {k}", sample.get(k, 0), 0, 0xFFFFFFFF)

    flags = FLAG_RATE_ASSUMED | FLAG_LOOP_FIELDS_RAW
    start_point = pos["start_point_24_8"]
    sustain_start = pos["sustain_loop_start_24_8"]
    sustain_end = pos["sustain_loop_end_24_8"]
    release_start = pos["release_loop_start_24_8"]
    release_end = pos["release_loop_end_24_8"]
    try:
        validate_loop_metadata(frames, start_point, sustain_start, sustain_end, release_start, release_end)
    except ValueError as exc:
        raise PackError(f"sample {sample_index}: {exc}") from exc
    fields = (
        PAGE_MAGIC, PAGE_VERSION, CODEC_PCM16_LE, sample_index,
        rate, frames, original_key, loop_mode, flags,
        start_point, sustain_start, sustain_end, release_start, release_end, len(pcm),
    )
    page_header = PAGE_HEADER.pack(*fields)
    payload = page_header + pcm
    if len(payload) > SLOT_MAX:
        raise PackError(
            f"sample {sample_index} needs {len(payload)} payload bytes; slot limit is {SLOT_MAX}. "
            "Choose a shorter sample or implement paging/compression."
        )

    outer_magic = SLOT_MAGIC ^ (store_magic & 0xFFFFFFFF)
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    record_header = struct.pack("<III", outer_magic, len(payload), crc)
    image = record_header + payload + (b"\xFF" * (SLOT_BYTES - len(record_header) - len(payload)))
    summary = {
        "slot_magic": outer_magic,
        "slot_index": None,
        "sample_index": sample_index,
        "name": sample.get("directory_name", ""),
        "wav": sample.get("wav", ""),
        "codec": "pcm16_le",
        "sample_rate_hz_from_wav": rate,
        "sample_rate_is_assumed_in_source_manifest": True,
        "frames": frames,
        "pcm_bytes": len(pcm),
        "page_header_bytes": len(page_header),
        "payload_bytes": len(payload),
        "record_crc32": f"{crc:08x}",
        "record_sha256": hashlib.sha256(image).hexdigest(),
    }
    return image, summary


def build_bank(manifest_path: Path, wav_zip_path: Path, sample_indices: list[int],
               output_path: Path, store_magic: int = DEFAULT_STORE_MAGIC) -> dict:
    if not sample_indices or len(sample_indices) > 8:
        raise PackError("select between 1 and 8 sample indices")
    if any(type(index) is not int or not 0 <= index <= 0xFFFF for index in sample_indices):
        raise PackError("sample indices must be uint16 integers")
    if type(store_magic) is not int or not 0 <= store_magic <= 0xFFFFFFFF:
        raise PackError("store_magic must be a uint32 integer")
    if len(set(sample_indices)) != len(sample_indices):
        raise PackError("sample indices must be unique")

    if manifest_path.stat().st_size > MAX_MANIFEST_BYTES:
        raise PackError(f"manifest exceeds {MAX_MANIFEST_BYTES} byte input limit")
    manifest_bytes = manifest_path.read_bytes()
    if len(manifest_bytes) > MAX_MANIFEST_BYTES:
        raise PackError(f"manifest exceeds {MAX_MANIFEST_BYTES} byte input limit")
    try:
        manifest = json.loads(manifest_bytes.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise PackError(f"invalid UTF-8 JSON manifest: {exc}") from exc
    if not isinstance(manifest, dict):
        raise PackError("manifest root must be an object")
    samples = manifest.get("samples")
    if not isinstance(samples, list) or len(samples) > MAX_ZIP_ENTRIES:
        raise PackError(f"manifest samples must be a list of at most {MAX_ZIP_ENTRIES} entries")
    by_index = {}
    for sample in samples:
        if not isinstance(sample, dict):
            raise PackError("each manifest sample entry must be an object")
        index = sample.get("index")
        wav_name = sample.get("wav")
        if type(index) is not int or not 0 <= index <= 0xFFFF:
            raise PackError("each sample index must be a uint16 integer")
        if index in by_index:
            raise PackError(f"duplicate sample index in manifest: {index}")
        if (not isinstance(wav_name, str) or not wav_name or len(wav_name) > 255 or
                PurePosixPath(wav_name).name != wav_name or "\\" in wav_name):
            raise PackError(f"sample {index}: WAV reference must be a basename")
        by_index[index] = sample
    missing = [i for i in sample_indices if i not in by_index]
    if missing:
        raise PackError(f"sample indices not found in manifest: {missing}")

    # Open without parsing, then measure the opened handle before ZipFile
    # reads the central directory and allocates its in-memory entry index.
    with wav_zip_path.open("rb") as archive_file:
        archive_file.seek(0, 2)
        archive_size = archive_file.tell()
        if archive_size > MAX_ZIP_ARCHIVE_BYTES:
            raise PackError(f"WAV archive exceeds {MAX_ZIP_ARCHIVE_BYTES} byte compressed input limit")
        archive_file.seek(0)
        with zipfile.ZipFile(archive_file, "r") as source_zip:
            infos = source_zip.infolist()
            names = [info.filename for info in infos]
            if len(infos) > MAX_ZIP_ENTRIES or len(names) != len(set(names)):
                raise PackError("WAV archive has too many entries or duplicate names")
            if sum(info.file_size for info in infos) > MAX_ZIP_UNCOMPRESSED_BYTES:
                raise PackError("WAV archive exceeds total uncompressed size limit")
            by_basename = {}
            for info in infos:
                member = info.filename
                if member.lower().endswith(".wav"):
                    basename = PurePosixPath(member).name
                    if basename in by_basename:
                        raise PackError(f"duplicate WAV basename in archive: {basename}")
                    by_basename[basename] = info
    
            entries = []
            slot_images = []
            for slot_index, sample_index in enumerate(sample_indices):
                sample = by_index[sample_index]
                wav_name = sample.get("wav")
                info = by_basename.get(wav_name)
                if info is None:
                    raise PackError(f"sample {sample_index}: WAV not found: {wav_name}")
                if info.flag_bits & 1:
                    raise PackError(f"sample {sample_index}: encrypted WAV entries are not supported")
                if info.file_size > MAX_WAV_FILE_BYTES:
                    raise PackError(f"sample {sample_index}: WAV exceeds {MAX_WAV_FILE_BYTES} byte input limit")
                image, summary = build_slot_image(sample_index, sample, source_zip.read(info), store_magic)
                summary["slot_index"] = slot_index
                entries.append(summary)
                slot_images.append(image)
    
    output_path.parent.mkdir(parents=True, exist_ok=True)
    bank_manifest = {
        "format": "S760-FM1-S7BANK",
        "format_version": 1,
        "inner_page_format": "S7PG v1 (draft; firmware parser not yet implemented)",
        "store_magic": f"0x{store_magic & 0xFFFFFFFF:08x}",
        "slot_record_magic": f"0x{(SLOT_MAGIC ^ store_magic) & 0xFFFFFFFF:08x}",
        "backup_sysex_tag_candidate": "S7",
        "slot_bytes": SLOT_BYTES,
        "slot_payload_limit": SLOT_MAX,
        "slots_used": len(entries),
        "source_manifest_sha256": hashlib.sha256(manifest_bytes).hexdigest(),
        "samples": entries,
        "warnings": [
            "This is a data-packaging prototype, not a firmware-compatible playback guarantee.",
            "The 44.1 kHz source rate and loop semantics remain provisional/raw.",
            "Only mono, uncompressed 16-bit PCM samples that fit one slot are accepted.",
            "No sample audio is embedded in the repository.",
        ],
    }
    with zipfile.ZipFile(output_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as out:
        out.writestr("bank.json", json.dumps(bank_manifest, indent=2, sort_keys=True) + "\n")
        for slot_index, image in enumerate(slot_images):
            out.writestr(f"slots/slot_{slot_index:02d}.bin", image)
    return bank_manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--wav-zip", type=Path, required=True)
    parser.add_argument("--sample-index", type=int, nargs="+", required=True,
                        help="one to eight sample indices from the extracted S-760 manifest")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--store-magic", type=lambda x: int(x, 0), default=DEFAULT_STORE_MAGIC)
    args = parser.parse_args()
    try:
        result = build_bank(args.manifest, args.wav_zip, args.sample_index, args.output, args.store_magic)
    except (OSError, KeyError, json.JSONDecodeError, zipfile.BadZipFile, PackError) as exc:
        parser.error(str(exc))
    total = sum(x["payload_bytes"] for x in result["samples"])
    print(f"wrote {args.output}: {len(result['samples'])} slots, {total} payload bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Generate original, deterministic Revolution 760 PCM16 mono audition one-shots.

The output directory is local working material and is never added to Git by this
tool. These are source assets for host audition/packaging experiments, not proof
of S-760/FM-1 playback compatibility.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import random
import wave
from pathlib import Path

SAMPLE_RATE = 44_100
PEAK = 0.72
SLOT_BYTES = 16_384
SLOT_HEADER_BYTES = 12
S7PG_HEADER_BYTES = 44
MAX_PCM_BYTES_PER_SLOT = SLOT_BYTES - SLOT_HEADER_BYTES - S7PG_HEADER_BYTES


def _write_wav(path: Path, samples: list[float]) -> dict:
    peak = max((abs(x) for x in samples), default=0.0)
    scale = min(1.0, PEAK / peak) if peak else 1.0
    pcm = bytearray()
    for value in samples:
        value = max(-1.0, min(1.0, value * scale))
        q = int(round(value * 32767.0))
        pcm.extend(int(q).to_bytes(2, "little", signed=True))
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(SAMPLE_RATE)
        out.writeframes(pcm)
    return {
        "file": path.name,
        "sample_rate_hz": SAMPLE_RATE,
        "channels": 1,
        "bit_depth": 16,
        "frames": len(samples),
        "duration_seconds": round(len(samples) / SAMPLE_RATE, 6),
        "pcm_bytes": len(pcm),
        "wav_bytes": path.stat().st_size,
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "source": "generated_by_project_script",
        "licence": "project-original; generated locally; no third-party audio",
    }


def _kick() -> list[float]:
    n = int(0.145 * SAMPLE_RATE)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 42.0 + 105.0 * math.exp(-t * 34.0)
        phase += 2.0 * math.pi * f / SAMPLE_RATE
        env = math.exp(-t * 23.0)
        out.append(math.sin(phase) * env * (0.92 + 0.08 * math.sin(2 * math.pi * 83 * t)))
    return out


def _snare(seed: int = 7602) -> list[float]:
    n = int(0.155 * SAMPLE_RATE)
    rng = random.Random(seed)
    out = []
    for i in range(n):
        t = i / SAMPLE_RATE
        noise = rng.uniform(-1.0, 1.0)
        body = math.sin(2 * math.pi * (185.0 - 35.0 * t) * t)
        out.append((0.68 * noise * math.exp(-t * 27.0) + 0.32 * body * math.exp(-t * 19.0)))
    return out


def _hat(seed: int = 7603) -> list[float]:
    n = int(0.052 * SAMPLE_RATE)
    rng = random.Random(seed)
    out = []
    previous = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        raw = rng.uniform(-1.0, 1.0)
        high = raw - 0.82 * previous
        previous = raw
        out.append(high * math.exp(-t * 92.0))
    return out


def _bass() -> list[float]:
    n = int(0.178 * SAMPLE_RATE)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 55.0 * (1.0 + 0.22 * math.exp(-t * 28.0))
        phase += 2.0 * math.pi * f / SAMPLE_RATE
        env = (1.0 - math.exp(-t * 700.0)) * math.exp(-t * 10.5)
        fundamental = math.sin(phase)
        second = math.sin(2.0 * phase + 0.18)
        out.append((0.78 * fundamental + 0.22 * second) * env)
    return out


def _chord() -> list[float]:
    n = int(0.175 * SAMPLE_RATE)
    freqs = (220.0, 277.18, 329.63)
    phases = [0.0, 0.0, 0.0]
    out = []
    for i in range(n):
        t = i / SAMPLE_RATE
        env = (1.0 - math.exp(-t * 95.0)) * math.exp(-t * 8.0)
        value = 0.0
        for j, freq in enumerate(freqs):
            phases[j] += 2.0 * math.pi * freq / SAMPLE_RATE
            value += math.sin(phases[j] + j * 0.07)
        out.append((value / len(freqs)) * env)
    return out


GENERATORS = {
    "rev760_kick.wav": _kick,
    "rev760_snare.wav": _snare,
    "rev760_closed_hat.wav": _hat,
    "rev760_bass_pluck.wav": _bass,
    "rev760_chord_stab.wav": _chord,
}


def generate(output_dir: Path) -> dict:
    output_dir.mkdir(parents=True, exist_ok=True)
    records = []
    for filename, generator in GENERATORS.items():
        records.append(_write_wav(output_dir / filename, generator()))
    manifest = {
        "format": "REVOLUTION-760-ORIGINAL-AUDITION-ASSETS",
        "format_version": 1,
        "status": "host_audition_source_only",
        "generator": "tools/generate_revolution760_sources.py",
        "sample_rate_hz": SAMPLE_RATE,
        "encoding": "mono PCM16 little-endian WAV",
        "assets": records,
        "warnings": [
            "Original procedural source material; not derived from commercial recordings.",
            "Not a playable preset or evidence of an implemented S-760 renderer.",
            "Each file is an independent short source; no sequenced loop is embedded.",
            "S7PG v1 remains a draft pending a matching firmware parser."
        ]
    }
    (output_dir / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, required=True,
                        help="local output directory; generated WAVs are not committed")
    args = parser.parse_args()
    manifest = generate(args.output_dir)
    oversized = [a["file"] for a in manifest["assets"] if a["pcm_bytes"] > MAX_PCM_BYTES_PER_SLOT]
    if oversized:
        parser.error("assets exceed current single-slot PCM budget: " + ", ".join(oversized))
    print(f"generated {len(manifest['assets'])} original WAVs in {args.output_dir}")
    print(f"all assets fit the current one-slot PCM payload budget ({MAX_PCM_BYTES_PER_SLOT} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Upload a validated S760-FM1-S7BANK v1 archive over clean-room S7 SysEx.

Optional MIDI dependency: python -m pip install mido python-rtmidi.
This requires matching firmware handler support; it is not the old GPL backup
helper and is not an iOS browser uploader.
"""
from __future__ import annotations

import argparse
import json
import re
import secrets
import struct
import sys
import time
import zipfile
import zlib
from pathlib import Path

MFR, IDENT, VERSION = 0x7D, b"S7", 1
SLOT_COUNT, SLOT_BYTES, HEADER, DATA_MAX = 8, 16384, 12, 192
STORE_MAGIC, SLOT_MAGIC = 0x30363753, 0x544F4C53
HELLO, BEGIN, DATA, COMMIT, ABORT, ACK, NAK = 1, 2, 3, 4, 5, 0x70, 0x71
ERR_NOT_SILENT = 27


class ProtocolError(RuntimeError):
    pass


def _put7(v: int, n: int) -> bytes:
    if v < 0 or v >= 1 << (7 * n):
        raise ValueError("integer exceeds 7-bit field")
    return bytes((v >> (7 * i)) & 0x7F for i in range(n - 1, -1, -1))


def _get7(b: bytes) -> int:
    if any(x & 0x80 for x in b):
        raise ProtocolError("non-7-bit field")
    v = 0
    for x in b:
        v = (v << 7) | x
    return v


def pack7(raw: bytes) -> bytes:
    out = bytearray()
    for i in range(0, len(raw), 7):
        group = raw[i:i + 7]
        out.append(sum(((b >> 7) & 1) << j for j, b in enumerate(group)))
        out.extend(b & 0x7F for b in group)
    return bytes(out)


def unpack7(encoded: bytes, length: int) -> bytes:
    out, p = bytearray(), 0
    while p < len(encoded) and len(out) < length:
        high = encoded[p]
        p += 1
        if high & 0x80:
            raise ProtocolError("invalid high-bit map")
        group = min(7, length - len(out))
        if high >> group:
            raise ProtocolError("non-canonical unused high-bit map bits")
        for bit in range(group):
            if p == len(encoded):
                break
            low = encoded[p]
            p += 1
            if low & 0x80:
                raise ProtocolError("invalid encoded payload")
            out.append(low | (((high >> bit) & 1) << 7))
    if p != len(encoded) or len(out) != length:
        raise ProtocolError("encoded payload length mismatch")
    return bytes(out)


def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def encode_frame(command: int, session: int, seq: int, slot: int,
                 offset: int = 0, payload: bytes = b"") -> bytes:
    if len(payload) > DATA_MAX or not 0 <= slot <= 0x7F:
        raise ValueError("invalid frame payload or slot")
    body = bytearray((VERSION, command))
    body.extend(_put7(session, 3))
    body.extend(_put7(seq, 2))
    body.append(slot)
    body.extend(_put7(offset, 3))
    body.extend(_put7(len(payload), 2))
    body.extend(pack7(payload))
    body.extend(_put7(crc16(bytes(body)), 3))
    return b"\xF0" + bytes((MFR,)) + IDENT + bytes(body) + b"\xF7"


def decode_frame(message: bytes) -> tuple[int, int, int, int, int, bytes]:
    if len(message) < 21 or message[0] != 0xF0 or message[-1] != 0xF7 or message[1:4] != bytes((MFR,)) + IDENT:
        raise ProtocolError("invalid S7 SysEx envelope")
    if any(b > 0x7F for b in message[1:-1]):
        raise ProtocolError("non-7-bit SysEx byte")
    b = message[4:-1]
    if b[0] != VERSION:
        raise ProtocolError("unsupported S7 SysEx version")
    length = _get7(b[11:13])
    enc_len = length + (length + 6) // 7
    if length > DATA_MAX or len(b) != 13 + enc_len + 3:
        raise ProtocolError("invalid frame length")
    payload = unpack7(b[13:13 + enc_len], length)
    crc_value = _get7(b[-3:])
    if crc_value > 0xFFFF:
        raise ProtocolError("non-canonical CRC16 field")
    if crc16(b[:-3]) != crc_value:
        raise ProtocolError("frame CRC16 mismatch")
    return b[1], _get7(b[2:5]), _get7(b[5:7]), b[7], _get7(b[8:11]), payload


def validate_loop_metadata(frames: int, start_point: int, sustain_start: int,
                            sustain_end: int, release_start: int, release_end: int) -> None:
    if frames <= 0 or frames > 0xFFFFFFFF // 256:
        raise ProtocolError("frame count cannot be represented as unsigned 24.8 bounds")
    limit = frames << 8
    values = (start_point, sustain_start, sustain_end, release_start, release_end)
    if any(not isinstance(v, int) or isinstance(v, bool) or v < 0 or v > 0xFFFFFFFF for v in values):
        raise ProtocolError("24.8 loop positions must be uint32 values")
    if start_point > limit:
        raise ProtocolError("start point exceeds sample frame range")
    for label, start, end in (("sustain", sustain_start, sustain_end), ("release", release_start, release_end)):
        if (start == 0) != (end == 0):
            raise ProtocolError(f"{label} loop must use zero/zero sentinel or two positions")
        if start and (start >= end or end > limit):
            raise ProtocolError(f"{label} loop must satisfy start < end <= frames << 8")


def validate_slot(image: bytes, store_magic: int) -> None:
    if len(image) != SLOT_BYTES:
        raise ProtocolError("slot image must be exactly 16384 bytes")
    magic, size, crc = struct.unpack_from("<III", image)
    if magic != (SLOT_MAGIC ^ store_magic) or not 4 <= size <= SLOT_BYTES - HEADER:
        raise ProtocolError("invalid slot record magic/length")
    if size < 44 or image[12:16] != b"S7PG" or image[16] != 1 or image[17] != 0:
        raise ProtocolError("unsupported S7PG payload version or codec")
    rate, frames, pcm_bytes = struct.unpack_from("<II", image, 20)[0], struct.unpack_from("<I", image, 24)[0], struct.unpack_from("<I", image, 52)[0]
    if rate == 0 or frames == 0 or image[28] > 127 or pcm_bytes != size - 44 or frames * 2 != pcm_bytes:
        raise ProtocolError("inconsistent S7PG v1 PCM metadata")
    validate_loop_metadata(frames, *struct.unpack_from("<IIIII", image, 32))
    if zlib.crc32(image[HEADER:HEADER + size]) & 0xFFFFFFFF != crc:
        raise ProtocolError("slot record payload CRC32 mismatch")
    if image[HEADER + size:] != b"\xFF" * (SLOT_BYTES - HEADER - size):
        raise ProtocolError("slot padding is not erased")


def load_bank(path: Path) -> tuple[int, list[tuple[int, bytes]]]:
    try:
        with zipfile.ZipFile(path) as z:
            infos = z.infolist()
            names = [item.filename for item in infos]
            if len(infos) > SLOT_COUNT + 1 or len(names) != len(set(names)):
                raise ProtocolError("bank archive has too many entries or duplicate names")
            by_name = {item.filename: item for item in infos}
            meta_info = by_name.get("bank.json")
            if meta_info is None or meta_info.file_size > 65536 or meta_info.flag_bits & 1:
                raise ProtocolError("bank.json missing, encrypted, or larger than 64 KiB")
            meta = json.loads(z.read(meta_info))
            if not isinstance(meta, dict):
                raise ProtocolError("bank.json root must be an object")
            if meta.get("format") != "S760-FM1-S7BANK" or type(meta.get("format_version")) is not int or meta["format_version"] != 1:
                raise ProtocolError("unsupported S7BANK format")
            magic_text = meta.get("store_magic")
            if not isinstance(magic_text, str) or re.fullmatch(r"0x[0-9a-fA-F]{8}", magic_text) is None:
                raise ProtocolError("store_magic must be an eight-digit hexadecimal string")
            store_magic = int(magic_text, 16)
            if store_magic != STORE_MAGIC:
                raise ProtocolError("bank STORE_MAGIC differs from the firmware protocol constant")
            count = meta.get("slots_used")
            if type(count) is not int or not 1 <= count <= SLOT_COUNT:
                raise ProtocolError("bank slots_used must be an integer from 1 to 8")
            slots = []
            for slot in range(count):
                name = f"slots/slot_{slot:02d}.bin"
                info = by_name.get(name)
                if info is None or info.file_size != SLOT_BYTES or info.flag_bits & 1:
                    raise ProtocolError(f"{name} missing, encrypted, or not exactly 16 KiB")
                image = z.read(info)
                validate_slot(image, store_magic)
                slots.append((slot, image))
            return store_magic, slots
    except (OSError, KeyError, TypeError, ValueError, OverflowError, UnicodeDecodeError, zipfile.BadZipFile, json.JSONDecodeError) as exc:
        raise ProtocolError(f"invalid bank archive: {exc}") from exc


class MidiTransport:
    def __init__(self, port_name: str):
        try:
            import mido
        except ImportError as exc:
            raise ProtocolError("install mido and python-rtmidi first") from exc
        self.mido = mido
        self.port = mido.open_ioport(port_name)

    def send(self, frame: bytes) -> None:
        self.port.send(self.mido.Message("sysex", data=tuple(frame[1:-1])))

    def receive(self, timeout: float) -> bytes | None:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            msg = self.port.poll()
            if msg is not None and msg.type == "sysex":
                return b"\xF0" + bytes(msg.data) + b"\xF7"
            time.sleep(0.005)
        return None

    def close(self) -> None:
        self.port.close()


def exchange(port: MidiTransport, frame: bytes, session: int, seq: int,
             slot: int, accepted_offset: int,
             timeout: float, retries: int,
             retryable_nak_statuses: tuple[int, ...] = ()) -> tuple[int, int, int, int, int, bytes]:
    last_retryable_nak = None
    for _ in range(retries + 1):
        port.send(frame)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            raw = port.receive(deadline - time.monotonic())
            if raw is None:
                break
            try:
                reply = decode_frame(raw)
            except ProtocolError:
                continue
            command, sid, rseq, reply_slot, offset, payload = reply
            if sid != session or rseq != seq:
                continue
            if reply_slot != slot or len(payload) != 4:
                raise ProtocolError("ACK/NAK slot or payload shape mismatch")
            payload_offset = _get7(payload[1:4])
            if command == NAK:
                if payload[0] in retryable_nak_statuses:
                    if offset != accepted_offset or payload_offset != accepted_offset:
                        raise ProtocolError(
                            "retryable NAK header and payload offsets must both match expected accepted offset"
                        )
                    last_retryable_nak = payload[0]
                    break
                raise ProtocolError(f"device NAK status={payload[0]}, offset={offset}")
            if command != ACK or payload[0] not in (0, 1):
                raise ProtocolError("malformed ACK")
            if offset != accepted_offset or payload_offset != accepted_offset:
                raise ProtocolError("ACK header and payload offsets must both match expected accepted offset")
            return reply
    if last_retryable_nak is not None:
        raise ProtocolError(
            f"device NAK status={last_retryable_nak} after {retries + 1} COMMIT attempt(s)"
        )
    raise ProtocolError(f"no ACK for sequence {seq}")


def upload(port: MidiTransport, slots: list[tuple[int, bytes]], store_magic: int,
           timeout: float = 2.0, retries: int = 3) -> None:
    session = secrets.randbelow((1 << 21) - 1) + 1
    seq = 0
    exchange(port, encode_frame(HELLO, session, seq, 0x7F), session, seq, 0x7F, 0, timeout, retries)
    seq += 1
    for slot, image in slots:
        validate_slot(image, store_magic)
        payload = struct.pack("<HI", SLOT_BYTES, zlib.crc32(image) & 0xFFFFFFFF)
        begin = encode_frame(BEGIN, session, seq, slot, 0, payload)
        try:
            exchange(port, begin, session, seq, slot, 0, timeout, retries)
            seq += 1
            for offset in range(0, SLOT_BYTES, DATA_MAX):
                chunk = image[offset:offset + DATA_MAX]
                packet = encode_frame(DATA, session, seq, slot, offset, chunk)
                ack = exchange(port, packet, session, seq, slot, offset + len(chunk), timeout, retries)
                seq += 1
            packet = encode_frame(COMMIT, session, seq, slot, SLOT_BYTES)
            exchange(port, packet, session, seq, slot, SLOT_BYTES, timeout, retries,
                     retryable_nak_statuses=(ERR_NOT_SILENT,))
            seq += 1
        except Exception:
            abort = encode_frame(ABORT, session, seq, slot)
            try:
                exchange(port, abort, session, seq, slot, 0, timeout, 0)
            except Exception:
                pass  # platform inactivity timeout/reset is the fallback
            raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bank", type=Path)
    parser.add_argument("--port", required=True, help="duplex MIDI port with SysEx enabled")
    parser.add_argument("--timeout", type=float, default=2.0)
    parser.add_argument("--retries", type=int, default=3)
    args = parser.parse_args()
    port = None
    try:
        magic, slots = load_bank(args.bank)  # validate all slots before opening MIDI
        port = MidiTransport(args.port)
        upload(port, slots, magic, args.timeout, args.retries)
    except (OSError, ProtocolError) as exc:
        print(f"S7 upload failed: {exc}", file=sys.stderr)
        return 2
    finally:
        if port is not None:
            port.close()
    print(f"Device acknowledged {len(slots)} slot commit(s).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

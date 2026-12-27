import hashlib
import io
import json
import struct
import wave
import tempfile
import unittest
from unittest.mock import patch
import warnings
import zipfile
import zlib
from pathlib import Path

from tools.s760_s7_upload import (
    ACK, BEGIN, COMMIT, DATA, HELLO, SLOT_BYTES, SLOT_MAGIC, STORE_MAGIC,
    ProtocolError, decode_frame, encode_frame, load_bank, pack7, unpack7, upload, validate_slot,
)


def valid_slot():
    image = bytearray(b"\xff" * SLOT_BYTES)
    payload = bytearray(46)
    payload[:4] = b"S7PG"
    payload[4] = 1  # S7PG v1
    payload[5] = 0  # PCM16 little-endian
    struct.pack_into("<II", payload, 8, 44100, 1)
    struct.pack_into("<I", payload, 40, 2)
    payload[44:46] = b"\x00\x00"
    struct.pack_into("<III", image, 0, SLOT_MAGIC ^ STORE_MAGIC, len(payload),
                     zlib.crc32(payload) & 0xFFFFFFFF)
    image[12:12 + len(payload)] = payload
    return bytes(image)

from tools.s760_sample_pack import (
    MAX_MANIFEST_BYTES, MAX_WAV_FILE_BYTES, MAX_ZIP_ARCHIVE_BYTES, MAX_ZIP_ENTRIES, PackError, build_bank,
    validate_loop_metadata as validate_packer_loop_metadata,
)


class FakePort:
    def __init__(self, slot_delta=0, header_delta=0, payload_delta=0, drop_first=0, drop_command=None, drop_command_count=0, nak_command=None, nak_status=0, nak_command_count=0, nak_header_delta=0, nak_payload_delta=0):
        self.sent = []
        self.last = None
        self.slot_delta = slot_delta
        self.header_delta = header_delta
        self.payload_delta = payload_delta
        self.drop_remaining = drop_first
        self.drop_command = drop_command
        self.drop_command_remaining = drop_command_count
        self.nak_command = nak_command
        self.nak_status = nak_status
        self.nak_command_remaining = nak_command_count
        self.nak_header_delta = nak_header_delta
        self.nak_payload_delta = nak_payload_delta

    def send(self, message):
        self.last = message
        self.sent.append(message)

    def receive(self, timeout):
        command, session, seq, slot, offset, payload = decode_frame(self.last)
        if self.drop_remaining:
            self.drop_remaining -= 1
            return None
        if command == self.drop_command and self.drop_command_remaining:
            self.drop_command_remaining -= 1
            return None
        if command == DATA:
            ack_offset = offset + len(payload)
        elif command == COMMIT:
            ack_offset = SLOT_BYTES
        else:
            ack_offset = 0
        if command == self.nak_command and self.nak_command_remaining:
            self.nak_command_remaining -= 1
            nak_payload_offset = ack_offset + self.nak_payload_delta
            nak_header_offset = ack_offset + self.nak_header_delta
            nak_payload = bytes([self.nak_status, (nak_payload_offset >> 14) & 0x7F,
                                 (nak_payload_offset >> 7) & 0x7F, nak_payload_offset & 0x7F])
            return encode_frame(0x71, session, seq, slot, nak_header_offset, nak_payload)
        header_offset = ack_offset + self.header_delta
        payload_offset = ack_offset + self.payload_delta
        return encode_frame(ACK, session, seq, slot + self.slot_delta, header_offset,
                            bytes([0, (payload_offset >> 14) & 0x7F, (payload_offset >> 7) & 0x7F, payload_offset & 0x7F]))


def tiny_wav(frames=2):
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(44100)
        wav.writeframes(b"\x00\x00" * frames)
    return buffer.getvalue()


class ProtocolTests(unittest.TestCase):
    def test_7bit_all_byte_values(self):
        raw = bytes(range(256))
        self.assertEqual(unpack7(pack7(raw), len(raw)), raw)

    def test_shared_c_python_golden_hello_frame(self):
        golden = bytes.fromhex("f07d5337010148685602237f0000000000014d7ff7")
        self.assertEqual(encode_frame(HELLO, 0x123456, 0x123, 0x7F), golden)
        self.assertEqual(decode_frame(golden), (HELLO, 0x123456, 0x123, 0x7F, 0, b""))

    def test_frame_roundtrip_and_crc(self):
        raw = bytes(range(192))
        wire = encode_frame(DATA, 0x123456, 123, 7, 0x2345, raw)
        command, session, seq, slot, offset, payload = decode_frame(wire)
        self.assertEqual((command, session, seq, slot, offset, payload),
                         (DATA, 0x123456, 123, 7, 0x2345, raw))
        damaged = bytearray(wire)
        damaged[-5] ^= 1
        with self.assertRaises(ProtocolError):
            decode_frame(bytes(damaged))
        wrong_version = bytearray(wire)
        wrong_version[4] = 2
        with self.assertRaises(ProtocolError):
            decode_frame(bytes(wrong_version))

    def test_slot_record_and_corrupt_crc(self):
        image = valid_slot()
        validate_slot(image, STORE_MAGIC)
        with self.assertRaises(ProtocolError):
            validate_slot(image, STORE_MAGIC ^ 1)
        bad = bytearray(image)
        bad[12] ^= 1
        with self.assertRaises(ProtocolError):
            validate_slot(bytes(bad), STORE_MAGIC)
        bad_version = bytearray(image)
        bad_version[16] = 2
        payload_len = struct.unpack_from("<I", bad_version, 4)[0]
        struct.pack_into("<I", bad_version, 8,
                         zlib.crc32(bad_version[12:12 + payload_len]) & 0xFFFFFFFF)
        with self.assertRaises(ProtocolError):
            validate_slot(bytes(bad_version), STORE_MAGIC)

    def test_host_uploader_sends_complete_sequential_slot(self):
        port = FakePort()
        upload(port, [(0, valid_slot())], STORE_MAGIC)
        frames = [decode_frame(frame) for frame in port.sent]
        self.assertEqual(frames[0][0], HELLO)
        self.assertEqual(frames[1][0], BEGIN)
        data = [frame for frame in frames if frame[0] == DATA]
        self.assertEqual(len(data), 86)
        self.assertEqual([frame[4] for frame in data],
                         [n * 192 for n in range(86)])
        self.assertEqual(frames[-1][0], COMMIT)

    def test_uploader_retries_when_ack_is_lost(self):
        port = FakePort(drop_first=1)
        upload(port, [(0, valid_slot())], STORE_MAGIC, timeout=0.01, retries=1)
        frames = [decode_frame(frame) for frame in port.sent]
        self.assertEqual(frames[0][0], HELLO)
        self.assertEqual(frames[1][0], HELLO)
        self.assertEqual(frames[0], frames[1])

    def test_uploader_aborts_when_begin_ack_remains_lost(self):
        port = FakePort(drop_command=BEGIN, drop_command_count=2)
        with self.assertRaises(ProtocolError):
            upload(port, [(0, valid_slot())], STORE_MAGIC, timeout=0.01, retries=1)
        abort = decode_frame(port.sent[-1])
        self.assertEqual(abort[0], 5)  # ABORT
        self.assertEqual(abort[2], 1)  # original BEGIN sequence: lost ACK recovery
        self.assertEqual(abort[4], 0)
        self.assertEqual(abort[5], b"")

    def test_uploader_retries_commit_after_temporary_not_silent_nak(self):
        port = FakePort(nak_command=COMMIT, nak_status=27, nak_command_count=1)
        upload(port, [(0, valid_slot())], STORE_MAGIC, timeout=0.01, retries=1)
        commits = [frame for frame in port.sent if decode_frame(frame)[0] == COMMIT]
        self.assertEqual(len(commits), 2)
        self.assertEqual(commits[0], commits[1])

    def test_uploader_rejects_retryable_commit_nak_offset_mismatches(self):
        ports = (
            FakePort(nak_command=COMMIT, nak_status=27, nak_command_count=1,
                     nak_header_delta=1),
            FakePort(nak_command=COMMIT, nak_status=27, nak_command_count=1,
                     nak_payload_delta=1),
        )
        for port in ports:
            with self.subTest(port=port):
                with self.assertRaises(ProtocolError):
                    upload(port, [(0, valid_slot())], STORE_MAGIC, timeout=0.01, retries=1)
                commands = [decode_frame(frame)[0] for frame in port.sent]
                self.assertEqual(commands.count(COMMIT), 1)
                self.assertEqual(commands[-1], 5)  # ABORT after invalid retryable NAK

    def test_uploader_does_not_retry_fatal_commit_nak(self):
        port = FakePort(nak_command=COMMIT, nak_status=28, nak_command_count=1)
        with self.assertRaises(ProtocolError):
            upload(port, [(0, valid_slot())], STORE_MAGIC, timeout=0.01, retries=3)
        commands = [decode_frame(frame)[0] for frame in port.sent]
        self.assertEqual(commands.count(COMMIT), 1)
        self.assertEqual(commands[-1], 5)  # ABORT after fatal flash error

    def test_uploader_rejects_ack_slot_and_offset_mismatches(self):
        for port in (FakePort(slot_delta=-1), FakePort(header_delta=1), FakePort(payload_delta=1)):
            with self.assertRaises(ProtocolError):
                upload(port, [(0, valid_slot())], STORE_MAGIC)

    def test_noncanonical_7bit_high_map_and_crc_are_rejected(self):
        from tools.s760_s7_upload import crc16
        wire = bytearray(encode_frame(DATA, 0x1234, 7, 1, 0, b"\x01"))
        wire[17] |= 0x02  # unused high-map bit in the final one-byte group
        value = crc16(bytes(wire[4:-4]))
        wire[-4:-1] = bytes(((value >> 14) & 0x7F, (value >> 7) & 0x7F, value & 0x7F))
        with self.assertRaises(ProtocolError):
            decode_frame(bytes(wire))
        wire = bytearray(encode_frame(HELLO, 0x1234, 7, 0x7F))
        wire[-4] |= 0x04  # CRC field must fit uint16, not merely 21 bits
        with self.assertRaises(ProtocolError):
            decode_frame(bytes(wire))

    def test_24_8_loop_bounds_and_sentinel(self):
        image = bytearray(valid_slot())
        validate_slot(bytes(image), STORE_MAGIC)
        struct.pack_into("<I", image, 32, 257)  # one frame permits at most 256
        length = struct.unpack_from("<I", image, 4)[0]
        struct.pack_into("<I", image, 8, zlib.crc32(image[12:12 + length]) & 0xFFFFFFFF)
        with self.assertRaises(ProtocolError):
            validate_slot(bytes(image), STORE_MAGIC)
        for loop_start, loop_end in ((1, 0), (0, 1)):
            image = bytearray(valid_slot())
            struct.pack_into("<II", image, 36, loop_start, loop_end)
            length = struct.unpack_from("<I", image, 4)[0]
            struct.pack_into("<I", image, 8, zlib.crc32(image[12:12 + length]) & 0xFFFFFFFF)
            with self.assertRaises(ProtocolError):
                validate_slot(bytes(image), STORE_MAGIC)

    def test_sample_packer_validates_manifest_structure_and_wav_names(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wav_zip = root / "samples.zip"
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("one.wav", tiny_wav())
            manifest = root / "manifest.json"
            output = root / "out.s7bank"

            manifest.write_text("[]", encoding="utf-8")
            with self.assertRaises(PackError):
                build_bank(manifest, wav_zip, [1], output)

            sample = {"index": 1, "wav": "one.wav", "frames": 2, "bytes": 4}
            manifest.write_text(json.dumps({"samples": [sample, sample]}), encoding="utf-8")
            with self.assertRaises(PackError):
                build_bank(manifest, wav_zip, [1], output)

            unsafe = dict(sample, wav="../one.wav")
            manifest.write_text(json.dumps({"samples": [unsafe]}), encoding="utf-8")
            with self.assertRaises(PackError):
                build_bank(manifest, wav_zip, [1], output)

            manifest.write_text(json.dumps({"samples": [sample]}), encoding="utf-8")
            result = build_bank(manifest, wav_zip, [1], output)
            self.assertEqual(result["slots_used"], 1)
            self.assertEqual(result["source_manifest_sha256"],
                             hashlib.sha256(manifest.read_bytes()).hexdigest())
            self.assertTrue(output.exists())

    def test_sample_packer_rejects_oversized_zip_before_parsing_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wav_zip = root / "oversized.zip"
            with wav_zip.open("wb") as archive_file:
                archive_file.truncate(MAX_ZIP_ARCHIVE_BYTES + 1)
            manifest = root / "manifest.json"
            manifest.write_text(json.dumps({
                "samples": [{"index": 1, "wav": "one.wav", "frames": 2, "bytes": 4}]
            }), encoding="utf-8")
            with patch("tools.s760_sample_pack.zipfile.ZipFile") as zip_open:
                with self.assertRaises(PackError):
                    build_bank(manifest, wav_zip, [1], root / "out.s7bank")
                zip_open.assert_not_called()

    def test_sample_packer_rejects_excessive_zip_entry_count(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wav_zip = root / "samples.zip"
            with zipfile.ZipFile(wav_zip, "w") as archive:
                for index in range(MAX_ZIP_ENTRIES + 1):
                    archive.writestr(f"unused/{index:05d}.bin", b"")
            manifest = root / "manifest.json"
            manifest.write_text(json.dumps({
                "samples": [{"index": 1, "wav": "one.wav", "frames": 2, "bytes": 4}]
            }), encoding="utf-8")
            with self.assertRaises(PackError):
                build_bank(manifest, wav_zip, [1], root / "out.s7bank")

    def test_sample_packer_rejects_oversized_manifest_and_wav(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wav_zip = root / "samples.zip"
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("one.wav", tiny_wav())
            manifest = root / "manifest.json"
            output = root / "out.s7bank"
            manifest.write_bytes(b" " * (MAX_MANIFEST_BYTES + 1))
            with self.assertRaises(PackError):
                build_bank(manifest, wav_zip, [1], output)

            manifest.write_text(json.dumps({
                "samples": [{"index": 1, "wav": "one.wav", "frames": 2, "bytes": 4}]
            }), encoding="utf-8")
            with zipfile.ZipFile(wav_zip, "w") as archive:
                archive.writestr("one.wav", b"X" * (MAX_WAV_FILE_BYTES + 1))
            with self.assertRaises(PackError):
                build_bank(manifest, wav_zip, [1], output)

    def test_packer_uses_same_24_8_bounds(self):
        validate_packer_loop_metadata(1, 256, 1, 256, 0, 0)
        with self.assertRaises(ValueError):
            validate_packer_loop_metadata(1, 257, 0, 0, 0, 0)
        with self.assertRaises(ValueError):
            validate_packer_loop_metadata(1, 1, 1, 0, 0, 0)

    def test_bank_json_root_and_archive_bounds(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.s7bank"
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("bank.json", "[]")
            with self.assertRaises(ProtocolError):
                load_bank(path)
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("bank.json", " " * 65537)
            with self.assertRaises(ProtocolError):
                load_bank(path)
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("bank.json", "null")
            with self.assertRaises(ProtocolError):
                load_bank(path)
            typed_meta = json.dumps({
                "format": "S760-FM1-S7BANK", "format_version": 1,
                "store_magic": [], "slots_used": 1
            })
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("bank.json", typed_meta)
            with self.assertRaises(ProtocolError):
                load_bank(path)
            with warnings.catch_warnings():
                warnings.simplefilter("ignore", UserWarning)
                with zipfile.ZipFile(path, "w") as archive:
                    archive.writestr("bank.json", "{}")
                    archive.writestr("bank.json", "{}")
            with self.assertRaises(ProtocolError):
                load_bank(path)

    def test_size_and_padding_rejected(self):
        with self.assertRaises(ProtocolError):
            validate_slot(b"\xff" * (SLOT_BYTES - 1), STORE_MAGIC)
        bad = bytearray(valid_slot())
        bad[-1] = 0
        with self.assertRaises(ProtocolError):
            validate_slot(bytes(bad), STORE_MAGIC)


if __name__ == "__main__":
    unittest.main()

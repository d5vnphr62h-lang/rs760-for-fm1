import struct
import unittest
import zlib

from tools.s760_s7_upload import (
    DATA, SLOT_BYTES, SLOT_MAGIC, STORE_MAGIC,
    ProtocolError, decode_frame, encode_frame, pack7, unpack7, validate_slot,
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


class ProtocolTests(unittest.TestCase):
    def test_7bit_all_byte_values(self):
        raw = bytes(range(256))
        self.assertEqual(unpack7(pack7(raw), len(raw)), raw)

    def test_frame_roundtrip_and_crc(self):
        raw = bytes(range(192))
        wire = encode_frame(DATA, 0x123456, 123, 7, 0x2345, raw)
        command, session, seq, offset, payload = decode_frame(wire)
        self.assertEqual((command, session, seq, offset, payload),
                         (DATA, 0x123456, 123, 0x2345, raw))
        damaged = bytearray(wire)
        damaged[-5] ^= 1
        with self.assertRaises(ProtocolError):
            decode_frame(bytes(damaged))

    def test_slot_record_and_corrupt_crc(self):
        image = valid_slot()
        validate_slot(image, STORE_MAGIC)
        with self.assertRaises(ProtocolError):
            validate_slot(image, STORE_MAGIC ^ 1)
        bad = bytearray(image)
        bad[12] ^= 1
        with self.assertRaises(ProtocolError):
            validate_slot(bytes(bad), STORE_MAGIC)

    def test_size_and_padding_rejected(self):
        with self.assertRaises(ProtocolError):
            validate_slot(b"\xff" * (SLOT_BYTES - 1), STORE_MAGIC)
        bad = bytearray(valid_slot())
        bad[-1] = 0
        with self.assertRaises(ProtocolError):
            validate_slot(bytes(bad), STORE_MAGIC)


if __name__ == "__main__":
    unittest.main()

"""Cross-protocol check: S7 SysEx v1 (this repo) versus fm1-interop-specs v0.3.

Both use the placeholder manufacturer ID 0x7D. This test establishes, byte for
byte, that a receiver can tell them apart from the bytes that follow 0x7D, that
neither parser accepts the other's frames, and what carrying a 16 KiB slot image
over v0.3 would cost. It is a host-side model check. It proves nothing about
firmware, a real MIDI endpoint or hardware.

Spec reference: fm1-interop-specs @ bab2aa2 (SPEC.md v0.3).
Optional: set INTERSPECS_VECTORS to .../test-vectors/v0.3-vectors.json to also
run every published v0.3 rx frame through the demultiplexer.
"""
import json, os, sys, unittest
from math import ceil
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import s760_s7_upload as s7  # noqa: E402


def v03_frame(typ, msg_id, seq, total, payload=b""):
    body = bytes((0x03, typ, msg_id, seq, total)) + bytes(payload)
    chk = 0x2A
    for b in body:
        chk ^= b
    return b"\xF0\x7D" + body + bytes((chk & 0x7F,)) + b"\xF7"


def classify(msg: bytes) -> str:
    """Proposed namespace rule: look at the bytes after manufacturer ID 0x7D."""
    if len(msg) < 4 or msg[0] != 0xF0 or msg[-1] != 0xF7 or msg[1] != 0x7D:
        return "other"
    if msg[2:4] == b"\x53\x37":
        return "s7"
    if msg[2] == 0x03:
        return "interop-v0.3"
    return "unknown"


def v03_validate(msg: bytes) -> str:
    """Steps 1-7 of SPEC.md section 3, returns the step name that rejected."""
    if len(msg) < 9 or msg[0] != 0xF0 or msg[-1] != 0xF7:
        return "envelope"
    if msg[1] != 0x7D:
        return "manufacturer"
    if msg[2] != 0x03:
        return "version"
    n = len(msg) - 9
    if n > 16:
        return "payload_length"
    if any(b > 0x7F for b in msg[1:-1]):
        return "7bit"
    chk = 0x2A
    for b in msg[2:-2]:
        chk ^= b
    if msg[-2] != (chk & 0x7F):
        return "checksum"
    if msg[3] not in (1, 2, 3):
        return "type"
    return "ok"


class DemuxTests(unittest.TestCase):
    def s7_frames(self):
        sess = 0x123456 & 0x1FFFFF
        yield s7.encode_frame(0x01, sess, 0, 0x7F)
        yield s7.encode_frame(0x02, sess, 1, 3, 0, bytes(6))
        yield s7.encode_frame(0x03, sess, 2, 3, 0, bytes(range(192)))
        yield s7.encode_frame(0x04, sess, 3, 3, 16384)
        yield s7.encode_frame(0x05, sess, 4, 3, 0)
        for cmd in (0x70, 0x71):
            yield s7.encode_frame(cmd, sess, 5, 3, 0, bytes(4))

    def test_s7_frames_are_never_interop_v03(self):
        for f in self.s7_frames():
            self.assertEqual(classify(f), "s7")
            self.assertEqual(v03_validate(f), "version")  # rejected before any state change

    def test_v03_frames_are_never_s7(self):
        frames = [v03_frame(1, m, s, t, bytes(range(n)))
                  for m in (0, 1, 0x53, 0x7F) for t in (1, 127) for s in (0, t - 1) for n in (0, 1, 16)]
        frames += [v03_frame(2, 5, 0, 1), v03_frame(3, 5, 0, 1, b"\x03")]
        for f in frames:
            self.assertEqual(classify(f), "interop-v0.3")
            self.assertEqual(v03_validate(f), "ok")
            with self.assertRaises(s7.ProtocolError):
                s7.decode_frame(f)

    def test_exhaustive_header_disjointness(self):
        # Every v0.3 header starts 7D 03; every S7 header starts 7D 53 37.
        for m in range(128):
            f = v03_frame(1, m, 0, 1)
            self.assertEqual(classify(f), "interop-v0.3")
        self.assertNotEqual(0x03, 0x53)

    def test_historical_v02_collision_is_documented(self):
        # v0.2 had no version byte: F0 7D msg_id seq total ... The only v0.2 headers
        # that look like an S7 prefix are msg_id 0x53 with seq 0x37. v0.2 is superseded.
        v02_like = b"\xF0\x7D\x53\x37\x40\x00\xF7"
        self.assertEqual(classify(v02_like), "s7")
        with self.assertRaises(s7.ProtocolError):
            s7.decode_frame(v02_like)

    def test_published_v03_vectors_if_available(self):
        path = os.environ.get("INTERSPECS_VECTORS")
        if not path or not Path(path).exists():
            self.skipTest("INTERSPECS_VECTORS not set")
        d = json.load(open(path))
        seen = 0
        for sc in d["scenarios"]:
            for st in sc["steps"]:
                rx = st.get("rx")
                if not rx:
                    continue
                msg = bytes.fromhex(rx.replace(" ", ""))
                if v03_validate(msg) == "ok" or msg[2:3] == b"\x03" or msg[2:3] == b"\x02":
                    self.assertNotEqual(classify(msg), "s7", sc["id"])
                with self.assertRaises(s7.ProtocolError):
                    s7.decode_frame(msg)
                seen += 1
        self.assertGreater(seen, 20)


class CapacityTests(unittest.TestCase):
    def test_slot_image_does_not_fit_one_v03_message(self):
        raw = 16384
        encoded = ceil(raw * 8 / 7)          # payload bytes must be 7-bit
        max_msg = 127 * 16                   # SPEC.md section 4
        self.assertEqual(max_msg, 2032)
        self.assertGreater(encoded, max_msg)
        messages = ceil(encoded / max_msg)
        frames = ceil(encoded / 16)
        # Recorded as numbers in docs/interop-s7-vs-v03.md
        self.assertEqual((encoded, messages, frames), (18725, 10, 1171))

    def test_s7_slot_transfer_frame_count(self):
        data_frames = ceil(16384 / 192)
        self.assertEqual(data_frames, 86)


if __name__ == "__main__":
    unittest.main()

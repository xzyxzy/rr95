#!/usr/bin/env python3
"""Exercise the standalone converter and independently verify the RRM format."""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

CONVERTER = Path(sys.argv.pop(1)).resolve()


def mp3():
    frame = b"\xff\xfb\x90\x00" + bytes(413)
    return b"ID3\x04\x00\x00\x00\x00\x00\x0a" + bytes(10) + frame * 24


def decode(data):
    magic, version, header, kind, length, nonce, checksum, reserved = struct.unpack("<8sHH4sQQII", data[:40])
    assert (magic, version, header, kind, reserved) == (b"RR95RRM\0", 1, 40, b"MP3 ", 0)
    assert len(data) == 40 + length
    state = nonce ^ 0x72C4A918E5B36D0F or 0x9E3779B97F4A7C15
    mask = (1 << 64) - 1
    output = bytearray(data[40:])
    for at in range(0, len(output), 8):
        state ^= state >> 12
        state ^= state << 25 & mask
        state ^= state >> 27
        word = (state * 0x2545F4914F6CDD1D & mask).to_bytes(8, "little")
        for i in range(min(8, len(output) - at)):
            output[at + i] ^= word[i]
    assert zlib.crc32(output) == checksum
    return output


class ConverterTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="rr95-rrm-converter-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.source = self.root / "inputs"
        self.output = self.root / "output" / "nested"
        self.source.mkdir()

    def run_converter(self, source, expected):
        result = subprocess.run([str(CONVERTER), str(source), str(self.output)], capture_output=True, timeout=30)
        self.assertEqual(result.returncode, expected, (result.stdout, result.stderr))
        return result

    def test_file_exact_bytes_and_overwrite_refusal(self):
        source = self.source / "HB_TRIP.mp3"
        source.write_bytes(mp3())
        self.run_converter(source, 0)
        output = self.output / "HB_TRIP.rrm"
        before = output.read_bytes()
        self.assertEqual(decode(before), mp3())
        self.assertNotEqual(before[40:44], mp3()[:4])
        self.assertEqual(source.read_bytes(), mp3())
        self.run_converter(source, 1)
        self.assertEqual(output.read_bytes(), before)
        self.assertFalse(list(self.output.glob("*.tmp-*")))

    def test_folder_preserves_names_and_skips_other_files(self):
        for name in ["HB_PASS.mp3", "sg_super.MP3", "with spaces.mp3"]:
            (self.source / name).write_bytes(mp3())
        (self.source / "ignore.txt").write_text("not music")
        (self.source / "folder.mp3").mkdir()
        self.run_converter(self.source, 0)
        self.assertEqual({p.name for p in self.output.iterdir()}, {"HB_PASS.rrm", "sg_super.rrm", "with spaces.rrm"})
        for path in self.output.iterdir():
            self.assertEqual(decode(path.read_bytes()), mp3())

    def test_invalid_input_does_not_leave_output(self):
        for name, content in [("empty.mp3", b""), ("not-music.mp3", b"not an MP3")]:
            source = self.source / name
            source.write_bytes(content)
            self.run_converter(source, 1)
            self.assertEqual(source.read_bytes(), content)
        self.assertFalse(list(self.output.iterdir()))

    def test_folder_failure_still_converts_other_inputs(self):
        (self.source / "valid.mp3").write_bytes(mp3())
        (self.source / "bad.mp3").write_bytes(b"bad")
        self.run_converter(self.source, 1)
        self.assertEqual(decode((self.output / "valid.rrm").read_bytes()), mp3())
        self.assertFalse((self.output / "bad.rrm").exists())

    def test_empty_missing_and_oversized_inputs(self):
        self.run_converter(self.source, 1)
        self.run_converter(self.source / "missing.mp3", 1)
        source = self.source / "oversized.mp3"
        with source.open("wb") as stream:
            stream.truncate(64 * 1024 * 1024 + 1)
        self.run_converter(source, 1)
        self.assertFalse(list(self.output.iterdir()))

    def test_usage(self):
        result = subprocess.run([str(CONVERTER)], capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"Usage:", result.stderr)


if __name__ == "__main__":
    unittest.main()

import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

PROJECT = Path(__file__).resolve().parent.parent
TOOL = PROJECT / "tools" / "clouds3do" / "extract_3do_clouds.py"

CCB_BGND = 0x20
CCB_PACKED = 0x200
CCB_CCBPRE = 0x00400000
BASE_FLAGS = 0x7FAE4000
BPP_CODE = {1: 1, 2: 2, 4: 3, 6: 4, 8: 5, 16: 6}

PAL = [0x0000, 0xFC00, 0x03E0, 0x001F, 0x0421, 0x0842, 0x0C63, 0x1084,
       0x14A5, 0x18C6, 0x1CE7, 0x2108, 0x2529, 0x294A, 0x2D6B, 0x318C]


class BitWriter:
    def __init__(self):
        self.bits = []

    def put(self, value, count):
        for i in range(count - 1, -1, -1):
            self.bits.append((value >> i) & 1)

    def align(self, words_min=2):
        while len(self.bits) % 32 or len(self.bits) < 32 * words_min:
            self.bits.append(0)

    def data(self):
        out = bytearray()
        for i in range(0, len(self.bits), 8):
            byte = 0
            for bit in self.bits[i:i + 8]:
                byte = (byte << 1) | bit
            out.append(byte)
        return bytes(out)


def expand(value):
    return (value << 3) | (value >> 2)


def to_rgba(color):
    if color is None:
        return (0, 0, 0, 0)
    return (expand((color >> 10) & 31), expand((color >> 5) & 31), expand(color & 31), 255)


class Fixture:
    def __init__(self, bpp, coded=True, packed=False, ccbpre=True, bgnd=False, pluta=0):
        self.bpp, self.coded, self.packed = bpp, coded, packed
        self.ccbpre, self.bgnd, self.pluta = ccbpre, bgnd, pluta

    def color(self, value):
        if not self.coded:
            if self.bpp == 16:
                color = value & 0x7FFF
            else:
                r, g, b = value >> 5, (value >> 2) & 7, value & 3
                color = ((r << 2 | r >> 1) << 10) | ((g << 2 | g >> 1) << 5) | (b << 3 | b << 1 | b >> 1)
        elif self.bpp == 6:
            color = PAL[value & 0x1F] & 0x7FFF
        elif self.bpp == 8:
            color = PAL[value & 0x1F] & 0x7FFF
        else:
            upper = (self.pluta << 1) & 0x1F & ~((1 << self.bpp) - 1)
            color = PAL[upper | value] & 0x7FFF
        if color == 0 and not self.bgnd:
            return None
        return color

    def pre0(self, height):
        return (height - 1) << 6 | (0 if self.coded else 0x10) | BPP_CODE[self.bpp] | 0x80000000

    def unpacked(self, rows):
        self.height, self.width = len(rows), len(rows[0])
        row_bits = self.width * self.bpp
        words = max(2, (row_bits + 31) // 32)
        writer = BitWriter()
        for row in rows:
            start = len(writer.bits)
            for value in row:
                writer.put(value, self.bpp)
            while len(writer.bits) - start < words * 32:
                writer.bits.append(0)
        self.pixels = writer.data()
        offset = words - 2
        self.pre1 = (offset << 24 if self.bpp < 8 else offset << 16) | (self.width - 1)
        self.expected = [[self.color(v) for v in row] for row in rows]
        return self

    def packed_rows(self, width, rows):
        self.packed = True
        self.height, self.width = len(rows), width
        self.pre1 = width - 1
        out = b""
        expected = []
        for packets in rows:
            writer = BitWriter()
            writer.put(0, 8 if self.bpp < 8 else 16)
            line = [None] * width
            x = 0
            for packet in packets:
                if packet[0] == "lit":
                    writer.put(1, 2)
                    writer.put(len(packet[1]) - 1, 6)
                    for value in packet[1]:
                        writer.put(value, self.bpp)
                        line[x] = self.color(value)
                        x += 1
                elif packet[0] == "skip":
                    writer.put(2, 2)
                    writer.put(packet[1] - 1, 6)
                    x += packet[1]
                elif packet[0] == "rep":
                    writer.put(3, 2)
                    writer.put(packet[2] - 1, 6)
                    writer.put(packet[1], self.bpp)
                    for _ in range(packet[2]):
                        line[x] = self.color(packet[1])
                        x += 1
            writer.put(0, 2)
            writer.align()
            data = bytearray(writer.data())
            words = len(data) // 4
            if self.bpp < 8:
                data[0] = words - 2
            else:
                data[0:2] = struct.pack(">H", words - 2)
            out += bytes(data)
            expected.append(line)
        self.pixels = out
        self.expected = expected
        return self

    def cel(self):
        flags = BASE_FLAGS | self.pluta
        if self.packed:
            flags |= CCB_PACKED
        if self.ccbpre:
            flags |= CCB_CCBPRE
        if self.bgnd:
            flags |= CCB_BGND
        pre0 = self.pre0(self.height)
        ccb = [flags, 0, 0, 0, 0, 0, 0x100000, 0, 0, 0x10000, 0, 0, 0x1F001F00, pre0, self.pre1,
               self.width, self.height]
        out = b"CCB " + struct.pack(">II", 0x50, 0) + struct.pack(">17I", *ccb)
        out += b"PLUT" + struct.pack(">II", 0x2C, 16) + struct.pack(">16H", *([0x7FFF] * 16))
        out += b"XTRA" + struct.pack(">I", 16) + bytes(8)
        body = self.pixels
        if not self.ccbpre:
            body = struct.pack(">I", pre0) + (b"" if self.packed else struct.pack(">I", self.pre1)) + body
        out += b"PDAT" + struct.pack(">I", 8 + len(body)) + body
        return out


def build_cels():
    four = Fixture(4, packed=True, bgnd=True).packed_rows(8, [
        [("skip", 2), ("lit", [0, 1, 2]), ("rep", 3, 2)],
        [],
        [("rep", 15, 8)],
    ])
    cels = [
        four,
        Fixture(4).unpacked([[0, 1, 2, 3, 4, 5], [15, 14, 13, 0, 0, 12]]),
        Fixture(8, ccbpre=False).unpacked([[0x00, 0x21, 0xE2, 0x43], [0x0F, 0x0E, 0x80, 0xEF]]),
        Fixture(16, coded=False).unpacked([[0x0000, 0x8000, 0x7FFF], [0x1234, 0x8421, 0x03E0]]),
        Fixture(8, packed=True, ccbpre=False).packed_rows(5, [
            [("lit", [0x22, 0x00, 0xE3])],
            [("skip", 1), ("rep", 0x2F, 4)],
        ]),
        Fixture(16, coded=False, packed=True).packed_rows(4, [
            [("lit", [0x7C00, 0x0000]), ("rep", 0x801F, 2)],
            [("skip", 3), ("lit", [0x03E0])],
        ]),
        Fixture(1, pluta=5).unpacked([[0, 1, 1, 0, 1, 0, 0, 1, 1]]),
        Fixture(2, pluta=3).unpacked([[0, 1, 2, 3], [3, 2, 1, 0]]),
        Fixture(6).unpacked([[0x00, 0x21, 0x0F, 0x2F, 0x20]]),
        Fixture(8, coded=False).unpacked([[0x00, 0xE0, 0x1C, 0x03, 0xFF, 0x49]]),
        Fixture(2, packed=True).packed_rows(6, [
            [("lit", [1, 2, 3]), ("rep", 0, 2), ("lit", [3])],
            [("rep", 2, 6)],
        ]),
    ]
    while len(cels) < 15:
        n = len(cels)
        cels.append(Fixture(4, packed=True).packed_rows(3 + n % 3, [[("rep", n, 2)], [("skip", 1), ("lit", [1])]]))
    return cels


def resource_file(resources):
    table_pos = 0x30
    table_size = 16 + 32 * len(resources)
    position = table_pos + table_size
    records = b""
    payload = b""
    for kind, number, data in resources:
        records += kind + struct.pack(">iiiI", number, position + len(payload), len(data), 0) + bytes(12)
        payload += data + bytes((-len(data)) % 4)
    header = b"RSRC" + struct.pack(">II", 0x30, 2) + bytes(4) + struct.pack(">II", table_pos, table_size)
    header += bytes(table_pos - len(header))
    table = b"RTBL" + struct.pack(">III", table_size, len(resources), 0) + records
    return header + table + payload


def dir_entry(name, flags, avatar, byte_count, kind=b"    "):
    blocks = (byte_count + 2047) // 2048
    return (struct.pack(">II", flags, 0x1234) + kind + struct.pack(">IIIII", 2048, byte_count, blocks, 0, 0)
            + name.encode("latin-1").ljust(32, b"\0") + struct.pack(">II", 0, avatar))


def dir_block(entries):
    body = b"".join(entries)
    return (struct.pack(">iiIII", -1, -1, 0, 20 + len(body), 20) + body).ljust(2048, b"\0")


def opera_image(file_name, file_data):
    blocks_needed = 3 + (len(file_data) + 2047) // 2048
    volume = bytes([1]) + b"\x5a" * 5 + bytes([1, 0]) + bytes(32) + b"CD-ROM".ljust(32, b"\0")
    volume += struct.pack(">IIIIIIII", 0xABCD, 2048, blocks_needed, 0x5678, 1, 2048, 0, 1)
    blocks = [volume.ljust(2048, b"\0"),
              dir_block([dir_entry("Rash", 0x80000007, 2, 2048, b"*dir")]),
              dir_block([dir_entry("Other.txt", 2, 3, 5),
                         dir_entry(file_name, 0x80000002, 3, len(file_data), b"rsrc")])]
    padded = file_data + bytes((-len(file_data)) % 2048)
    blocks += [padded[i:i + 2048] for i in range(0, len(padded), 2048)]
    return blocks


def raw_sectors(blocks):
    out = b""
    for number, block in enumerate(blocks):
        lba = number + 150
        msf = bytes((lba // 4500, (lba // 75) % 60, lba % 75))
        out += b"\x00" + b"\xff" * 10 + b"\x00" + msf + b"\x01" + block + bytes(288)
    return out


def read_png(path):
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    position, idat, width, height = 8, b"", 0, 0
    while position < len(data):
        size, = struct.unpack(">I", data[position:position + 4])
        tag = data[position + 4:position + 8]
        body = data[position + 8:position + 8 + size]
        if tag == b"IHDR":
            width, height, depth, kind = struct.unpack(">IIBB", body[:10])
            assert (depth, kind) == (8, 6)
        elif tag == b"IDAT":
            idat += body
        position += 12 + size
    raw = zlib.decompress(idat)
    stride = 1 + width * 4
    rows = []
    for y in range(height):
        line = raw[y * stride:(y + 1) * stride]
        assert line[0] == 0
        rows.append([tuple(line[1 + 4 * x:5 + 4 * x]) for x in range(width)])
    return rows


class ExtractCloudsTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.cels = build_cels()

    def resources(self, skip=None, palette=True):
        items = []
        if palette:
            items.append((b"PAL ", 1, b"PLUT" + struct.pack(">II", 12 + 2 * len(PAL), len(PAL)) + struct.pack(">%dH" % len(PAL), *PAL)))
        items.append((b"PAL ", 2, b"PLUT" + struct.pack(">II", 14, 1) + struct.pack(">H", 0x7FFF)))
        for i, cel in enumerate(self.cels):
            if 0x4B + i != skip:
                items.append((b"CEL ", 0x4B + i, cel.cel()))
        items.append((b"CEL ", 0x4A, self.cels[0].cel()))
        return resource_file(items)

    def write_disc(self, raw=True, **options):
        blocks = opera_image("RashOpt.RSRC", self.resources(**options))
        if raw:
            (self.root / "Road Rash.bin").write_bytes(raw_sectors(blocks))
            (self.root / "Road Rash.cue").write_text('FILE "Road Rash.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n')
            return self.root / "Road Rash.cue"
        (self.root / "road.iso").write_bytes(b"".join(blocks))
        return self.root / "road.iso"

    def run_tool(self, source):
        out = self.root / "out"
        result = subprocess.run([sys.executable, str(TOOL), str(source), str(out)],
                                capture_output=True, text=True, cwd=PROJECT)
        return result, out

    def check_pixels(self, out):
        for i, cel in enumerate(self.cels):
            rows = read_png(out / ("cloud%02d.png" % i))
            want = [[to_rgba(color) for color in row] for row in cel.expected]
            self.assertEqual(rows, want, "cloud%02d (%d bpp, %s)" % (i, cel.bpp, "packed" if cel.packed else "unpacked"))

    def test_raw_cue_decodes_every_cel_exactly(self):
        result, out = self.run_tool(self.write_disc())
        self.assertEqual(result.returncode, 0, result.stderr)
        self.check_pixels(out)
        lines = result.stdout.strip().splitlines()
        self.assertEqual(len(lines), 15)
        self.assertTrue(lines[0].startswith("cloud00 CEL 0x4B: 8x3 4bpp packed coded PIXC 0x1F001F00"), lines[0])
        self.assertIn("4bpp unpacked coded", lines[1])
        self.assertIn("16bpp unpacked uncoded", lines[3])
        self.assertIn("8bpp packed coded", lines[4])

    def test_alpha_marks_transparency_and_bgnd(self):
        self.write_disc()
        result, out = self.run_tool(self.root / "Road Rash.bin")
        self.assertEqual(result.returncode, 0, result.stderr)
        packed = read_png(out / "cloud00.png")
        self.assertEqual([p[3] for p in packed[0]], [0, 0, 255, 255, 255, 255, 255, 0])
        self.assertEqual(packed[0][2], (0, 0, 0, 255))
        self.assertEqual([p[3] for p in packed[1]], [0] * 8)
        unpacked = read_png(out / "cloud01.png")
        self.assertEqual([p[3] for p in unpacked[0]], [0, 255, 255, 255, 255, 255])
        self.assertEqual(unpacked[0][1], (255, 0, 0, 255))
        direct = read_png(out / "cloud03.png")
        self.assertEqual([p[3] for p in direct[0]], [0, 0, 255])

    def test_plain_2048_byte_image(self):
        result, out = self.run_tool(self.write_disc(raw=False))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.check_pixels(out)

    def test_missing_cel_is_named(self):
        result, _ = self.run_tool(self.write_disc(skip=0x50))
        self.assertEqual(result.returncode, 1)
        self.assertIn("missing cloud CEL resources 0x50", result.stderr)

    def test_missing_palette_is_named(self):
        result, _ = self.run_tool(self.write_disc(palette=False))
        self.assertEqual(result.returncode, 1)
        self.assertIn("no PAL resource 1", result.stderr)

    def test_missing_resource_file_lists_folder(self):
        blocks = opera_image("Something.else", b"RSRC")
        (self.root / "other.iso").write_bytes(b"".join(blocks))
        result, _ = self.run_tool(self.root / "other.iso")
        self.assertEqual(result.returncode, 1)
        self.assertIn("no /Rash/rashOpt.rsrc", result.stderr)
        self.assertIn("Something.else", result.stderr)

    def test_missing_and_wrong_files(self):
        result, _ = self.run_tool(self.root / "nothing.bin")
        self.assertEqual(result.returncode, 1)
        self.assertIn("does not exist", result.stderr)
        (self.root / "junk.bin").write_bytes(bytes(5000))
        result, _ = self.run_tool(self.root / "junk.bin")
        self.assertEqual(result.returncode, 1)
        self.assertIn("not a 3DO (Opera) disc image", result.stderr)


if __name__ == "__main__":
    unittest.main()

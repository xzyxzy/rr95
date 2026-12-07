import contextlib
import importlib.util
import io
from pathlib import Path
import struct
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("ps1_extract", ROOT / "tools/ps1music/extract_ps1_music.py")
extractor = importlib.util.module_from_spec(spec)
spec.loader.exec_module(extractor)


def both(value, size):
    return value.to_bytes(size, "little") + value.to_bytes(size, "big")


def record(name, lba, size, directory=False):
    name = name if isinstance(name, bytes) else name.encode("ascii")
    length = 33 + len(name) + (len(name) % 2 == 0)
    data = bytearray(length)
    data[0] = length
    data[2:10] = both(lba, 4)
    data[10:18] = both(size, 4)
    data[25] = 2 if directory else 0
    data[28:32] = both(1, 2)
    data[32] = len(name)
    data[33:33 + len(name)] = name
    return data


def fixture():
    seq = b"pQES\0\0\0\1\x01\xe0\x07\xa1\x20\x04\x02\0\xff\x2f\0"
    vh = bytearray(32 + 2048 + 512 + 512)
    vh[:4] = b"pBAV"
    struct.pack_into("<II", vh, 4, 6, 0)
    struct.pack_into("<I", vh, 12, len(vh) + 16)
    struct.pack_into("<HHH", vh, 18, 1, 1, 1)
    struct.pack_into("<H", vh, len(vh) - 510, 2)
    vb = bytes(16)
    files = {Path(name).name: seq for name in extractor.FILES if name.endswith(".SEQ")}
    files.update({"RACE_V22.VH": bytes(vh), "RACE_V22.VB": vb})
    blocks = [bytearray(2048) for _ in range(48)]
    pvd = blocks[16]
    pvd[:7] = b"\x01CD001\x01"
    pvd[80:88] = both(len(blocks), 4)
    pvd[128:132] = both(2048, 2)
    pvd[156:190] = record(b"\0", 20, 2048, True)
    root = record(b"\0", 20, 2048, True) + record(b"\1", 20, 2048, True)
    file_lba = 30
    for index, path in enumerate(extractor.FILES):
        data = files[Path(path).name]
        count = (len(data) + 2047) // 2048
        for i in range(count):
            part = data[i * 2048:(i + 1) * 2048]
            blocks[file_lba + i][:len(part)] = part
        if "/" in path:
            folder, name = path.split("/")
            directory_lba = 21 + index
            root += record(folder, directory_lba, 2048, True)
            directory = record(b"\0", directory_lba, 2048, True) + record(name + ";1", file_lba, len(data))
            blocks[directory_lba][:len(directory)] = directory
        else:
            root += record(path + ";1", file_lba, len(data))
        file_lba += count
    blocks[20][:len(root)] = root
    return blocks, files


def image_bytes(blocks, mode):
    if mode == "iso":
        return b"".join(blocks)
    raw = []
    for block in blocks:
        sector = bytearray(2352)
        sector[:12] = b"\0" + b"\xff" * 10 + b"\0"
        sector[15] = 2 if mode == "mode2" else 1
        offset = 24 if mode == "mode2" else 16
        sector[offset:offset + 2048] = block
        raw.append(sector)
    return b"".join(raw)


class ExtractTests(unittest.TestCase):
    def test_layouts_and_exact_original_bytes(self):
        blocks, files = fixture()
        for mode in ("iso", "mode1", "mode2"):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                disc = root / "disc.bin"
                original = image_bytes(blocks, mode)
                disc.write_bytes(original)
                with contextlib.redirect_stdout(io.StringIO()):
                    output = extractor.extract(disc, root / "out")
                    extractor.extract(disc, root / "out")
                self.assertEqual(set(p.name for p in output.iterdir()), set(files))
                for name, data in files.items():
                    self.assertEqual((output / name).read_bytes(), data)
                self.assertEqual(disc.read_bytes(), original)

    def test_engine_bank_without_sequences(self):
        blocks, files = fixture()
        # Hide every course directory. Engine extraction only needs the two root files.
        data = blocks[20]
        at = 0
        while at < len(data) and data[at]:
            length = data[at]
            if data[at + 25] & 2 and data[at + 32] > 1:
                data[at + 33] = ord("X")
            at += length
        for mode in ("iso", "mode1", "mode2"):
            with tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                disc = root / "disc.bin"
                original = image_bytes(blocks, mode)
                disc.write_bytes(original)
                with contextlib.redirect_stdout(io.StringIO()):
                    output = extractor.extract(disc, root / "out", bank_only=True)
                self.assertEqual({p.name for p in output.iterdir()}, {"RACE_V22.VH", "RACE_V22.VB"})
                self.assertEqual((output / "RACE_V22.VH").read_bytes(), files["RACE_V22.VH"])
                self.assertEqual((output / "RACE_V22.VB").read_bytes(), files["RACE_V22.VB"])
                self.assertEqual(disc.read_bytes(), original)
                with self.assertRaises(extractor.ExtractError):
                    extractor.extract(disc, root / "music")
                (output / "RACE_V22.VB").write_bytes(b"keep")
                with self.assertRaises(extractor.ExtractError):
                    extractor.extract(disc, root / "out", bank_only=True)
                self.assertEqual((output / "RACE_V22.VB").read_bytes(), b"keep")

    def test_cue_offset_and_filename(self):
        blocks, files = fixture()
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "Road Rash.bin").write_bytes(bytes(2352 * 150) + image_bytes(blocks, "mode2"))
            cue = root / "disc.cue"
            cue.write_text('FILE "Road Rash.bin" BINARY\n TRACK 01 MODE2/2352\n INDEX 01 00:02:00\n')
            with contextlib.redirect_stdout(io.StringIO()):
                output = extractor.extract(cue, root / "out")
            self.assertEqual((output / "CITY.SEQ").read_bytes(), files["CITY.SEQ"])

    def test_no_partial_overwrite(self):
        blocks, _ = fixture()
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            disc = root / "disc.iso"
            disc.write_bytes(image_bytes(blocks, "iso"))
            output = root / "out/rr95data/PS1/MUSIC"
            output.mkdir(parents=True)
            (output / "RACE_V22.VB").write_bytes(b"existing")
            with self.assertRaises(extractor.ExtractError):
                extractor.extract(disc, root / "out")
            self.assertEqual(list(output.iterdir()), [output / "RACE_V22.VB"])
            self.assertEqual((output / "RACE_V22.VB").read_bytes(), b"existing")
            with contextlib.redirect_stdout(io.StringIO()):
                extractor.extract(disc, root / "out", force=True)

    def test_bad_input_never_writes_files(self):
        original, _ = fixture()
        for error in ("truncated", "directory", "extent", "missing", "sequence", "bank", "form2"):
            blocks = [bytearray(b) for b in original]
            if error == "directory": blocks[20][0] = 1
            if error == "extent": blocks[20][70:78] = both(9999, 4)
            if error == "missing": blocks[20][103:107] = b"NOPE"
            if error == "sequence": blocks[30][0] = 0
            if error == "bank": blocks[35][0] = 0
            data = image_bytes(blocks, "mode2" if error == "form2" else "iso")
            if error == "truncated": data = data[:-2048]
            if error == "form2":
                data = bytearray(data)
                data[16 * 2352 + 18] = data[16 * 2352 + 22] = 0x20
            with self.subTest(error=error), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                disc = root / "disc.bin"
                disc.write_bytes(data)
                with self.assertRaises(extractor.ExtractError):
                    extractor.extract(disc, root / "out")
                self.assertFalse((root / "out").exists())


if __name__ == "__main__":
    unittest.main()

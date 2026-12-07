#!/usr/bin/env python3
"""Extract Road Rash's original PS1 race sequences and shared instrument bank."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import sys
import tempfile

SECTOR = 2048
RAW_SECTOR = 2352
FILES = ("CITY/CITY.SEQ", "HIWAY/HIWAY.SEQ", "MEDLY/MEDLY.SEQ",
         "NAPA/NAPA.SEQ", "CANYN/CANYN.SEQ", "RACE_V22.VH", "RACE_V22.VB")
MAX_FILE = 4 * 1024 * 1024
MAX_DIRECTORY = 1024 * 1024


class ExtractError(Exception):
    pass


def cue_track(path):
    try:
        text = path.read_text(encoding="latin-1")
    except OSError as error:
        raise ExtractError("cannot read cue sheet: %s" % error)
    image = None
    mode = None
    for line in text.splitlines():
        match = re.match(r'^\s*FILE\s+(?:"([^"]+)"|(\S+))\s+(\S+)', line, re.I)
        if match:
            image = path.parent / (match[1] or match[2])
            mode = None
            if match[3].upper() != "BINARY":
                image = None
        match = re.match(r"^\s*TRACK\s+\d+\s+(\S+)", line, re.I)
        if match:
            mode = match[1].upper()
        match = re.match(r"^\s*INDEX\s+01\s+(\d+):(\d+):(\d+)", line, re.I)
        if match and mode and mode != "AUDIO":
            if not image:
                raise ExtractError("data track must be in a BINARY file")
            minute, second, frame = map(int, match.groups())
            if second >= 60 or frame >= 75:
                raise ExtractError("invalid INDEX time in cue sheet")
            layouts = {"MODE1/2048": (2048, 0), "MODE1/2352": (2352, 16),
                       "MODE2/2352": (2352, 24)}
            if mode not in layouts:
                raise ExtractError("unsupported cue data track: %s" % mode)
            return image, layouts[mode], (minute * 60 + second) * 75 + frame
    raise ExtractError("cue sheet has no supported data track with INDEX 01")


class Image:
    def __init__(self, path):
        path = Path(path).resolve()
        layout, first = None, 0
        if path.suffix.lower() == ".cue":
            path, layout, first = cue_track(path)
        try:
            self.file = path.open("rb")
        except OSError as error:
            raise ExtractError("cannot open disc image %s: %s" % (path, error))
        self.size = os.fstat(self.file.fileno()).st_size
        self.first = first
        try:
            for stride, offset in [layout] if layout else [(2048, 0), (2352, 24), (2352, 16)]:
                self.stride, self.offset = stride, offset
                try:
                    pvd = self.block(16)
                except ExtractError:
                    continue
                if pvd[:7] == b"\x01CD001\x01":
                    self.volume_blocks = both32(pvd, 80)
                    if both16(pvd, 128) != SECTOR or self.volume_blocks <= 16:
                        raise ExtractError("invalid ISO9660 volume size or block size")
                    if (first + self.volume_blocks) * stride > self.size:
                        raise ExtractError("disc image is truncated before the volume ends")
                    self.root = entry(pvd[156:190])
                    if not self.root.directory:
                        raise ExtractError("ISO9660 root is not a directory")
                    return
            raise ExtractError("no ISO9660 volume in a supported 2048/2352-byte layout")
        except Exception:
            self.file.close()
            raise

    def block(self, lba):
        if lba < 0:
            raise ExtractError("negative disc sector")
        position = (self.first + lba) * self.stride
        if position + self.stride > self.size:
            raise ExtractError("disc image is truncated at sector %d" % lba)
        self.file.seek(position)
        data = self.file.read(self.stride)
        if self.stride == RAW_SECTOR:
            if data[:12] != b"\x00" + b"\xff" * 10 + b"\x00":
                raise ExtractError("invalid raw sector header at %d" % lba)
            if self.offset == 24:
                if data[15] != 2 or data[16:20] != data[20:24] or data[18] & 0x20:
                    raise ExtractError("expected Mode 2 Form 1 sector at %d" % lba)
            elif data[15] != 1:
                raise ExtractError("expected Mode 1 sector at %d" % lba)
        return data[self.offset:self.offset + SECTOR]

    def read(self, record):
        limit = MAX_DIRECTORY if record.directory else MAX_FILE
        if not 0 < record.size <= limit:
            raise ExtractError("invalid or excessive size for %s" % record.name)
        count = (record.size + SECTOR - 1) // SECTOR
        if record.lba + count > self.volume_blocks:
            raise ExtractError("extent outside the volume: %s" % record.name)
        return b"".join(self.block(record.lba + i) for i in range(count))[:record.size]

    def find(self, path):
        current = self.root
        for part in path.split("/"):
            if not current.directory:
                raise ExtractError("not a directory while finding %s" % path)
            data = self.read(current)
            records, position = [], 0
            while position < len(data):
                length = data[position]
                if not length:
                    position = (position // SECTOR + 1) * SECTOR
                    continue
                if length < 34 or position % SECTOR + length > SECTOR or position + length > len(data):
                    raise ExtractError("corrupt directory record while finding %s" % path)
                records.append(entry(data[position:position + length]))
                position += length
            matches = [r for r in records if r.name.upper() == part.upper()]
            if len(matches) != 1:
                raise ExtractError("missing or ambiguous disc file: %s" % path)
            current = matches[0]
        if current.directory:
            raise ExtractError("expected a file: %s" % path)
        return self.read(current)

    def close(self):
        self.file.close()


def both32(data, offset):
    little, big = struct.unpack_from("<I", data, offset)[0], struct.unpack_from(">I", data, offset + 4)[0]
    if little != big:
        raise ExtractError("inconsistent ISO9660 extent or length")
    return little


def both16(data, offset):
    little, big = struct.unpack_from("<H", data, offset)[0], struct.unpack_from(">H", data, offset + 2)[0]
    if little != big:
        raise ExtractError("inconsistent ISO9660 volume field")
    return little


class Entry:
    def __init__(self, name, lba, size, directory):
        self.name, self.lba, self.size, self.directory = name, lba, size, directory


def entry(data):
    if len(data) < 34 or data[0] != len(data) or data[32] + 33 > len(data):
        raise ExtractError("invalid ISO9660 directory entry")
    if data[25] & 0x80 or data[26] or data[27]:
        raise ExtractError("multi-extent or interleaved files are not supported")
    raw = data[33:33 + data[32]]
    if raw in (b"\x00", b"\x01"):
        name = "." if raw == b"\x00" else ".."
    else:
        try:
            name = raw.decode("ascii").split(";")[0]
        except UnicodeError:
            raise ExtractError("non-ASCII ISO9660 filename")
    return Entry(name, both32(data, 2) + data[1], both32(data, 10), bool(data[25] & 2))


def validate(files):
    for name, data in files.items():
        if name.endswith(".SEQ"):
            if len(data) < 18 or data[:8] != b"pQES\x00\x00\x00\x01" or data[-3:] != b"\xff\x2f\x00":
                raise ExtractError("invalid PS1 sequence: %s" % name)
    vh, vb = files["RACE_V22.VH"], files["RACE_V22.VB"]
    if len(vh) < 32 or vh[:4] != b"pBAV" or struct.unpack_from("<I", vh, 4)[0] not in (6, 7):
        raise ExtractError("invalid or unsupported PS1 instrument bank")
    programs, tones, samples = struct.unpack_from("<HHH", vh, 18)
    if not 0 < programs <= 128 or not 0 < tones <= programs * 16 or not 0 < samples < 256:
        raise ExtractError("invalid PS1 bank counts")
    if len(vh) != 32 + 2048 + programs * 512 + 512:
        raise ExtractError("invalid PS1 bank header size")
    if struct.unpack_from("<I", vh, 12)[0] != len(vh) + len(vb):
        raise ExtractError("PS1 bank header/body size mismatch")
    lengths = struct.unpack_from("<256H", vh, len(vh) - 512)
    if sum(lengths[:samples + 1]) * 8 != len(vb):
        raise ExtractError("PS1 sample table/body size mismatch")


def extract(disc, folder, force=False, bank_only=False):
    image = Image(disc)
    try:
        names = FILES[-2:] if bank_only else FILES
        files = {Path(name).name: image.find(name) for name in names}
    finally:
        image.close()
    validate(files)
    destination = Path(folder).resolve() / "rr95data/PS1/MUSIC"
    for name, data in files.items():
        path = destination / name
        if path.exists() and (not path.is_file() or (path.read_bytes() != data and not force)):
            raise ExtractError("output already exists with different bytes: %s (use --force to replace)" % path)
    destination.mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        path = destination / name
        if not path.exists() or path.read_bytes() != data:
            fd, temporary = tempfile.mkstemp(prefix=name + ".", suffix=".tmp", dir=destination)
            try:
                with os.fdopen(fd, "wb") as file:
                    file.write(data)
                os.replace(temporary, path)
            finally:
                if os.path.exists(temporary):
                    os.unlink(temporary)
        print("%s: %d bytes, sha256 %s" % (name, len(data), hashlib.sha256(data).hexdigest()))
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", help="your PS1 Road Rash CUE, BIN or ISO")
    parser.add_argument("folder", help="output folder, usually the folder containing rr95.exe")
    parser.add_argument("--force", action="store_true", help="replace conflicting extracted music files")
    parser.add_argument("--bank-only", action="store_true", help="extract only the shared bank for PS1 engine sounds")
    args = parser.parse_args()
    try:
        destination = extract(args.disc, args.folder, args.force, args.bank_only)
    except (ExtractError, OSError, struct.error) as error:
        print("PS1 music: %s" % error, file=sys.stderr)
        return 1
    label = "PS1 sound bank" if args.bank_only else "PS1 race music"
    print("%s extracted to %s" % (label, destination))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

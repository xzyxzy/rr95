#!/usr/bin/env python3
import os
import re
import struct
import sys
import zlib

RAW_SECTOR = 2352
DATA_SECTOR = 2048
SYNC = b"\x00" + b"\xff" * 10 + b"\x00"
RESOURCE_PATH = ("Rash", "rashOpt.rsrc")
CEL_TYPE = b"CEL "
PAL_TYPE = b"PAL "
FIRST_CEL = 0x4B
CEL_COUNT = 15
PAL_ID = 1
PAL_DATA_OFFSET = 0x0C

CCB_BGND = 0x00000020
CCB_PACKED = 0x00000200
CCB_CCBPRE = 0x00400000
CCB_POVER_MASK = 0x00000180
CCB_PLUTA_MASK = 0x0000000F
PRE0_UNCODED = 0x00000010
PRE0_SKIPX_SHIFT = 24
PRE1_LRFORM = 0x00000800
BPP_CODES = {1: 1, 2: 2, 3: 4, 4: 6, 5: 8, 6: 16}


class ExtractError(Exception):
    pass


class Image:
    def __init__(self, path):
        self.path = path
        try:
            self.file = open(path, "rb")
        except OSError as error:
            raise ExtractError("cannot open disc image %s: %s" % (path, error.strerror))
        try:
            self.file.seek(0, os.SEEK_END)
            self.size = self.file.tell()
            self.stride, self.offset = self.detect()
        except BaseException:
            self.file.close()
            raise

    def detect(self):
        candidates = []
        self.file.seek(0)
        head = self.file.read(RAW_SECTOR)
        if head[:12] == SYNC:
            candidates.append((RAW_SECTOR, 24 if len(head) > 15 and head[15] == 2 else 16))
        candidates += [(DATA_SECTOR, 0), (RAW_SECTOR, 16), (RAW_SECTOR, 24)]
        for stride, offset in candidates:
            self.stride, self.offset = stride, offset
            block = self.block(0, quiet=True)
            if block is not None and block[0] == 1 and block[1:6] == b"\x5a" * 5:
                return stride, offset
        raise ExtractError("%s is not a 3DO (Opera) disc image: no volume header found "
                           "in 2048-byte or 2352-byte sector layouts" % self.path)

    def block(self, number, quiet=False):
        position = number * self.stride + self.offset
        if position + DATA_SECTOR > self.size:
            if quiet:
                return None
            raise ExtractError("disc image %s is truncated: block %d is past the end" % (self.path, number))
        self.file.seek(position)
        return self.file.read(DATA_SECTOR)

    def blocks(self, first, count):
        return b"".join(self.block(first + i) for i in range(count))

    def close(self):
        self.file.close()


def resolve_cue(path):
    try:
        with open(path, "r", encoding="latin-1") as handle:
            text = handle.read()
    except OSError as error:
        raise ExtractError("cannot open cue sheet %s: %s" % (path, error.strerror))
    match = re.search(r'^\s*FILE\s+"([^"]+)"', text, re.M | re.I) or re.search(r"^\s*FILE\s+(\S+)", text, re.M | re.I)
    if not match:
        raise ExtractError("cue sheet %s names no FILE" % path)
    target = os.path.join(os.path.dirname(os.path.abspath(path)), match.group(1))
    if not os.path.isfile(target):
        raise ExtractError("cue sheet %s points at %s, which does not exist" % (path, target))
    return target


class Entry:
    def __init__(self, name, flags, byte_count, block_count, avatar):
        self.name = name
        self.flags = flags
        self.byte_count = byte_count
        self.block_count = block_count
        self.avatar = avatar

    @property
    def is_directory(self):
        return (self.flags & 0xFF) == 7


def volume_root(image):
    header = image.block(0)
    block_size, = struct.unpack(">I", header[0x4C:0x50])
    if block_size != DATA_SECTOR:
        raise ExtractError("unsupported Opera block size %d (expected %d)" % (block_size, DATA_SECTOR))
    root_blocks, = struct.unpack(">I", header[0x58:0x5C])
    root_avatar, = struct.unpack(">I", header[0x64:0x68])
    return Entry("/", 7, root_blocks * DATA_SECTOR, root_blocks, root_avatar)


def list_directory(image, directory):
    entries = []
    index = 0
    seen = set()
    while 0 <= index < directory.block_count and index not in seen:
        seen.add(index)
        block = image.block(directory.avatar + index)
        following, _, _, free, first = struct.unpack(">iiIII", block[:20])
        position = first
        limit = min(free if free else DATA_SECTOR, DATA_SECTOR)
        while position + 68 <= limit:
            flags, = struct.unpack(">I", block[position:position + 4])
            byte_count, block_count = struct.unpack(">II", block[position + 16:position + 24])
            name = block[position + 32:position + 64].split(b"\0")[0].decode("latin-1")
            last, = struct.unpack(">I", block[position + 64:position + 68])
            if last > 255 or position + 72 + 4 * last > DATA_SECTOR:
                raise ExtractError("corrupt Opera directory entry %r in block %d" % (name, directory.avatar + index))
            avatar, = struct.unpack(">I", block[position + 68:position + 72])
            entries.append(Entry(name, flags, byte_count, block_count, avatar))
            position += 72 + 4 * last
            if flags & 0xC0000000:
                break
        if following < 0:
            break
        index = following
    return entries


def find_file(image, parts):
    current = volume_root(image)
    walked = ""
    for part in parts:
        if not current.is_directory:
            raise ExtractError("%s on the disc is a file, not a folder" % walked)
        entries = list_directory(image, current)
        match = [e for e in entries if e.name.lower() == part.lower()]
        if not match:
            names = ", ".join(sorted(e.name for e in entries)) or "nothing"
            raise ExtractError("the disc has no %s/%s (that folder holds: %s). "
                               "Is this the 3DO Road Rash disc?" % (walked, part, names))
        current = match[0]
        walked += "/" + current.name
    if current.is_directory:
        raise ExtractError("%s on the disc is a folder, not a file" % walked)
    return current, walked


def read_disc_file(path):
    if path.lower().endswith(".cue"):
        path = resolve_cue(path)
    if not os.path.isfile(path):
        raise ExtractError("disc image %s does not exist" % path)
    with open(path, "rb") as handle:
        if handle.read(4) == b"RSRC":
            handle.seek(0)
            return handle.read(), path
    image = Image(path)
    try:
        entry, walked = find_file(image, RESOURCE_PATH)
        data = image.blocks(entry.avatar, (entry.byte_count + DATA_SECTOR - 1) // DATA_SECTOR)
        return data[:entry.byte_count], walked
    finally:
        image.close()


def resource_table(data, name):
    if len(data) < 24 or data[:4] != b"RSRC":
        raise ExtractError("%s is not an EA resource file (no RSRC header)" % name)
    position, byte_count = struct.unpack(">II", data[16:24])
    table = data[position:position + byte_count]
    if len(table) < 16 or len(table) != byte_count:
        raise ExtractError("%s has a truncated resource table" % name)
    count, = struct.unpack(">I", table[8:12])
    if 16 + 32 * count > len(table):
        raise ExtractError("%s resource table claims %d records but holds fewer" % (name, count))
    resources = {}
    for i in range(count):
        record = table[16 + 32 * i:48 + 32 * i]
        kind = record[:4]
        number, start, size = struct.unpack(">iii", record[4:16])
        if start < 0 or start + size > len(data):
            raise ExtractError("%s resource %r %d points outside the file" % (name, kind.decode("latin-1"), number))
        resources.setdefault((kind, number), data[start:start + size])
    return resources


def chunks(data):
    position = 0
    while position + 8 <= len(data):
        tag = data[position:position + 4]
        size, = struct.unpack(">I", data[position + 4:position + 8])
        if size < 8 or position + size > len(data):
            raise ExtractError("CEL chunk %r has a bad size %d" % (tag.decode("latin-1"), size))
        yield tag, data[position:position + size]
        if tag == b"PDAT":
            return
        position += size


class Cel:
    pass


def parse_cel(data, palette=None):
    cel = Cel()
    ccb = plut = pdat = None
    for tag, body in chunks(data):
        if tag == b"CCB ":
            ccb = body
        elif tag == b"PLUT":
            plut = body
        elif tag == b"PDAT":
            pdat = body[8:]
    if ccb is None or len(ccb) < 12 + 68:
        raise ExtractError("CEL has no complete CCB chunk")
    if pdat is None:
        raise ExtractError("CEL has no PDAT chunk")
    fields = struct.unpack(">17I", ccb[12:12 + 68])
    cel.flags, cel.pixc, pre0, pre1 = fields[0], fields[12], fields[13], fields[14]
    cel.ccb_width, cel.ccb_height = struct.unpack(">ii", ccb[12 + 60:12 + 68])
    cel.packed = bool(cel.flags & CCB_PACKED)
    pixels = pdat
    if not cel.flags & CCB_CCBPRE:
        words = 1 if cel.packed else 2
        if len(pixels) < 4 * words:
            raise ExtractError("CEL pixel data is too short for its preamble")
        pre0, = struct.unpack(">I", pixels[:4])
        if not cel.packed:
            pre1, = struct.unpack(">I", pixels[4:8])
        pixels = pixels[4 * words:]
    cel.pre0, cel.pre1 = pre0, pre1
    code = pre0 & 7
    if code not in BPP_CODES:
        raise ExtractError("CEL has an invalid bit depth code %d" % code)
    cel.bpp = BPP_CODES[code]
    cel.coded = not pre0 & PRE0_UNCODED
    if not cel.coded and cel.bpp not in (8, 16):
        raise ExtractError("CEL is uncoded at %d bpp; only 8 and 16 bpp can be uncoded" % cel.bpp)
    cel.height = ((pre0 >> 6) & 0x3FF) + 1
    if cel.packed:
        cel.width = cel.ccb_width if 0 < cel.ccb_width <= 2048 else (pre1 & 0x7FF) + 1
    else:
        cel.width = (pre1 & 0x7FF) + 1
    if palette is not None:
        cel.plut = palette
    elif plut is not None:
        count, = struct.unpack(">I", plut[8:12])
        cel.plut = list(struct.unpack(">%dH" % count, plut[12:12 + 2 * count]))
    else:
        cel.plut = []
    if cel.coded and cel.bpp != 16 and not cel.plut:
        raise ExtractError("coded CEL has no PLUT")
    cel.data = pixels
    return cel


class Bits:
    def __init__(self, data, byte_position):
        self.data = data
        self.position = byte_position * 8

    def read(self, count):
        value = 0
        for _ in range(count):
            byte = self.position >> 3
            if byte >= len(self.data):
                raise ExtractError("CEL pixel data ends in the middle of a row")
            value = (value << 1) | ((self.data[byte] >> (7 - (self.position & 7))) & 1)
            self.position += 1
        return value


def plut_entry(cel, index):
    if index >= len(cel.plut):
        raise ExtractError("CEL pixel uses PLUT entry %d but the PLUT has %d entries" % (index, len(cel.plut)))
    return cel.plut[index]


def decode_pixel(cel, value):
    if not cel.coded:
        if cel.bpp == 16:
            return value & 0x7FFF, value >> 15
        r, g, b = value >> 5, (value >> 2) & 7, value & 3
        return ((r << 2 | r >> 1) << 10) | ((g << 2 | g >> 1) << 5) | (b << 3 | b << 1 | b >> 1), 0
    if cel.bpp == 16:
        r = plut_entry(cel, (value >> 10) & 0x1F) & 0x7C00
        g = plut_entry(cel, (value >> 5) & 0x1F) & 0x03E0
        b = plut_entry(cel, value & 0x1F) & 0x001F
        return r | g | b, value >> 15
    if cel.bpp == 6:
        return plut_entry(cel, value & 0x1F) & 0x7FFF, (value >> 5) & 1
    if cel.bpp == 8:
        entry = plut_entry(cel, value & 0x1F)
    else:
        upper = ((cel.flags & CCB_PLUTA_MASK) << 1) & 0x1F & ~((1 << cel.bpp) - 1)
        entry = plut_entry(cel, upper | value)
    return entry & 0x7FFF, entry >> 15


def pixel_mode(cel, mode):
    override = (cel.flags & CCB_POVER_MASK) >> 7
    if override == 2:
        return 0
    if override == 3:
        return 1
    return mode


def put(cel, grid, x, y, value):
    while x >= len(grid[y]):
        for row in grid:
            row.append(None)
    color, mode = decode_pixel(cel, value)
    if color == 0 and not cel.flags & CCB_BGND:
        return
    grid[y][x] = (color, pixel_mode(cel, mode), value)


def decode_packed(cel, grid):
    offset_bits = 8 if cel.bpp < 8 else 16
    row = 0
    for y in range(cel.height):
        bits = Bits(cel.data, row)
        offset = bits.read(offset_bits) & 0x3FF
        following = row + (offset + 2) * 4
        x = 0
        while True:
            kind = bits.read(2)
            if kind == 0:
                break
            count = bits.read(6) + 1
            if kind == 1:
                for _ in range(count):
                    put(cel, grid, x, y, bits.read(cel.bpp))
                    x += 1
            elif kind == 2:
                x += count
            else:
                value = bits.read(cel.bpp)
                for _ in range(count):
                    put(cel, grid, x, y, value)
                    x += 1
            if bits.position > following * 8:
                raise ExtractError("packed CEL row %d runs past its own row offset" % y)
        row = following
    cel.consumed = row


def decode_unpacked(cel, grid):
    if cel.pre1 & PRE1_LRFORM:
        raise ExtractError("LRFORM (frame buffer layout) CELs are not supported")
    if cel.bpp < 8:
        stride = ((cel.pre1 >> 24) + 2) * 4
    else:
        stride = (((cel.pre1 >> 16) & 0x3FF) + 2) * 4
    skip = (cel.pre0 >> PRE0_SKIPX_SHIFT) & 0xF
    for y in range(cel.height):
        bits = Bits(cel.data, y * stride)
        for x in range(cel.width):
            value = bits.read(cel.bpp)
            if x >= skip:
                put(cel, grid, x, y, value)
    cel.consumed = cel.height * stride


def decode(cel):
    grid = [[None] * cel.width for _ in range(cel.height)]
    if cel.packed:
        decode_packed(cel, grid)
    else:
        decode_unpacked(cel, grid)
    cel.grid = grid
    cel.width = len(grid[0])
    return cel


def expand(value):
    return (value << 3) | (value >> 2)


def rgba(cel):
    out = bytearray()
    for row in cel.grid:
        for pixel in row:
            if pixel is None:
                out += b"\0\0\0\0"
            else:
                color = pixel[0]
                out += bytes((expand((color >> 10) & 31), expand((color >> 5) & 31), expand(color & 31), 255))
    return bytes(out)


def write_png(path, width, height, pixels):
    rows = b"".join(b"\0" + pixels[y * width * 4:(y + 1) * width * 4] for y in range(height))

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as handle:
        handle.write(data)


def load_palette(resources, name):
    data = resources.get((PAL_TYPE, PAL_ID))
    if data is None:
        raise ExtractError("%s has no PAL resource %d (the cloud palette)" % (name, PAL_ID))
    if len(data) < PAL_DATA_OFFSET:
        raise ExtractError("%s PAL resource %d is truncated" % (name, PAL_ID))
    count, = struct.unpack(">I", data[8:12])
    count = min(count, (len(data) - PAL_DATA_OFFSET) // 2)
    return list(struct.unpack(">%dH" % count, data[PAL_DATA_OFFSET:PAL_DATA_OFFSET + 2 * count]))


def extract(source, output):
    data, name = read_disc_file(source)
    resources = resource_table(data, name)
    palette = load_palette(resources, name)
    missing = [FIRST_CEL + i for i in range(CEL_COUNT) if (CEL_TYPE, FIRST_CEL + i) not in resources]
    if missing:
        raise ExtractError("%s is missing cloud CEL resources %s" % (name, ", ".join("0x%02X" % m for m in missing)))
    os.makedirs(output, exist_ok=True)
    cels = []
    for i in range(CEL_COUNT):
        number = FIRST_CEL + i
        try:
            cel = decode(parse_cel(resources[(CEL_TYPE, number)], palette))
        except ExtractError as error:
            raise ExtractError("cloud CEL 0x%02X: %s" % (number, error))
        write_png(os.path.join(output, "cloud%02d.png" % i), cel.width, cel.height, rgba(cel))
        drawn = sum(p is not None for row in cel.grid for p in row)
        second = sum(p is not None and p[1] for row in cel.grid for p in row)
        print("cloud%02d CEL 0x%02X: %dx%d %dbpp %s %s PIXC 0x%08X, %d pixels drawn, %d use P-mode 1" % (
            i, number, cel.width, cel.height, cel.bpp, "packed" if cel.packed else "unpacked",
            "coded" if cel.coded else "uncoded", cel.pixc, drawn, second))
        cels.append(cel)
    return cels


def main(argv):
    if len(argv) != 3:
        sys.stderr.write("usage: %s <Road_Rash.cue | .bin | .iso> <output folder>\n" % os.path.basename(argv[0]))
        return 2
    try:
        extract(argv[1], argv[2])
    except ExtractError as error:
        sys.stderr.write("error: %s\n" % error)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

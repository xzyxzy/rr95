import argparse
import math
import re
import subprocess
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "postcards"))

from split_postcards import child, open_art

GAME_WIDTH = 640
GAME_HEIGHT = 480
STORED_WIDTH = 640
PORTRAIT = (-GAME_WIDTH, 0, 2 * GAME_WIDTH, GAME_HEIGHT)
POSTCARD = (300, 75, 570, 255)
POSTCARDS = ["CITY", "SIERRA", "SIERRAR", "PENIN", "NAPA", "PCH"]
RIDER = re.compile(r"^(.+)-N(-wide)?\.png$", re.I)


def lround(value):
    return int(math.floor(value + 0.5)) if value >= 0 else -int(math.floor(-value + 0.5))


def source(data, relative):
    folder, name = relative.split("/")
    roots = [data / "IMAGES", data / "hq"]
    for suffix in ("-wide.png", ".png"):
        for root in roots:
            sub = child(root, folder, True)
            found = child(sub, name + suffix, False) if sub else None
            if found:
                return found
    return None


def cut(width, height, box):
    bx0, by0, bx1, by1 = box
    s = height / float(GAME_HEIGHT)
    ox = (width - GAME_WIDTH * s) / 2
    w, h = lround((bx1 - bx0) * s), lround((by1 - by0) * s)
    x0, y0 = lround(ox + bx0 * s), lround(by0 * s)
    w, h = min(w, width), min(h, height)
    x0, y0 = max(x0, 0), max(y0, 0)
    if x0 + w > width:
        x0 = width - w
    if y0 + h > height:
        y0 = height - h
    sw = STORED_WIDTH if w > STORED_WIDTH else w
    sh = h * STORED_WIDTH // w if w > STORED_WIDTH else h
    return x0, y0, w, h, sw, sh


def downscale(rgb, sw, sh, dw, dh):
    columns = []
    for x in range(dw):
        x0, x1 = x * sw // dw, (x + 1) * sw // dw
        columns.append((x0, x1 if x1 > x0 else x0 + 1))
    sums = []
    for y in range(sh):
        row = rgb[y * sw * 3:(y + 1) * sw * 3]
        r, g, b = row[0::3], row[1::3], row[2::3]
        out = []
        for x0, x1 in columns:
            x1 = min(x1, sw)
            out.append((sum(r[x0:x1]), sum(g[x0:x1]), sum(b[x0:x1]), x1 - x0))
        sums.append(out)
    result = bytearray(dw * dh * 3)
    for y in range(dh):
        y0, y1 = y * sh // dh, (y + 1) * sh // dh
        if y1 <= y0:
            y1 = y0 + 1
        y1 = min(y1, sh)
        rows = sums[y0:y1]
        for x in range(dw):
            r = g = b = n = 0
            for row in rows:
                cr, cg, cb, cn = row[x]
                r += cr
                g += cg
                b += cb
                n += cn
            i = (y * dw + x) * 3
            result[i:i + 3] = bytes((r // n, g // n, b // n)) if n else b"\0\0\0"
    return bytes(result)


def make(path, box):
    with open_art(path) as image:
        if image.mode in ("RGBA", "LA", "PA") or "transparency" in image.info:
            alpha = image.convert("RGBA").getchannel("A").getextrema()
            if alpha != (255, 255):
                return None
        full = image.convert("RGB")
    x0, y0, w, h, sw, sh = cut(full.width, full.height, box)
    region = full.crop((x0, y0, x0 + w, y0 + h))
    if (sw, sh) == (w, h):
        return region
    return Image.frombytes("RGB", (sw, sh), downscale(region.tobytes(), w, h, sw, sh))


def riders(data):
    names = set()
    for root in (data / "IMAGES", data / "hq"):
        chars = child(root, "CHARS", True)
        if chars:
            for entry in chars.iterdir():
                match = RIDER.match(entry.name)
                if match:
                    names.add(match.group(1).upper())
    return sorted(names)


def main():
    parser = argparse.ArgumentParser(description="Cut the Save/Load Game screen pictures from the HD art")
    parser.add_argument("data", type=Path, help="rr95data folder that holds IMAGES")
    parser.add_argument("--out", type=Path, help="output folder (default: <data>/IMAGES/SAVESCREEN)")
    parser.add_argument("--oxipng", type=Path, help="oxipng executable for a lossless size pass")
    args = parser.parse_args()
    out = args.out or args.data / "IMAGES" / "SAVESCREEN"
    jobs = [(f"CHARS/{name}-N", PORTRAIT) for name in riders(args.data)]
    jobs += [(f"POSTCARD/{name}", POSTCARD) for name in POSTCARDS]
    written = []
    for relative, box in jobs:
        path = source(args.data, relative)
        if not path:
            print(f"skip {relative}: no picture")
            continue
        picture = make(path, box)
        if picture is None:
            print(f"skip {relative}: {path.name} is not opaque")
            continue
        target = out / (relative + ".png")
        target.parent.mkdir(parents=True, exist_ok=True)
        picture.save(target, optimize=True)
        written.append(target)
        print(f"{target.relative_to(out)}  {picture.width}x{picture.height}  from {path.name}")
    if args.oxipng and written:
        subprocess.run([str(args.oxipng), "-o", "4", "--strip", "safe", "-q", *map(str, written)], check=True)
    total = sum(p.stat().st_size for p in written)
    print(f"{len(written)} pictures, {total} bytes in {out}")


if __name__ == "__main__":
    main()

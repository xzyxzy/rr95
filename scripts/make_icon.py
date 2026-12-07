#!/usr/bin/env python3
"""Build assets/rr95.ico from assets/rr95-icon.png, filling the full icon height."""

import argparse
import io
from pathlib import Path
import struct

from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
SHARPEN_BELOW = 48
MARGIN = 0.0


def fill_square(image):
    image = image.crop(image.getchannel("A").point(lambda v: 255 if v > 128 else 0).getbbox())
    side = round(max(image.size) * (1 + 2 * MARGIN))
    canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    canvas.paste(image, ((side - image.width) // 2, (side - image.height) // 2))
    return canvas


def top_margin(size):
    if size <= 16:
        return 0.0
    if size <= 24:
        return 3 / size
    if size <= 32:
        return 2 / size
    return 0.0625


def solid_box(image):
    return image.getchannel("A").point(lambda v: 255 if v > 128 else 0).getbbox()


def render(icon, size):
    want = size - round(size * top_margin(size))
    best = None
    for height in range(want, size * 2):
        width = max(1, round(height * icon.width / icon.height))
        image = icon.resize((width, height), Image.LANCZOS)
        box = solid_box(image)
        if box[2] - box[0] > size:
            break
        best = image, box
        if box[3] - box[1] >= want:
            break
    image, box = best
    if size < SHARPEN_BELOW:
        image = image.filter(ImageFilter.UnsharpMask(radius=1, percent=60, threshold=0))
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    x = (size - (box[2] - box[0])) // 2 - box[0]
    canvas.paste(image, (x, size - box[3]), image)
    return canvas


def bitmap_entry(image):
    size = image.width
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = bytearray()
    for y in range(size - 1, -1, -1):
        for x in range(size):
            red, green, blue, alpha = image.getpixel((x, y))
            pixels += bytes((blue, green, red, alpha))
    stride = ((size + 31) // 32) * 4
    return header + bytes(pixels) + bytes(stride * size)


def png_entry(image):
    out = io.BytesIO()
    image.save(out, format="PNG", optimize=True)
    return out.getvalue()


def build_icon(source):
    with Image.open(source) as image:
        icon = fill_square(image.convert("RGBA"))
    images = [render(icon, size) for size in SIZES]
    blobs = [png_entry(image) if image.width >= 256 else bitmap_entry(image) for image in images]
    directory = struct.pack("<HHH", 0, 1, len(images))
    offset = len(directory) + 16 * len(images)
    entries = b""
    for image, blob in zip(images, blobs):
        dimension = 0 if image.width >= 256 else image.width
        entries += struct.pack("<BBBBHHII", dimension, dimension, 0, 0, 1, 32, len(blob), offset)
        offset += len(blob)
    return directory + entries + b"".join(blobs), images


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "assets/rr95-icon.png")
    parser.add_argument("--output", type=Path, default=ROOT / "assets/rr95.ico")
    parser.add_argument("--preview", type=Path, help="Also save each size as a PNG in this folder")
    args = parser.parse_args()
    data, images = build_icon(args.source)
    args.output.write_bytes(data)
    if args.preview:
        args.preview.mkdir(parents=True, exist_ok=True)
        for image in images:
            image.save(args.preview / f"rr95-{image.width}.png")
    print(f"wrote {args.output} ({len(data)} bytes, sizes {', '.join(str(size) for size in SIZES)})")


if __name__ == "__main__":
    main()

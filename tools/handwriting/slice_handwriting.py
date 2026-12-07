import argparse
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
WORDS = ["heading", "Axle", "Bose", "Cydney", "Jon", "Pearl", "Rhonda", "Jim", "Mike", "pal"]
SPLIT_X = 860
INK = 40
PAD = 3


def bands(alpha, x0, x1):
    width, height = alpha.size
    pixels = alpha.load()
    counts = [sum(1 for x in range(x0, x1) if pixels[x, y] > INK) for y in range(height)]
    found, start = [], None
    for y, count in enumerate(counts + [0]):
        if count and start is None:
            start = y
        elif not count and start is not None:
            found.append((start, y))
            start = None
    return found, counts


def box(alpha, x0, x1, y0, y1):
    crop = alpha.crop((x0, y0, x1, y1)).point(lambda v: 255 if v > INK else 0)
    left, top, right, bottom = crop.getbbox()
    return x0 + left, y0 + top, x0 + right, y0 + bottom


def baseline(counts, y0, y1):
    peak = max(counts[y0:y1])
    last = y0
    for y in range(y0, y1):
        if counts[y] >= peak * 0.3:
            last = y
    return last + 1


def main():
    parser = argparse.ArgumentParser(description="Cut the grudge sheet handwriting into one sprite sheet")
    parser.add_argument("source")
    parser.add_argument("--out", default=str(REPO / "assets" / "rr95data" / "UI"))
    parser.add_argument("--scale", type=float, default=0.6)
    args = parser.parse_args()

    image = Image.open(args.source).convert("RGBA")
    alpha = image.getchannel("A")
    left, left_counts = bands(alpha, 0, SPLIT_X)
    right, _ = bands(alpha, SPLIT_X, image.width)
    if len(left) != len(WORDS) or not right:
        raise SystemExit(f"expected {len(WORDS)} word lines and tally marks, found {len(left)} and {len(right)}")

    pieces = []
    for name, (y0, y1) in zip(WORDS, left):
        rect = box(alpha, 0, SPLIT_X, y0, y1)
        bottom = baseline(left_counts, y0, y1) if set(name) & set("gjpqy") else rect[3]
        pieces.append((name, rect, bottom - rect[1]))
    for index, (y0, y1) in enumerate(right):
        rect = box(alpha, SPLIT_X, image.width, y0, y1)
        pieces.append((f"tally{index}", rect, rect[3] - rect[1]))

    scaled = []
    for name, (x0, y0, x1, y1), base in pieces:
        mark = alpha.crop((x0 - PAD, y0 - PAD, x1 + PAD, y1 + PAD))
        w = max(1, round(mark.width * args.scale))
        h = max(1, round(mark.height * args.scale))
        scaled.append((name, mark.resize((w, h), Image.LANCZOS), round((base + PAD) * args.scale)))

    sheet_width = max(mark.width for _, mark, _ in scaled)
    sheet_height = sum(mark.height for _, mark, _ in scaled)
    sheet = Image.new("RGBA", (sheet_width, sheet_height), (0, 0, 0, 0))
    lines, y = [], 0
    for name, mark, base in scaled:
        sheet.paste(Image.merge("RGBA", (Image.new("L", mark.size, 0),) * 3 + (mark,)), (0, y))
        lines.append(f"{name} {0} {y} {mark.width} {mark.height} {base}")
        y += mark.height

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    sheet.save(out / "handwriting.png", optimize=True)
    (out / "handwriting.txt").write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    print(f"{len(scaled)} pieces, {sheet_width}x{sheet_height}, written to {out}")


if __name__ == "__main__":
    main()

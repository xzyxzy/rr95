"""Render the rr95 portable CD player layers. Offline art tool: Python, NumPy and Pillow."""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'assets/rr95data/IMAGES/CDPLAYER'


def sat(a):
    return np.clip(a, 0, 1)


def byte(a):
    return np.uint8(np.clip(a, 0, 255) + 0.5)


def union(a, b, radius):
    return np.minimum(a, b) - np.maximum(radius - abs(a - b), 0) ** 2 / (4 * radius)


def relief(d, width, height):
    return height * np.sin(sat(-d / width) * np.pi / 2)


class Studio:
    def __init__(self, width, height, seed):
        self.size = width, height
        self.y, self.x = np.indices((height, width), dtype=np.float32) + 0.5
        rng = np.random.default_rng(seed)
        self.grain = rng.normal(0, 1, (height, width)).astype(np.float32)
        coarse = Image.fromarray(rng.integers(0, 255, (20, 27), dtype=np.uint8)).resize(
            self.size, Image.Resampling.BICUBIC)
        self.mottle = np.asarray(coarse, dtype=np.float32) / 64 - 2
        pores = Image.fromarray(rng.integers(0, 255, (height // 3, width // 3), dtype=np.uint8)).resize(
            self.size, Image.Resampling.BICUBIC)
        h = np.asarray(pores, dtype=np.float32) / 64
        self.stipple = 0.65 * (h - np.roll(h, 1, axis=0)) + 0.35 * (h - np.roll(h, 1, axis=1))
        self.image = Image.new('RGBA', self.size)

    def ellipse(self, x, y, rx, ry):
        return (np.hypot((self.x - x) / rx, (self.y - y) / ry) - 1) * min(rx, ry)

    def box(self, x, y, w, h, radius, tilt=0):
        dx = abs(self.x - x) - w / 2 + radius
        dy = abs(self.y - y - (self.x - x) * tilt) - h / 2 + radius
        return np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - radius

    def coat(self, distance, rgb, alpha=1):
        rgb = np.broadcast_to(rgb, (*self.x.shape, 3))
        layer = Image.fromarray(byte(rgb))
        layer.putalpha(Image.fromarray(byte(255 * sat(0.5 - distance) * alpha)))
        self.image.alpha_composite(layer)

    def surface(self, d, color, bevel, height, *, tone=0, crown=0, gloss=0.5, grain=1.5):
        # Two broad studio reflections on the surface normals, plus a warm bounce below the part.
        dy, dx = np.gradient(relief(d, bevel, height) + crown)
        inv = 1 / np.sqrt(1 + dx * dx + dy * dy)
        nx, ny, nz = -dx * inv, -dy * inv, inv
        diffuse = np.maximum(-0.50 * nx - 0.65 * ny + 0.57 * nz, 0)
        key = np.maximum(-0.26 * nx - 0.43 * ny + 0.865 * nz, 0) ** 16
        rim = np.maximum(0.61 * nx + 0.26 * ny + 0.748 * nz, 0) ** 22
        value = (0.65 + 0.43 * diffuse)[..., None] * np.float32(color)
        value += (tone + grain * self.grain + self.mottle + gloss * (72 * key + 98 * rim))[..., None]
        value += nx[..., None] * np.float32([4, 1, -4])
        self.coat(d, value)

    def shadow(self, d, offset, blur, strength):
        mask = Image.fromarray(byte(255 * strength * sat(0.5 - d))).filter(ImageFilter.GaussianBlur(blur))
        self.image.paste((10, 14, 17, 255), offset, mask)

    def label(self, xy, text, size, color, *, face='regular', anchor='lm'):
        names = {'regular': ('arial.ttf', 'DejaVuSans.ttf'), 'bold': ('arialbd.ttf', 'DejaVuSans-Bold.ttf'),
                 'italic': ('arialbi.ttf', 'DejaVuSans-BoldOblique.ttf')}
        for name in names[face]:
            try:
                font = ImageFont.truetype(name, size)
                break
            except OSError:
                pass
        else:
            font = ImageFont.load_default(size=size)
        ImageDraw.Draw(self.image).text(xy, text, fill=color, font=font, anchor=anchor)


def body():
    s = Studio(640, 600, 95)
    x, y = s.x, s.y
    # The lower moulding sits proud of the lid, most visibly at the latch.
    back = s.ellipse(320, 311, 310, 275)
    angle = np.arctan2((y - 311) / 275, (x - 320) / 310)
    band = 7 * np.cos(angle + 1.4) + 3 * np.cos(31 * angle)
    s.surface(back, [53, 55, 55], 9, 6, tone=band, grain=2.7)
    s.surface(s.ellipse(320, 305, 311, 274), [24, 27, 29], 4, 3, tone=band)
    s.surface(s.ellipse(320, 295, 310, 275), [57, 60, 63], 6, 4, tone=band, grain=2.1)
    deck = s.ellipse(320, 285, 309, 275)
    s.surface(deck, [78, 81, 82], 13, 7, crown=-0.00014 * (x - 305) ** 2, gloss=0.36, grain=2.8)
    well = s.ellipse(320, 292, 257, 257)
    s.surface(well, [37, 40, 41], 10, -7, tone=0.022 * (x - y), grain=2.0)
    s.surface(well + 8, [49, 52, 54], 2, -1.8, gloss=0.22, grain=2.4)
    for r in (213, 155, 97):
        s.surface(abs(s.ellipse(320, 292, r, r)) - 1.45, [62, 65, 65], 2, 1.1, gloss=0.3)
    # Optical sled, twin guide pins and coated objective under the disc.
    slot = s.box(320, 372, 69, 179, 23)
    s.surface(slot, [26, 29, 31], 6, -6)
    for xx in (296, 344):
        s.surface(s.box(xx, 374, 5, 151, 2.5), [146, 150, 150], 3, 3, gloss=1.1)
    s.surface(s.box(320, 388, 54, 48, 8), [82, 87, 87], 4, 4)
    s.surface(s.ellipse(320, 388, 16, 15), [22, 25, 26], 4, 4)
    lens = s.ellipse(320, 388, 10, 9)
    s.surface(lens, [97, 91, 147], 12, 5, tone=17 * np.sin((x - y) / 8), gloss=1.4)
    for xx, yy in ((140, 114), (537, 426), (110, 440)):
        d = s.ellipse(xx, yy, 7, 7)
        s.surface(d - 3, [31, 34, 36], 3, -2)
        s.surface(d, [119, 119, 114], 3, 2)
        cut = np.minimum(s.box(xx, yy, 8, 2, 1, 0.4), s.box(xx, yy, 2, 8, 1))
        s.coat(cut, [41, 42, 40])
    for r, col, z in ((47, [23, 26, 27], 4), (38, [94, 94, 88], 4), (32, [50, 51, 49], 5), (13, [32, 33, 30], 3)):
        s.surface(s.ellipse(320, 292, r, r), col, 4, z)
    for a in (0.4, 2.5, 4.6):
        s.surface(s.ellipse(320 + 25 * np.cos(a), 292 + 25 * np.sin(a), 4, 4), [187, 182, 167], 4, 3)
    for xx in (239, 400):
        s.surface(s.box(xx, 37, 49, 14, 4), [80, 82, 79], 4, 3, tone=30 * np.cos((y - 33) * 0.47))
    # Follow the curve of the front lip rather than laying the switch flat on the face.
    latch = s.box(333, 562, 88, 17, 6, -0.035)
    s.surface(latch - 2, [20, 22, 23], 3, -2)
    s.surface(latch + 1, [99, 101, 97], 3, 2.8, tone=11 * np.cos(x * 1.06))
    s.coat(s.box(295, 562, 4, 8, 1), [201, 89, 46])
    return s.image


def glyph(s, x, y, kind):
    # Pad printing. The break in the lower shuffle path reads even at quarter size.
    area = (x - 21, y - 15, x + 22, y + 16)
    mask = Image.new('L', (43, 31))
    p = ImageDraw.Draw(mask)
    ink = 255
    x, y = 21, 15

    def pts(v):
        return [(x + a, y + b) for a, b in v]

    def line(v, width=4):
        p.line(pts(v), fill=ink, width=width, joint='curve')

    def tri(v):
        p.polygon(pts(v), fill=ink)

    if kind in ('previous', 'next'):
        k = -1 if kind == 'previous' else 1
        for u in (-12, 0):
            tri([(k * u, -8), (k * u, 8), (k * (u + 10), 0)])
        line([(k * 14, -8), (k * 14, 8)])
    elif kind in ('disc-', 'disc+'):
        k = -1 if kind == 'disc-' else 1
        cx = x - 6 * k
        p.ellipse((cx - 10, y - 10, cx + 10, y + 10), outline=ink, width=4)
        p.ellipse((cx - 2, y - 2, cx + 2, y + 2), fill=ink)
        tri([(6 * k, -8), (6 * k, 8), (17 * k, 0)])
    elif kind == 'shuffle':
        line([(-17, 6), (-11, 6), (-7, 3)])
        line([(3, -3), (8, -7), (12, -7)])
        line([(-17, -7), (-11, -7), (7, 7), (12, 7)])
        for v in (-7, 7):
            tri([(10, v - 5), (10, v + 5), (17, v)])
    else:
        line([(-14, 1), (-14, -3), (-11, -7), (7, -7)])
        tri([(5, -12), (5, -2), (13, -7)])
        line([(14, -1), (14, 3), (11, 7), (-7, 7)])
        tri([(-5, 12), (-5, 2), (-13, 7)])

    # Pad ink wears through to the key finish in fine specks and a soft thumb-sized patch.
    x0, y0, x1, y1 = area
    grain = s.grain[y0:y1, x0:x1]
    yy, xx = np.indices(grain.shape)
    rub = .15 * np.exp(-((xx - 24) / 12) ** 2 - ((yy - 17) / 8) ** 2)
    coverage = np.clip(.86 - rub + .025 * grain - .22 * (grain > 2), 0, 1)
    opacity = (np.asarray(mask) / 255 * coverage)[..., None]
    face = np.asarray(s.image.crop(area).convert('RGB'), dtype=np.float32)
    s.image.paste(Image.fromarray(byte(face + (np.float32([44, 51, 50]) - face) * opacity)), area[:2])


def patina(s, face, deck, aperture, bezel, pad):
    rng = np.random.default_rng(98)
    marks = Image.new('L', s.size)
    p = ImageDraw.Draw(marks)
    # Handling scratches gather near the latch and the thumb rest, in small parallel sets.
    for cx, cy, direction in [(220, 494, -0.42), (350, 498, -0.7), (572, 362, -0.83),
                              (94, 222, -0.31), (71, 290, -1.1), (448, 438, -0.66), (295, 42, -0.23)]:
        for _ in range(22):
            xx, yy = rng.normal(cx, 28), rng.normal(cy, 14)
            t, length = direction + rng.normal(0, .19), rng.uniform(3, 25)
            dx, dy = np.cos(t) * length, np.sin(t) * length
            p.line([(xx, yy), (xx + .55*dx, yy + .55*dy + rng.uniform(-1, 1)), (xx + dx, yy + dy)],
                   fill=int(rng.integers(12, 61)))
    groove = np.asarray(marks, dtype=np.float32)
    mask = sat(-face - 6) * sat(aperture - 6) * sat(bezel - 1) * sat(pad - 1)
    wear = (0.66 * np.roll(groove, 1, axis=0) - 0.44 * groove) * mask
    # Loose particles favour the joint between mouldings, not the centre of the glass.
    seams = np.minimum.reduce([abs(deck), abs(bezel + 3), abs(aperture + 4), abs(pad)])
    motes = (rng.random(s.x.shape) < (.0013 + .055 * np.exp(-seams / 3.6))) * rng.uniform(9, 55, s.x.shape)
    wear += (motes - .26*np.roll(motes, 1, axis=0)) * sat(-face) * sat(aperture + 1) * sat(bezel + 5)
    rgba = np.array(s.image)
    rgba[:, :, :3] = byte(rgba[:, :, :3] + wear[..., None])
    s.image = Image.fromarray(rgba)


def lid():
    s = Studio(640, 600, 196)
    x, y = s.x, s.y
    face = s.ellipse(320, 279, 308, 270)
    r = np.hypot(x - 320, (y - 279) * 308 / 270)
    a = np.arctan2((y - 279) * 308 / 270, x - 320)
    grain = 3.1 * np.sin(r * 2.1 + 0.5 * np.sin(7 * a)) + 0.9 * np.sin(r * 1.15)
    fan = 39 * np.cos(2 * a + 1.2) + 11 * np.cos(4 * a - 0.75) + 6 * np.cos(a + 2.4)
    dome = -0.00012 * r * r
    s.surface(face, [171, 173, 171], 10, 7, tone=fan * 0.6, crown=dome, gloss=1.20)
    s.surface(face + 6, [184, 185, 181], 13, 3, tone=fan + grain, crown=dome, gloss=0.72, grain=2.1)
    # A curved segment of the optical well. Inside the gasket the lid PNG is actually clear.
    sill = y - (208 - 0.15 * (x - 320) - 0.00055 * (x - 320) ** 2)
    aperture = -union(-s.ellipse(320, 292, 249, 256), -sill, 52)
    s.surface(aperture - 9, [153, 154, 150], 8, -5, tone=0.55 * fan, gloss=0.85)
    s.surface(aperture - 3, [37, 43, 45], 4, -3, gloss=0.65)
    glint = 31 * np.exp(-((x + 1.8 * y - 620) / 66) ** 2) + 18 * np.exp(-((x + 1.8 * y - 713) / 12) ** 2)
    glass = Image.fromarray(byte(np.dstack([92 + glint, 108 + glint, 110 + glint])))
    glass.putalpha(Image.fromarray(byte(glint * 1.30 + 143 * np.exp(np.minimum(aperture, 0) / 5.5))))
    s.image.paste(glass, (0, 0), Image.fromarray(byte(255 * sat(0.5 - aperture))))

    # The readout housing grows into the key surround like a single die casting.
    deck = union(s.box(209, 318, 381, 166, 33), s.ellipse(460, 316, 135, 142), 59)
    deck = np.maximum(deck, face + 3)
    s.shadow(deck, (1, 4), 3.5, 0.52)
    s.surface(deck, [158, 164, 164], 9, 5, crown=-0.00018 * (y - 260) ** 2,
              tone=-0.070 * (y - 290) - 0.018 * (x - 285) + 4.3 * s.stipple, gloss=0.8, grain=2.7)
    bezel = s.box(208, 329, 348, 136, 16)
    s.surface(bezel, [143, 147, 145], 6, -5, gloss=1.0)
    s.surface(bezel + 3.5, [54, 61, 59], 7, -3, gloss=0.6)
    glass_edge = bezel + 8
    # A passive foil reflector behind a polarizer, shaded by the lip above it.
    fleck = 3.8 * s.stipple + 1.25 * np.sin(2.8 * x + 1.15 * y + s.grain * .4)
    grazing = 10 * np.exp(-((x + .8 * y - 396) / 86) ** 2) - 16 * sat((x - 282) / 100) ** 2
    shade = -33 * np.exp(-np.maximum(y - 269, 0) / 11) - 11 * np.exp(np.minimum(glass_edge, 0) / 6)
    s.surface(glass_edge, [165, 188, 152], 2.5, -1.5, gloss=0,
              tone=shade + fleck + grazing + 2.3 * s.mottle, grain=3.4)
    s.label((49, 250), 'DIGITAL AUDIO', 12, (49, 57, 55), face='bold')
    s.label((366, 250), 'PD-95', 13, (52, 60, 59), face='italic', anchor='rm')

    xc, yc = 479, 344
    well = union(s.box(xc, yc, 189, 53, 23), s.box(xc, yc, 70, 162, 24), 13)
    s.surface(well - 3, [130, 134, 132], 5, -3, gloss=0.85)
    s.surface(well, [75, 79, 78], 4, -2, gloss=0.38)
    keys = [(xc - 38, 225, 'disc-'), (xc + 38, 225, 'disc+'), (xc, yc - 55, 'shuffle'),
            (xc - 60, yc, 'previous'), (xc + 60, yc, 'next'), (xc, yc + 55, 'repeat')]
    for xx, yy, kind in keys:
        disc = kind.startswith('disc')
        d = s.box(xx, yy, 68 if disc else 62, 40 if disc else 46, 15 if disc else 13)
        s.surface(d - 2, [49, 54, 53], 3, -2)
        s.surface(d + 1.3, [197, 197, 187] if disc else [193, 196, 193], 6, 4,
                  tone=-0.43 * (y - yy) + 0.11 * (x - xx), gloss=1.1, grain=1.2)
        glyph(s, xx, yy - 1, kind)
    # Silkscreen under the controls, with no donor branding or baked-in track information.
    s.label((258, 464), 'rr95', 48, (44, 49, 50), face='italic', anchor='mm')
    p = ImageDraw.Draw(s.image)
    for off in (0, 9, 18):
        p.polygon([(191 + off, 455), (197 + off, 455), (187 + off, 478), (181 + off, 478)], fill=(162, 66, 40))
    s.label((318, 461), 'PORTABLE', 12, (52, 57, 57), face='bold')
    s.label((318, 475), 'DISC PLAYER', 12, (53, 58, 58))
    s.label((333, 525), 'OPEN  >', 10, (55, 57, 57), face='bold', anchor='mm')
    patina(s, face, deck, aperture, bezel, well)
    return s.image


def medium():
    s = Studio(512, 512, 44)
    x, y = s.x - 256, s.y - 256
    r, a = np.hypot(x, y), np.arctan2(y, x)
    foil = 169 + 37 * np.cos(2 * a + 0.65) + 8 * np.cos(6 * a) + 0.070 * r
    spectral = 28 * np.maximum(0, np.cos(3 * a - 0.55)) ** 7
    rgb = np.stack([foil + spectral * np.cos(5 * a + r / 48 + k) for k in (0, 2.1, 4.2)], axis=-1)
    rgb += (1.5 * np.sin(r * 2.4) + s.grain * 1.4)[..., None]
    s.coat(r - 255.3, [123, 129, 128])
    s.coat(r - 252.5, rgb)
    printable = np.maximum(r - 238, 79 - r)
    # Asymmetric, two-ink screen print makes rotation visible through the window.
    u = x + 0.55 * y
    ink = np.minimum(np.maximum(u + 165, -u - 195), np.maximum(u + 70, -u - 139))
    s.coat(np.maximum(printable, ink), np.float32([169, 61, 35]) + (foil * 0.08)[..., None])
    s.coat(np.maximum(printable, np.maximum(u + 30, -u - 62)), [50, 60, 61])
    s.coat(np.maximum(printable, np.maximum(u - 173, -u + 169)), [71, 77, 77])
    s.label((323, 130), '95', 81, (48, 56, 58), face='italic', anchor='mm')
    s.label((146, 344), 'rr95', 40, (239, 230, 202), face='italic', anchor='mm')
    s.label((258, 416), 'DIGITAL AUDIO', 15, (50, 57, 60), face='bold', anchor='mm')
    s.label((258, 434), 'STEREO   /   01', 11, (57, 63, 65), anchor='mm')
    s.surface(r - 77, [156, 161, 156], 2.7, 1.6, tone=14 * np.cos(2 * a))
    alpha = np.asarray(s.image.getchannel('A')) * sat(r - 32.5) * (0.6 + 0.4 * sat((r - 67) / 3))
    s.image.putalpha(Image.fromarray(byte(alpha)))
    return s.image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=OUT)
    out = parser.parse_args().out
    out.mkdir(parents=True, exist_ok=True)
    for name, render in [('BASE', body), ('LID', lid), ('DISC', medium)]:
        render().save(out / f'CDPLAYER-{name}.png', optimize=True)


if __name__ == '__main__':
    main()

import argparse
import math
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

from PIL import Image, ImageChops

SUFFIX = "-wide.png"
BASE = "BASE"
DETAILS = {"POSTCARD": (243, 0, 397, 480), "STREET": (146, 230, 258, 250)}
BACKUP = "POSTCARD-originals.zip"


def lround(value):
    return int(math.floor(value + 0.5))


def child(parent, name, directory):
    if parent.is_dir():
        for entry in parent.iterdir():
            if entry.name.lower() == name.lower() and entry.is_dir() == directory:
                return entry
    return None


def anchor(folder, width, height):
    x0, y0, w0, h0 = DETAILS[folder.upper()]
    s = height / 480.0
    ox = (width - 640 * s) / 2
    return lround(ox + x0 * s), lround(y0 * s), lround(ox + (x0 + w0) * s), lround((y0 + h0) * s)


def is_detail(size):
    return size[0] * 3 < size[1] * 4


def base_for(path):
    folder = path.parent
    if folder.name.upper() not in DETAILS or path.stem.upper().split("-")[0] == BASE:
        return None
    suffixes = (SUFFIX, ".png") if path.name.lower().endswith(SUFFIX) else (".png", SUFFIX)
    if folder.name.upper() == "POSTCARD":
        for suffix in suffixes:
            found = child(folder.parent, folder.name + suffix, False)
            if found:
                with Image.open(found) as image:
                    if is_detail(image.size):
                        return found
        return None
    suffixes = (SUFFIX, ".png")
    candidates = [(folder.parent, folder.name), (folder, BASE)] if region_file(path) else \
        [(folder, BASE), (folder.parent, folder.name)]
    for parent, name in candidates:
        for suffix in suffixes:
            found = child(parent, name + suffix, False)
            if found:
                return found
    return None


def region_file(path):
    return child(path.parent, path.stem + ".rect", False) if path.parent.name.upper() == "STREET" else None


def region_position(path, canvas, patch):
    rect = region_file(path)
    if not rect:
        return None
    parts = rect.read_text(encoding="ascii").split()
    if len(parts) != 6 or parts[0] != "RR95_REGION" or not all(p.isascii() and p.isdigit() for p in parts[1:]):
        raise SystemExit(f"invalid Street region: {rect}")
    version, x, y, width, height = map(int, parts[1:])
    if version != 1 or any(v > 65536 for v in (x, y, width, height)) or (width, height) != canvas or \
            x + patch[0] > width or y + patch[1] > height:
        raise SystemExit(f"Street region does not fit its canvas: {rect}")
    return x, y


def compose(base, detail, folder, position=None):
    if folder.upper() == "POSTCARD":
        if not is_detail(base.size):
            raise SystemExit("postcard sections require a left section, not a full-screen base")
        if base.height != detail.height:
            raise SystemExit(f"postcard sections must have the same height: {base.size}, {detail.size}")
        out = Image.new("RGB", (base.width + detail.width, base.height))
        out.paste(base.convert("RGB"), (0, 0))
        out.paste(detail.convert("RGB"), (base.width, 0))
        return out
    _, _, right, bottom = anchor(folder, base.width, base.height)
    x, y = position if position is not None else (right - detail.width, bottom - detail.height)
    if x < 0 or y < 0 or x + detail.width > base.width or y + detail.height > base.height:
        raise SystemExit(f"a {detail.width}x{detail.height} detail does not fit a {base.width}x{base.height} base")
    out = base.convert("RGB")
    if detail.mode in ("RGBA", "LA", "PA") or "transparency" in detail.info:
        rgba = detail.convert("RGBA")
        out.paste(rgba.convert("RGB"), (x, y), rgba.getchannel("A"))
    else:
        out.paste(detail.convert("RGB"), (x, y))
    return out


def load(path):
    with Image.open(path) as image:
        image.load()
        return image.copy()


def open_art(path):
    image = load(path)
    if not is_detail(image.size) and not region_file(path):
        return image
    if path.stem.upper().split("-")[0] == "POSTCARD":
        folder = child(path.parent, "POSTCARD", True)
        suffix = SUFFIX if path.name.lower().endswith(SUFFIX) else ".png"
        for name in ("KLUB", "CITY"):
            right = child(folder, name + suffix, False) if folder else None
            if right:
                with Image.open(right) as part:
                    if part.height == image.height and is_detail(part.size):
                        out = Image.new("RGB", (image.width + part.width, image.height))
                        out.paste(image.convert("RGB"), (0, 0))
                        return out
        raise SystemExit(f"missing matching postcard right section for {path}")
    base = base_for(path)
    if base:
        background = load(base)
        return compose(background, image, path.parent.name, region_position(path, background.size, image.size))
    if region_file(path):
        raise SystemExit(f"missing Street region base for {path}")
    if path.parent.name.upper() == "POSTCARD":
        raise SystemExit(f"missing postcard left section for {path}")
    return image


def pictures(folder):
    found = {}
    if folder and folder.is_dir():
        for entry in folder.iterdir():
            if entry.is_file() and entry.name.lower().endswith(SUFFIX):
                name = entry.name[:-len(SUFFIX)].upper()
                if name != BASE:
                    found[name] = entry
    return dict(sorted(found.items()))


def changed_mask(a, b):
    r, g, blue = ImageChops.difference(a.convert("RGB"), b.convert("RGB")).split()
    return ImageChops.lighter(ImageChops.lighter(r, g), blue).point(lambda v: 255 if v else 0)


def differing(a, b):
    if a.size != b.size:
        return a.width * a.height, (0, 0) + a.size
    mask = changed_mask(a, b)
    return mask.histogram()[255], mask.getbbox()


def split_seam(images, reference):
    first = images[reference]
    seam = anchor("POSTCARD", *first.size)[0]
    original = seam
    for image in images.values():
        _, box = differing(first.crop((0, 0, seam, first.height)), image.crop((0, 0, seam, image.height)))
        if box:
            seam = min(seam, box[0])
    if seam != original:
        print(f"shared left section ends at x {seam} instead of {original}, preserving each course's frame pixels")
    if seam <= 0 or not is_detail((seam, first.height)) or not is_detail((first.width - seam, first.height)):
        raise SystemExit("the pictures do not have a shared left section suitable for two adjacent postcard pieces")
    return seam


def oxipng(exe, files):
    if exe and files:
        subprocess.run([str(exe), "-o", "4", "--strip", "safe", "-q", *map(str, files)], check=True)


def images_dir(data):
    return child(data, "IMAGES", True) or data / "IMAGES"


def cmd_split(args):
    root = images_dir(args.data)
    source = child(root, "POSTCARD", True)
    found = pictures(source)
    images = {}
    for name, path in found.items():
        image = load(path)
        if is_detail(image.size):
            raise SystemExit(f"{path} is already split; nothing written")
        if image.convert("RGBA").getchannel("A").getextrema() != (255, 255):
            raise SystemExit(f"{path} is not opaque; nothing written")
        images[name] = image.convert("RGB")
    if not images:
        raise SystemExit(f"no full postcards in {source}")
    if len({image.size for image in images.values()}) != 1:
        raise SystemExit("the full postcards are not all one size; nothing written")
    reference = args.left.upper() if args.left else "CITY" if "CITY" in images else next(iter(images))
    if reference not in images:
        raise SystemExit(f"no postcard {reference} to take the left section from; nothing written")
    seam = split_seam(images, reference)
    first = images[reference]
    left = first.crop((0, 0, seam, first.height))
    rights = {name: image.crop((seam, 0, image.width, image.height)) for name, image in images.items()}
    out = args.out or root
    backup = out / BACKUP
    targets = [out / ("POSTCARD" + SUFFIX), *[out / "POSTCARD" / p.name for p in found.values()]]
    if backup.exists():
        raise SystemExit(f"{backup} already exists; nothing written")
    if out.resolve() != root.resolve() and any(p.exists() for p in targets):
        raise SystemExit(f"{out} already holds split output; nothing written")
    with tempfile.TemporaryDirectory(prefix="postcard-split-", dir=root.parent) as temporary:
        stage = Path(temporary)
        written = [stage / targets[0].name]
        left.save(written[0], optimize=True)
        for name, right in rights.items():
            written.append(stage / found[name].name)
            right.save(written[-1], optimize=True)
        oxipng(args.oxipng, written)
        left = load(written[0])
        for name in rights:
            right = load(stage / found[name].name)
            pixels, where = differing(compose(left, right, "POSTCARD"), images[name])
            if pixels:
                raise SystemExit(f"{name}: {pixels} pixels differ in {where}; nothing written")
            print(f"{name:9} {right.width}x{right.height}, 0 pixels differ")
        out.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(backup, "x", zipfile.ZIP_STORED) as archive:
            for path in found.values():
                archive.write(path, "POSTCARD/" + path.name)
            existing = child(root, "POSTCARD" + SUFFIX, False)
            if existing:
                archive.write(existing, existing.name)
        for src, dst in zip(written, targets):
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
        before = sum(p.stat().st_size for p in written)
    print(f"left {left.width}x{left.height} from {reference}; {len(rights)} right sections, {before} bytes split")
    print(f"originals preserved in {backup}")


def street_pictures(folder):
    if not folder or not folder.is_dir():
        return {}
    return {p.stem.upper(): p for p in sorted(folder.iterdir()) if p.is_file() and p.name.lower().endswith("-lit.png")}


def cmd_split_street(args):
    root = images_dir(args.data)
    source = child(root, "STREET", True)
    found = street_pictures(source)
    base_path = child(root, "STREET" + SUFFIX, False) or child(root, "STREET.png", False)
    if not found or not base_path:
        raise SystemExit("need STREET-wide.png (or STREET.png) and full STREET/*-lit.png pictures; nothing written")
    base = load(base_path)
    if base.convert("RGBA").getchannel("A").getextrema() != (255, 255):
        raise SystemExit(f"{base_path} is not opaque; nothing written")
    base = base.convert("RGB")
    out = args.out or root
    targets = [out / base_path.name]
    for path in found.values():
        targets.extend((out / "STREET" / path.name, out / "STREET" / (path.stem + ".rect")))
    backup = out / "STREET-originals.zip"
    if backup.exists() or (out.resolve() != root.resolve() and any(p.exists() for p in targets)):
        raise SystemExit(f"{out} already holds Street split output or a backup; nothing written")
    originals = {}
    with tempfile.TemporaryDirectory(prefix="street-split-", dir=root.parent) as temporary:
        stage = Path(temporary)
        shutil.copyfile(base_path, stage / base_path.name)
        folder = stage / "STREET"
        folder.mkdir()
        written = [stage / base_path.name]
        for name, path in found.items():
            image = load(path)
            if region_file(path) or image.size != base.size:
                raise SystemExit(f"{path} is already split or does not match the Street canvas; nothing written")
            if image.convert("RGBA").getchannel("A").getextrema() != (255, 255):
                raise SystemExit(f"{path} is not opaque; nothing written")
            image = image.convert("RGB")
            originals[name] = image
            pixels, box = differing(base, image)
            box = box or (0, 0, 1, 1)
            patch = folder / path.name
            rect = patch.with_suffix(".rect")
            crop = image.crop(box).convert("RGBA")
            mask = changed_mask(base.crop(box), crop)
            crop.putalpha(mask)
            crop.paste((0, 0, 0, 0), (0, 0), ImageChops.invert(mask))
            crop.save(patch, optimize=True)
            rect.write_text(f"RR95_REGION 1 {box[0]} {box[1]} {base.width} {base.height}\n", encoding="ascii")
            written.extend((patch, rect))
            print(f"{name:10} {box[2] - box[0]}x{box[3] - box[1]} at {box[:2]}, {pixels} changed pixels")
        oxipng(args.oxipng, written[1::2])
        for name, path in found.items():
            pixels, where = differing(open_art(folder / path.name), originals[name])
            if pixels:
                raise SystemExit(f"{name}: {pixels} pixels differ in {where}; nothing written")
        out.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(backup, "x", zipfile.ZIP_STORED) as archive:
            archive.write(base_path, base_path.name)
            for path in found.values():
                archive.write(path, "STREET/" + path.name)
        for src, dst in zip(written, targets):
            if dst.resolve() == base_path.resolve():
                continue
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
    print(f"{len(found)} Street patches verified, 0 differing reconstructed pixels; originals in {backup}")


def joined(args):
    root = images_dir(args.data)
    kind = getattr(args, "folder", "POSTCARD")
    source = child(root, kind, True)
    found = street_pictures(source) if kind == "STREET" else pictures(source)
    for name, path in found.items():
        yield name, open_art(path).convert("RGB")


def cmd_join(args):
    kind = getattr(args, "folder", "POSTCARD")
    out = args.out or images_dir(args.data) / (kind + "-JOINED")
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for name, picture in joined(args):
        written.append(out / (name + (".png" if kind == "STREET" else SUFFIX)))
        picture.save(written[-1], optimize=True)
        print(written[-1])
    if not written:
        raise SystemExit("no pictures to join")
    oxipng(args.oxipng, written)
    print(f"{len(written)} pictures in {out}")


def cmd_check(args):
    root = images_dir(args.data)
    kind = getattr(args, "folder", "POSTCARD")
    backup = kind + "-originals.zip"
    full = args.full
    originals = (street_pictures(full) if kind == "STREET" else pictures(full)) if full else {}
    archive = None
    if not full:
        if not (root / backup).is_file():
            raise SystemExit(f"no {root / backup}; pass --full <folder of full pictures>")
        archive = zipfile.ZipFile(root / backup)
        suffix = ".png" if kind == "STREET" else SUFFIX
        originals = {Path(p).name[:-len(suffix)].upper(): p for p in archive.namelist()
                     if p.upper().startswith(kind + "/") and p.lower().endswith(suffix)}
    bad = checked = 0
    try:
        for name, picture in joined(args):
            if name not in originals:
                raise SystemExit(f"{name}: no full reference picture")
            if archive:
                with archive.open(originals[name]) as file, Image.open(file) as image:
                    original = image.convert("RGB")
            else:
                original = load(originals[name])
            pixels, where = differing(picture, original)
            print(f"{name:9} {pixels} pixels differ{'' if not pixels else f' in {where}'}")
            bad += pixels
            checked += 1
        if checked != len(originals):
            raise SystemExit("not every reference picture has a matching split picture")
    finally:
        if archive:
            archive.close()
    print(f"{checked} pictures checked, {bad} pixels differ")
    if bad or not checked:
        raise SystemExit(1)


RESTROOM_PHOTOS = {"RESTB": 1, "RESTA": 5}
RESTROOM_NEW = (2, 3, 4, 6)


def restroom_tools():
    try:
        import cv2
        import numpy
    except ImportError:
        raise SystemExit("the restroom command needs numpy and opencv-python")
    return cv2, numpy


def find_file(folder, *names):
    for name in names:
        found = child(folder, name, False) if folder else None
        if found:
            return found
    raise SystemExit(f"{folder} has none of {', '.join(names)}")


def read_bgr(cv2, np, path):
    image = cv2.imdecode(np.fromfile(str(path), np.uint8), cv2.IMREAD_COLOR)
    if image is None:
        raise SystemExit(f"cannot read {path}")
    return image


def photo_fit(cv2, np, picture, card):
    sift = cv2.SIFT_create(8000)
    k1, d1 = sift.detectAndCompute(cv2.cvtColor(picture, cv2.COLOR_BGR2GRAY), None)
    k2, d2 = sift.detectAndCompute(cv2.cvtColor(card, cv2.COLOR_BGR2GRAY), None)
    pairs = [a for a, b in cv2.BFMatcher().knnMatch(d1, d2, k=2) if a.distance < 0.75 * b.distance]
    p1 = np.float32([k1[a.queryIdx].pt for a in pairs])
    p2 = np.float32([k2[a.trainIdx].pt for a in pairs])
    cv2.setRNGSeed(95)
    matrix, inliers = cv2.estimateAffine2D(p1, p2, method=cv2.RANSAC, ransacReprojThreshold=1.5,
                                           maxIters=20000, confidence=0.999)
    if matrix is None or inliers.sum() < 50:
        raise SystemExit("the restroom picture could not be found in the postcard")
    keep = inliers.ravel() == 1
    matrix, _ = cv2.estimateAffine2D(p1[keep], p2[keep], method=cv2.LMEDS)
    error = np.linalg.norm(p1[keep] @ matrix[:, :2].T + matrix[:, 2] - p2[keep], axis=1)
    return matrix, int(keep.sum()), float(np.sqrt((error ** 2).mean()))


def largest(cv2, np, binary):
    count, labels, stats, _ = cv2.connectedComponentsWithStats(binary.astype(np.uint8))
    if count < 2:
        raise SystemExit("the two restroom postcards do not differ where the photo is")
    return labels == 1 + int(np.argmax(stats[1:, cv2.CC_STAT_AREA]))


def filled(cv2, np, binary):
    count, labels = cv2.connectedComponents((~binary).astype(np.uint8))
    edge = set(np.unique(np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]])))
    return ~np.isin(labels, sorted(edge - {0})) if count > 1 else binary


def photo_mask(cv2, np, card_a, card_b):
    h = card_b.shape[0]
    same = np.abs(card_a.astype(np.int16) - card_b.astype(np.int16)).max(2) < 24
    k = max(3, int(round(h / 160)) | 1)
    differ = cv2.morphologyEx((~same).astype(np.uint8), cv2.MORPH_CLOSE, np.ones((k, k), np.uint8))
    core = filled(cv2, np, largest(cv2, np, differ))
    depth = cv2.distanceTransform(core.astype(np.uint8), cv2.DIST_L2, 5)
    light = np.minimum(cv2.cvtColor(card_a, cv2.COLOR_BGR2GRAY), cv2.cvtColor(card_b, cv2.COLOR_BGR2GRAY)) > 40
    reach = same & light & (depth <= h * 0.08)
    count, labels = cv2.connectedComponents(reach.astype(np.uint8))
    outside = np.isin(labels, sorted(set(np.unique(labels[reach & ~core])) - {0}))
    band = cv2.dilate(outside.astype(np.uint8), np.ones((3, 3), np.uint8), iterations=2).astype(bool) & same
    opening = filled(cv2, np, largest(cv2, np, ~(outside | band)))
    sigma = h / 400
    field = cv2.GaussianBlur(opening.astype(np.float32), (0, 0), sigma)
    alpha = np.clip((field - 0.5) * 2.5 * sigma + 0.5, 0, 1)
    near = cv2.distanceTransform((field <= 0.5).astype(np.uint8), cv2.DIST_L2, 3) <= 1.5
    alpha[outside & ~near] = 0
    inside = alpha >= 0.5
    kept = int((core & ~inside).sum())
    ghost = int((~same & (alpha == 0)).sum())
    return alpha, int(inside.sum()), kept, ghost


def photo_blur(cv2, picture, sigma):
    return cv2.GaussianBlur(picture, (0, 0), sigma) if sigma > 0 else picture


def photo_build(cv2, np, card, picture, matrix, mask, color, sigma):
    h, w = card.shape[:2]
    warped = cv2.warpAffine(photo_blur(cv2, picture.astype(np.float32), sigma), matrix, (w, h),
                            flags=cv2.INTER_CUBIC, borderMode=cv2.BORDER_REFLECT)
    flat = np.c_[warped.reshape(-1, 3), np.ones(h * w, np.float32)] @ color
    out = card.astype(np.float32) * (1 - mask[..., None]) + flat.reshape(h, w, 3) * mask[..., None]
    return np.clip(out + 0.5, 0, 255).astype(np.uint8)


def photo_color(cv2, np, card, picture, matrix, mask, sigma):
    h, w = card.shape[:2]
    warped = cv2.warpAffine(photo_blur(cv2, picture.astype(np.float32), sigma), matrix, (w, h),
                            flags=cv2.INTER_CUBIC, borderMode=cv2.BORDER_REFLECT)
    core = cv2.erode((mask > 0.99).astype(np.uint8), np.ones((5, 5), np.uint8)).astype(bool)
    source = np.c_[warped[core], np.ones(core.sum(), np.float32)]
    color, *_ = np.linalg.lstsq(source, card[core].astype(np.float32), rcond=None)
    return color.astype(np.float32), core


def restroom_set(cv2, np, label, cards, pictures):
    card_a, card_b = cards["RESTA"], cards["RESTB"]
    if card_a.shape != card_b.shape:
        raise SystemExit(f"{label}: RESTA and RESTB are not the same size")
    reference = pictures[RESTROOM_PHOTOS["RESTB"]]
    matrix, inliers, rms = photo_fit(cv2, np, reference, card_b)
    scale = float(np.sqrt(abs(np.linalg.det(matrix[:, :2]))))
    angle = float(np.degrees(np.arctan2(matrix[1, 0], matrix[0, 0])))
    mask, opening, kept, ghost = photo_mask(cv2, np, card_a, card_b)
    best = None
    for step in range(0, 21):
        sigma = step * 0.1 / scale
        color, core = photo_color(cv2, np, card_b, reference, matrix, mask, sigma)
        rebuilt = photo_build(cv2, np, card_b, reference, matrix, mask, color, sigma)
        error = float(np.abs(rebuilt[core].astype(np.float32) - card_b[core]).mean())
        if not best or error < best[0]:
            best = (error, sigma, color)
    error, sigma, color = best
    print(f"{label}: REST1 sits in RESTB at {scale:.3f} scale, {angle:.1f} degrees ({inliers} matches, "
          f"{rms:.2f} px); photo opening {opening} px, {kept} px of frame, curl and pin kept from RESTB "
          f"inside where the photos differ, {ghost} px where RESTA and RESTB differ left outside it; "
          f"blur {sigma:.2f}; REST1 rebuilds RESTB's photo within {error:.1f} levels")
    built = {n: photo_build(cv2, np, card_b, pictures[n], matrix, mask, color, sigma) for n in RESTROOM_NEW}
    for n, picture in built.items():
        changed = np.abs(picture.astype(np.int16) - card_b.astype(np.int16)).max(2) > 0
        print(f"{label}: REST{n} differs from RESTB in {int((changed & (mask == 0)).sum())} px outside the photo "
              f"opening and {int((changed & (mask > 0) & (mask < 0.5)).sum())} px of its antialiased edge")
    return built


def restroom_cards(postcard):
    paths = {n: find_file(postcard, n + SUFFIX, n + ".png") for n in RESTROOM_PHOTOS}
    cards = {n: load(path) for n, path in paths.items()}
    if len({image.size for image in cards.values()}) != 1:
        raise SystemExit("HD: RESTA and RESTB are not the same size; nothing written")
    for name, image in cards.items():
        if not is_detail(image.size):
            raise SystemExit(f"{name} is a full picture; run split first; nothing written")
        left_path = base_for(paths[name])
        if not left_path:
            raise SystemExit(f"missing postcard left section for {paths[name]}; nothing written")
        left = load(left_path)
        if left.height != image.height:
            raise SystemExit(f"postcard sections must have the same height: {left.size}, {image.size}; nothing written")
    return cards


def cmd_restroom(args):
    root = images_dir(args.data)
    postcard = child(root, "POSTCARD", True)
    hd_images = restroom_cards(postcard)
    cv2, np = restroom_tools()
    game_images = images_dir(args.game)
    restroom = child(root, "RESTROOM", True)
    original_cards = {n: read_bgr(cv2, np, find_file(child(game_images, "POSTCARD", True), n + ".RRI"))
                      for n in RESTROOM_PHOTOS}
    original_pictures = {i: read_bgr(cv2, np, find_file(child(game_images, "RESTROOM", True), f"REST{i}.RRI"))
                         for i in range(1, 7)}
    hd_cards = {n: np.ascontiguousarray(np.asarray(image.convert("RGB"))[..., ::-1]) for n, image in hd_images.items()}
    hd_pictures = {i: read_bgr(cv2, np, find_file(restroom, f"REST{i}" + SUFFIX, f"REST{i}.png")) for i in range(1, 7)}
    original = restroom_set(cv2, np, "original", original_cards, original_pictures)
    hd = restroom_set(cv2, np, "HD", hd_cards, hd_pictures)
    out = args.out or postcard
    with tempfile.TemporaryDirectory(prefix="restroom-postcards-") as temporary:
        stage = Path(temporary)
        written = []
        for n, picture in original.items():
            path = stage / f"REST{n}.RRI"
            Image.fromarray(picture[..., ::-1]).save(path, "JPEG", quality=98, subsampling=0, optimize=True)
            written.append(path)
        for n, picture in hd.items():
            path = stage / f"REST{n}{SUFFIX}"
            Image.fromarray(picture[..., ::-1]).save(path, optimize=True)
            written.append(path)
        oxipng(args.oxipng, [p for p in written if p.suffix.lower() == ".png"])
        for path in written:
            size = hd_images["RESTB"].size if path.suffix.lower() == ".png" else original_cards["RESTB"].shape[1::-1]
            with Image.open(path) as image:
                if image.size != size:
                    raise SystemExit(f"{path.name}: expected {size}, got {image.size}; nothing written")
                print(f"{path.name:16} {image.width}x{image.height}, {path.stat().st_size:8} bytes")
        out.mkdir(parents=True, exist_ok=True)
        for path in written:
            shutil.copyfile(path, out / path.name)


def main():
    parser = argparse.ArgumentParser(description="Split HQ postcards into adjacent sections and Street scenes into overlays")
    sub = parser.add_subparsers(dest="command", required=True)
    one = sub.add_parser("split", help="write IMAGES/POSTCARD-wide.png plus POSTCARD/<name>-wide.png right sections")
    one.add_argument("data", type=Path, help="rr95data folder that holds IMAGES")
    one.add_argument("--left", help="postcard to take the shared left section from (default: CITY or the first picture)")
    one.add_argument("--out", type=Path, help="output IMAGES folder; leave the input pictures alone")
    one.add_argument("--oxipng", type=Path, help="oxipng executable for a lossless size pass")
    one.set_defaults(run=cmd_split)
    two = sub.add_parser("join", help="join the left and right sections into complete scenes")
    two.add_argument("data", type=Path, help="rr95data folder that holds IMAGES")
    two.add_argument("--out", type=Path, help="output folder (default: <data>/IMAGES/POSTCARD-JOINED)")
    two.add_argument("--oxipng", type=Path, help="oxipng executable for a lossless size pass")
    two.set_defaults(run=cmd_join)
    three = sub.add_parser("check", help="compare joined scenes with preserved full originals, pixel by pixel")
    three.add_argument("data", type=Path, help="rr95data folder that holds IMAGES")
    three.add_argument("--full", type=Path, help="full reference pictures (default: IMAGES/POSTCARD-originals.zip)")
    three.set_defaults(run=cmd_check)
    four = sub.add_parser("restroom", help="make postcards for the four restroom pictures RESTA and RESTB leave out")
    four.add_argument("data", type=Path, help="rr95data folder that holds IMAGES")
    four.add_argument("--game", type=Path, required=True, help="Road Rash folder that holds the original IMAGES")
    four.add_argument("--out", type=Path, help="output folder (default: <data>/IMAGES/POSTCARD)")
    four.add_argument("--oxipng", type=Path, help="oxipng executable for a lossless size pass")
    four.set_defaults(run=cmd_restroom)
    for command, run, help_text in (("split-street", cmd_split_street, "cut only the changed Street regions"),
                                    ("join-street", cmd_join, "assemble the base and Street overlays"),
                                    ("check-street", cmd_check, "compare assembled Street scenes with their originals")):
        street = sub.add_parser(command, help=help_text)
        street.add_argument("data", type=Path, help="rr95data folder that holds IMAGES")
        if command == "check-street":
            street.add_argument("--full", type=Path, help="full reference scenes (default: IMAGES/STREET-originals.zip)")
        else:
            street.add_argument("--out", type=Path, help="output IMAGES tree for split, or full scene folder for join")
            street.add_argument("--oxipng", type=Path, help="oxipng executable for a lossless size pass")
        street.set_defaults(run=run, folder="STREET")
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()

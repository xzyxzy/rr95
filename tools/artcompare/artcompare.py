import argparse
import functools
import http.server
import json
import os
import re
import shutil
import sys
import threading
import webbrowser
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
OUT = HERE / 'out'
SKIP_DIRS = {'POSTCARD-FULL', 'POSTCARD-JOINED', 'STREET-JOINED', 'SAVESCREEN'}
sys.path.insert(0, str(HERE.parent / 'postcards'))


def find_game(arg):
    if arg:
        return Path(arg)
    for ini in (REPO / 'rr95.ini', *REPO.glob('build*/**/rr95.ini')):
        if ini.is_file():
            m = re.search(r'^\s*data_folder\s*=\s*(.+?)\s*(?:[;#].*)?$', ini.read_text(encoding='utf-8', errors='replace'), re.M)
            if m:
                return Path(m.group(1).strip('"'))
    raise SystemExit('Game folder not found. Pass --game <folder that holds IMAGES>.')


def images_dir(game):
    for p in (game / 'IMAGES', game / 'Images', game / 'ROADRASH' / 'IMAGES'):
        if p.is_dir():
            return p
    raise SystemExit('No IMAGES folder in %s' % game)


def jpeg_size(data):
    i = 2
    while i + 9 < len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        if data[i + 1] in (0xC0, 0xC1, 0xC2):
            return int.from_bytes(data[i + 7:i + 9], 'big'), int.from_bytes(data[i + 5:i + 7], 'big')
        i += 2 + int.from_bytes(data[i + 2:i + 4], 'big')
    return 640, 480


def game_rect(w, h):
    return dict(x=0 if w in (640, 243) else 243 if w == 397 else 146, y=0 if h == 480 else 230, w=w, h=h)


def key(rel):
    stem = re.sub(r'(-wide|-lit)$', '', Path(rel).stem, flags=re.I)
    return str(Path(rel).parent / stem).replace('\\', '/').upper()


def place(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists() and dst.stat().st_size == src.stat().st_size:
        return
    try:
        if dst.exists():
            dst.unlink()
        os.link(src, dst)
    except OSError:
        shutil.copyfile(src, dst)


def compose_detail(src, dst):
    if src.parent.name.upper() not in ('POSTCARD', 'STREET'):
        return False
    import split_postcards
    with split_postcards.Image.open(src) as image:
        detail = split_postcards.is_detail(image.size) or split_postcards.region_file(src) is not None
    if not detail or not split_postcards.base_for(src):
        return False
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists():
        dst.unlink()
    split_postcards.open_art(src).save(dst)
    return True


def build(game, hq):
    images = images_dir(game)
    originals = {}
    for p in sorted(images.rglob('*')):
        if p.suffix.upper() != '.RRI':
            continue
        rel = p.relative_to(images)
        dst = OUT / 'orig' / rel.with_suffix('.jpg')
        place(p, dst)
        originals[key(rel)] = (dst.relative_to(OUT).as_posix(), game_rect(*jpeg_size(p.read_bytes()[:65536])))
    made = set()
    for p in sorted(hq.rglob('*')):
        rel = p.relative_to(hq)
        if p.suffix.upper() != '.RRI' or key(rel) in originals or any(part.upper() in SKIP_DIRS for part in rel.parts[:-1]):
            continue
        dst = OUT / 'orig' / rel.with_suffix('.jpg')
        place(p, dst)
        originals[key(rel)] = (dst.relative_to(OUT).as_posix(), game_rect(*jpeg_size(p.read_bytes()[:65536])))
        made.add(key(rel))
    found = {}
    for p in sorted(hq.rglob('*.png')):
        rel = p.relative_to(hq)
        if any(part.upper() in SKIP_DIRS for part in rel.parts[:-1]):
            continue
        if p.parent.name.upper() in ('POSTCARD', 'STREET') and key(rel).split('/')[-1] == 'BASE':
            continue
        dst = OUT / 'hq' / rel
        if not compose_detail(p, dst):
            place(p, dst)
        found.setdefault(key(rel), []).append(dst.relative_to(OUT).as_posix())
    items = []
    for k in sorted(set(originals) | set(found)):
        for h in found.get(k, [None]):
            o, rect = originals.get(k, (None, None))
            name = k.split('/')[-1] + (' (lit)' if h and re.search(r'-lit\.png$', h, re.I) else '')
            lit = bool(h and re.search(r'-lit\.png$', h, re.I))
            pid = k + (' (lit)' if lit else '')
            if h and not lit and not re.search(r'-wide\.png$', h, re.I) and any(re.search(r'-wide\.png$', x, re.I) for x in found.get(k, [])):
                pid += ' | ' + h.split('/')[-1]
            if k in made:
                name += ' (new)'
            items.append(dict(id=pid, name=name, group=k.split('/')[0] if '/' in k else 'MENUS', path=k, orig=o, rect=rect, hq=h))
    shutil.copyfile(HERE / 'index.html', OUT / 'index.html')
    (OUT / 'manifest.json').write_text(json.dumps(items, indent=1), encoding='utf-8')
    both = sum(1 for i in items if i['orig'] and i['hq'])
    print('%d pictures: %d upscaled, %d not yet' % (len(items), both, sum(1 for i in items if not i['hq'])))


def serve(port):
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(OUT))
    server = http.server.ThreadingHTTPServer(('127.0.0.1', port), handler)
    url = 'http://127.0.0.1:%d/index.html' % port
    print('Serving %s (Ctrl+C to stop)' % url)
    threading.Timer(0.5, webbrowser.open, (url,)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


def main():
    ap = argparse.ArgumentParser(description='Compare the original menu art with the upscaled art pack.')
    ap.add_argument('--game', help='Road Rash game folder (default: data_folder from rr95.ini)')
    ap.add_argument('--hq', default=str(REPO / 'assets' / 'rr95data' / 'IMAGES'), help='upscaled art folder (rr95data\\IMAGES)')
    ap.add_argument('--port', type=int, default=8740)
    ap.add_argument('--no-serve', action='store_true', help='Only build the comparison files')
    a = ap.parse_args()
    build(find_game(a.game), Path(a.hq))
    if not a.no_serve:
        serve(a.port)


if __name__ == '__main__':
    main()

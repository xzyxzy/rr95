#!/usr/bin/env python3
"""Package the Windows Release build as Lite and Full player ZIPs."""

import argparse
import json
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import tempfile
import zipfile

if __package__:
    from .import_source import validate_path
else:
    from import_source import validate_path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build/release"
OUTPUT = ROOT / "build/release-packages"
LITE_TEMPLATE = ROOT / "assets/release/rr95datablank.zip"


def build_version():
    cache = (BUILD / "CMakeCache.txt").read_text(encoding="utf-8")
    match = re.search(r"^CMAKE_PROJECT_VERSION:STATIC=([0-9]+\.[0-9]+\.[0-9]+)$", cache, re.MULTILINE)
    if not match:
        raise RuntimeError("No release version in the CMake cache; build rr95 first")
    return match[1]


def common_files():
    paths = json.loads((ROOT / ".tools/paths.json").read_text(encoding="utf-8"))
    sdl = Path(paths["sdl3_dir"]).parents[2] / "share/licenses/SDL3"
    mingw = Path(paths["mingw_root"]) / "licenses"
    files = {
        "rr95.exe": BUILD / "bin/rr95.exe",
        "SDL3.dll": BUILD / "bin/SDL3.dll",
        "README.txt": ROOT / "assets/release/README.txt",
        "LICENSE": ROOT / "LICENSE",
        "licenses/SDL3.txt": sdl / "LICENSE.txt",
        "licenses/IJG.txt": ROOT / "src/game/jpeg/README",
        "licenses/dr_mp3-LICENSE.txt": ROOT / "third_party/dr_mp3/LICENSE.txt",
        "licenses/dr_mp3-NOTICE.txt": ROOT / "third_party/dr_mp3/NOTICE.txt",
        "licenses/MinGW-w64-runtime.txt": mingw / "mingw-w64/COPYING.MinGW-w64-runtime.txt",
        "licenses/GCC-GPL3.txt": mingw / "gcc/COPYING3",
        "licenses/GCC-runtime-exception.txt": mingw / "gcc/COPYING.RUNTIME",
    }
    tracked = subprocess.check_output(["git", "ls-files", "-z", "--", "assets/rr95data/"], cwd=ROOT)
    if not tracked:
        raise RuntimeError("No tracked files in assets/rr95data")
    for path in tracked.decode("utf-8").rstrip("\0").split("\0"):
        files[path.removeprefix("assets/")] = ROOT / path
    return files


def data_member_path(member):
    name = member.orig_filename
    if stat.S_ISLNK(member.external_attr >> 16) or re.search(r'[<>"|?*\x00-\x1f]', name):
        raise ValueError(f"Invalid data file: {name!r}")
    return validate_path(name.removesuffix("/") if member.is_dir() else name)


def add_lite_placeholders(lite):
    with zipfile.ZipFile(LITE_TEMPLATE) as template, zipfile.ZipFile(lite, "a", zipfile.ZIP_DEFLATED) as package:
        existing = {m.filename.removesuffix("/").casefold(): m.is_dir() for m in package.infolist()}
        for member in template.infolist():
            path = data_member_path(member)
            directory = member.is_dir()
            if path.parts[0] != "rr95data" or (not directory and path.name.casefold() != "readme.txt"):
                raise ValueError(f"Unexpected Lite template entry: {member.filename!r}")
            name = path.as_posix()
            key = name.casefold()
            if key in existing:
                if existing[key] != directory:
                    raise ValueError(f"Lite template file/directory conflict: {name!r}")
                continue
            if directory:
                package.mkdir(name)
            else:
                package.writestr(name, template.read(member))
            existing[key] = directory


def additional_files(archive, common):
    minimum = {name.casefold() for name in common}
    seen = set()
    extras = {}
    for member in archive.infolist():
        name = member.orig_filename
        if member.is_dir() or not name.casefold().startswith("rr95data/"):
            continue
        path = data_member_path(member)
        name = "/".join(("rr95data", *path.parts[1:]))
        key = name.casefold()
        if key in seen:
            raise ValueError(f"Duplicate data file: {name!r}")
        seen.add(key)
        if key not in minimum:
            extras[name] = member
    if not extras:
        raise ValueError("The data ZIP has no additional files under its top-level rr95data/ folder")
    files = minimum | seen
    for name in files:
        if any(str(parent) in files for parent in PurePosixPath(name).parents):
            raise ValueError(f"Data path is both a file and a directory: {name!r}")
    return extras


def write_packages(version, common, data_zip, output):
    output.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(data_zip) as data, tempfile.TemporaryDirectory(dir=output) as staging:
        extras = additional_files(data, common)
        lite = Path(staging) / f"rr95-{version}-win32-lite.zip"
        full = Path(staging) / f"rr95-{version}-win32-full.zip"
        with zipfile.ZipFile(lite, "w", zipfile.ZIP_DEFLATED) as package:
            for name, path in common.items():
                package.write(path, name)
        shutil.copyfile(lite, full)
        add_lite_placeholders(lite)
        with zipfile.ZipFile(full, "a", zipfile.ZIP_DEFLATED) as package:
            for name, member in extras.items():
                with data.open(member) as source, package.open(name, "w") as target:
                    shutil.copyfileobj(source, target, 1024 * 1024)
        for path in (lite, full):
            with zipfile.ZipFile(path) as package:
                bad = package.testzip()
                if bad is not None:
                    raise ValueError(f"Failed ZIP integrity check: {path.name}: {bad}")
        for path in (lite, full):
            path.replace(output / path.name)
        return output / lite.name, output / full.name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_zip", type=Path, help="ZIP containing the optional rr95data/ files")
    parser.add_argument("--output", type=Path, default=OUTPUT)
    args = parser.parse_args()
    try:
        packages = write_packages(build_version(), common_files(), args.data_zip, args.output)
    except (OSError, RuntimeError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f"{error}\n")
    for path in packages:
        print(f"{path.name}: {path.stat().st_size:,} bytes")


if __name__ == "__main__":
    main()

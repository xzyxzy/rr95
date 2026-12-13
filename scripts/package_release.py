#!/usr/bin/env python3
"""Package the Windows Release build as Lite and Full player ZIPs."""

import argparse
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import tempfile
import zipfile

if __package__:
    from .import_source import validate_path
    from .windows_runtime import PLAYER_BINARIES, read_pe_imports
else:
    from import_source import validate_path
    from windows_runtime import PLAYER_BINARIES, read_pe_imports

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "build/release-packages"
LITE_TEMPLATE = ROOT / "assets/release/rr95datablank.zip"
RELEASE_BUILDS = {"x86": ("build/release", "win32"), "x64": ("build/x64/release", "win64")}
SDL_TRIPLETS = {"x86": "i686-w64-mingw32", "x64": "x86_64-w64-mingw32"}


def release_build(arch):
    build = ROOT / RELEASE_BUILDS[arch][0]
    try:
        text = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    except FileNotFoundError as error:
        raise RuntimeError(f"No {arch} Release build at {build}; build rr95 first") from error
    cache = dict(re.findall(r"^([A-Z][A-Z0-9_]*):[A-Z]+=(.*)$", text, re.MULTILINE))
    if cache.get("RR95_ARCH") != arch or cache.get("CMAKE_BUILD_TYPE") != "Release":
        raise RuntimeError(f"Expected a {arch} Release build at {build}")
    return build, cache


def build_version(arch="x86"):
    _, cache = release_build(arch)
    version = cache.get("CMAKE_PROJECT_VERSION", "")
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise RuntimeError("No release version in the CMake cache; build rr95 first")
    return version


def sdl_license(sdl_dir, arch):
    for folder in (sdl_dir, *sdl_dir.parents):
        for root in (folder, folder / SDL_TRIPLETS[arch]):
            license = root / "share/licenses/SDL3/LICENSE.txt"
            if license.is_file():
                return license
    raise RuntimeError(f"No share/licenses/SDL3/LICENSE.txt above SDL3_DIR {sdl_dir}")


def common_files(arch="x86"):
    build, cache = release_build(arch)
    sdl_dir, mingw_root, objdump = (Path(cache.get(key, "")) for key in ("SDL3_DIR", "RR95_MINGW_ROOT", "CMAKE_OBJDUMP"))
    if not all(path.is_absolute() for path in (sdl_dir, mingw_root, objdump)):
        raise RuntimeError(f"Missing toolchain or SDL3 paths in {build / 'CMakeCache.txt'}")
    mingw = mingw_root / "licenses"
    files = {name: build / "bin" / name for name in PLAYER_BINARIES}
    for path in files.values():
        read_pe_imports(path, objdump, arch)
    files.update({
        "README.txt": ROOT / "assets/release/README.txt",
        "LICENSE": ROOT / "LICENSE",
        "licenses/SDL3.txt": sdl_license(sdl_dir, arch),
        "licenses/IJG.txt": ROOT / "src/game/jpeg/README",
        "licenses/dr_mp3-LICENSE.txt": ROOT / "third_party/dr_mp3/LICENSE.txt",
        "licenses/dr_mp3-NOTICE.txt": ROOT / "third_party/dr_mp3/NOTICE.txt",
        "licenses/MinGW-w64-runtime.txt": mingw / "mingw-w64/COPYING.MinGW-w64-runtime.txt",
        "licenses/GCC-GPL3.txt": mingw / "gcc/COPYING3",
        "licenses/GCC-runtime-exception.txt": mingw / "gcc/COPYING.RUNTIME",
    })
    if arch == "x64":
        files["licenses/winpthreads.txt"] = mingw / "winpthreads/COPYING"
    for path in data_files():
        files[path.removeprefix("assets/")] = ROOT / path
    return files


def data_files():
    if (ROOT / ".git").exists():
        tracked = subprocess.check_output(["git", "ls-files", "-z", "--", "assets/rr95data/"], cwd=ROOT)
        names = tracked.decode("utf-8").rstrip("\0").split("\0") if tracked else []
    else:
        data = ROOT / "assets/rr95data"
        names = sorted(path.relative_to(ROOT).as_posix() for path in data.rglob("*") if path.is_file())
    names = [name for name in names if name != "assets/rr95data/FONTS/windows-fonts.bin"]
    if not names:
        raise RuntimeError("No files in assets/rr95data")
    return names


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


def write_packages(version, common, data_zip, output, *, arch="x86"):
    output.mkdir(parents=True, exist_ok=True)
    platform = RELEASE_BUILDS[arch][1]
    with tempfile.TemporaryDirectory(dir=output) as staging:
        lite = Path(staging) / f"rr95-{version}-{platform}-lite.zip"
        packages = [lite]
        with zipfile.ZipFile(lite, "w", zipfile.ZIP_DEFLATED) as package:
            for name, path in common.items():
                package.write(path, name)
        if data_zip is not None:
            full = Path(staging) / f"rr95-{version}-{platform}-full.zip"
            with zipfile.ZipFile(data_zip) as data:
                extras = additional_files(data, common)
                shutil.copyfile(lite, full)
                with zipfile.ZipFile(full, "a", zipfile.ZIP_DEFLATED) as package:
                    for name, member in extras.items():
                        with data.open(member) as source, package.open(name, "w") as target:
                            shutil.copyfileobj(source, target, 1024 * 1024)
            packages.append(full)
        add_lite_placeholders(lite)
        for path in packages:
            with zipfile.ZipFile(path) as package:
                bad = package.testzip()
                if bad is not None:
                    raise ValueError(f"Failed ZIP integrity check: {path.name}: {bad}")
        return tuple(path.replace(output / path.name) for path in packages)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_zip", type=Path, nargs="?", help="ZIP containing the optional rr95data/ files; omit for Lite only")
    parser.add_argument("--arch", choices=RELEASE_BUILDS, default="x86", help="Release build to package (default: x86)")
    parser.add_argument("--output", type=Path, default=OUTPUT)
    args = parser.parse_args()
    try:
        packages = write_packages(build_version(args.arch), common_files(args.arch), args.data_zip, args.output, arch=args.arch)
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError, zipfile.BadZipFile) as error:
        parser.exit(1, f"{error}\n")
    for path in packages:
        print(f"{path.name}: {path.stat().st_size:,} bytes")


if __name__ == "__main__":
    main()

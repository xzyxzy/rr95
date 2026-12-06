#!/usr/bin/env python3
"""Download pinned portable build tools into .tools without changing system PATH."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / ".tools"
PACKAGES = {
    "mingw": (
        "https://github.com/niXman/mingw-builds-binaries/releases/download/16.2.0-rt_v14-rev1/i686-16.2.0-release-win32-dwarf-msvcrt-rt_v14-rev1.7z",
        "067d23294bcc8a16624e9f7a9eb7f7d8ceb16a248aa7b9f0bfd928fb5a3cd6b4",
    ),
    "mingw64": (
        "https://github.com/niXman/mingw-builds-binaries/releases/download/16.2.0-rt_v14-rev1/x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1.7z",
        "26788998d615856a915e1eeacb0854fce87bc608fa9a0c16f96bcbfdcf3415c0",
    ),
    "cmake": (
        "https://github.com/Kitware/CMake/releases/download/v4.5.0/cmake-4.5.0-windows-x86_64.zip",
        "301b1728317ccd84e984b02e366a8293735bc5ac618757d3d8f58b578f062411",
    ),
    "ninja": (
        "https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip",
        "07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65",
    ),
    "sdl3": (
        "https://github.com/libsdl-org/SDL/releases/download/release-3.4.20/SDL3-devel-3.4.20-mingw.zip",
        "5d321d3d2d499cfabad3023921e4b56bbec03558060f4e195ce626d200126442",
    ),
}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def find_bsdtar():
    if bsdtar := shutil.which("bsdtar"):
        return bsdtar
    windows_tar = Path(os.environ.get("SystemRoot", "C:/Windows")) / "System32/tar.exe"
    return str(windows_tar) if windows_tar.is_file() else None


def acquire(item):
    name, (url, expected) = item
    downloads = TOOLS / "downloads"
    downloads.mkdir(parents=True, exist_ok=True)
    archive = downloads / url.rsplit("/", 1)[1]
    if not archive.exists() or digest(archive) != expected:
        part = archive.with_name(archive.name + ".part")
        print(f"Downloading {name}", flush=True)
        subprocess.run(["curl", "--fail", "--location", "--retry", "3",
                        "--output", str(part), url], check=True)
        if digest(part) != expected:
            raise RuntimeError(f"SHA-256 mismatch for {name}; not extracting")
        part.replace(archive)
    else:
        print(f"Verified cached {name}", flush=True)

    destination = TOOLS / name
    marker = destination / ".package-sha256"
    if marker.is_file() and marker.read_text().strip() == expected:
        return
    if destination.exists() and any(destination.iterdir()):
        raise RuntimeError(f"{destination} is nonempty without a matching package marker")
    destination.mkdir(parents=True, exist_ok=True)
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as package:
            for member in package.infolist():
                path = PurePosixPath(member.filename)
                if path.is_absolute() or ".." in path.parts or ":" in member.filename:
                    raise RuntimeError(f"unsafe archive path: {member.filename}")
            package.extractall(destination)
    else:
        seven_zip = shutil.which("7z") or "C:/Program Files/7-Zip/7z.exe"
        if Path(seven_zip).is_file():
            command = [seven_zip, "x", "-y", str(archive), f"-o{destination}"]
        elif bsdtar := find_bsdtar():
            command = [bsdtar, "-xf", str(archive), "-C", str(destination)]
        else:
            raise RuntimeError("7-Zip or bsdtar is needed to extract MinGW; set it on PATH")
        subprocess.run(command, check=True)
    marker.write_text(expected + "\n", encoding="utf-8")
    print(f"Installed project-local {name}", flush=True)


def unique_match(root, pattern):
    matches = list(root.glob(pattern))
    if len(matches) != 1:
        raise RuntimeError(f"expected one {pattern} under {root}, found {matches}")
    return matches[0].resolve()


def main():
    if os.name != "nt":
        raise SystemExit("This setup script downloads Windows host tools.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=["x86", "x64", "all"], default="x86",
                        help="Toolchains to install (default: x86)")
    args = parser.parse_args()
    architectures = ["x86", "x64"] if args.arch == "all" else [args.arch]
    compilers = {"x86": "mingw", "x64": "mingw64"}
    packages = [*(compilers[arch] for arch in architectures), "cmake", "ninja", "sdl3"]
    with ThreadPoolExecutor(max_workers=4) as executor:
        list(executor.map(acquire, ((name, PACKAGES[name]) for name in packages)))
    paths_file = TOOLS / "paths.json"
    paths = json.loads(paths_file.read_text(encoding="utf-8")) if paths_file.is_file() else {}
    paths.update({
        "cmake": str(unique_match(TOOLS / "cmake", "*/bin/cmake.exe")),
        "ninja": str(unique_match(TOOLS / "ninja", "ninja.exe")),
    })
    for arch in architectures:
        compiler_key = "mingw_root" if arch == "x86" else "mingw64_root"
        sdl_key = "sdl3_dir" if arch == "x86" else "sdl3_x64_dir"
        triplet = "i686" if arch == "x86" else "x86_64"
        paths[compiler_key] = str(unique_match(TOOLS / compilers[arch], "**/bin/gcc.exe").parent.parent)
        paths[sdl_key] = str(unique_match(TOOLS / "sdl3", f"**/{triplet}-w64-mingw32/lib/cmake/SDL3"))
    paths_file.write_text(json.dumps(paths, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(paths, indent=2), flush=True)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Download pinned portable build tools into .tools without changing system PATH."""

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
        if not Path(seven_zip).is_file():
            raise RuntimeError("7-Zip is needed to extract MinGW; set it on PATH")
        subprocess.run([seven_zip, "x", "-y", str(archive), f"-o{destination}"], check=True)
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
    with ThreadPoolExecutor(max_workers=4) as executor:
        list(executor.map(acquire, PACKAGES.items()))
    paths = {
        "mingw_root": str(unique_match(TOOLS / "mingw", "**/bin/gcc.exe").parent.parent),
        "cmake": str(unique_match(TOOLS / "cmake", "*/bin/cmake.exe")),
        "ninja": str(unique_match(TOOLS / "ninja", "ninja.exe")),
        "sdl3_dir": str(unique_match(TOOLS / "sdl3", "**/i686-w64-mingw32/lib/cmake/SDL3")),
    }
    (TOOLS / "paths.json").write_text(json.dumps(paths, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(paths, indent=2), flush=True)


if __name__ == "__main__":
    main()

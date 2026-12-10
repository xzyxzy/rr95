#!/usr/bin/env python3
"""Configure, build and test rr95 with separate Windows x86 and x64 outputs."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", choices=["Debug", "Release"], default="Debug")
    parser.add_argument("--arch", choices=["x86", "x64"], default="x86",
                        help="Target architecture (default: x86; install tools with setup_tools.py --arch x64)")
    parser.add_argument("--target", nargs="+", help="Build an explicit CMake target")
    parser.add_argument("--keep-going", action="store_true", help="Collect all Ninja build failures")
    parser.add_argument("--clean-first", action="store_true", help="Clean build outputs before compiling")
    args = parser.parse_args()
    paths_file = ROOT / ".tools/paths.json"
    paths = json.loads(paths_file.read_text(encoding="utf-8")) if paths_file.is_file() else {}
    if args.arch == "x86":
        if not paths.get("mingw_root") or not paths.get("sdl3_dir"):
            parser.error("run python scripts/setup_tools.py first")
        mingw_root = paths["mingw_root"]
        sdl3_dir = paths["sdl3_dir"]
        toolchain = ROOT / "cmake/toolchains/mingw-i686.cmake"
        build = ROOT / "build" / args.config.lower()
    else:
        mingw_root = os.environ.get("RR95_MINGW64_ROOT") or paths.get("mingw64_root")
        sdl3_dir = os.environ.get("SDL3_DIR") or paths.get("sdl3_x64_dir")
        if not mingw_root or not sdl3_dir:
            parser.error("run python scripts/setup_tools.py --arch x64 first, "
                         "or set RR95_MINGW64_ROOT and SDL3_DIR environment variables")
        toolchain = ROOT / "cmake/toolchains/mingw-x86_64.cmake"
        build = ROOT / "build" / "x64" / args.config.lower()
    cmake = paths.get("cmake") or shutil.which("cmake")
    ninja = paths.get("ninja") or shutil.which("ninja")
    if not cmake or not ninja:
        parser.error("CMake and Ninja must be on PATH or configured in .tools/paths.json")
    environment = os.environ.copy()
    environment["PATH"] = str(Path(mingw_root) / "bin") + os.pathsep + environment.get("PATH", "")
    command = [cmake, "-S", str(ROOT), "-B", str(build), "-G", "Ninja",
               f"-DCMAKE_BUILD_TYPE={args.config}",
               f"-DRR95_ARCH={args.arch}",
               f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
               f"-DRR95_MINGW_ROOT={mingw_root}",
               f"-DCMAKE_MAKE_PROGRAM={ninja}",
               f"-DPython3_EXECUTABLE={sys.executable}",
               f"-DSDL3_DIR={sdl3_dir}"]
    subprocess.run(command, cwd=ROOT, env=environment, check=True)
    command = [cmake, "--build", str(build)]
    if args.clean_first:
        command.append("--clean-first")
    if args.target:
        command += ["--target", *args.target]
    if args.keep_going:
        command += ["--", "-k", "0"]
    subprocess.run(command, cwd=ROOT, env=environment, check=True)
    if not args.target:
        ctest = Path(cmake).with_name("ctest.exe")
        subprocess.run([str(ctest), "--test-dir", str(build), "--output-on-failure"],
                       cwd=ROOT, env=environment, check=True)


if __name__ == "__main__":
    main()

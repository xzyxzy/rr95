#!/usr/bin/env python3
"""Configure, build and test the i686 compiler checkpoint using project-local tools."""

import argparse
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent.parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", choices=["Debug", "Release"], default="Debug")
    parser.add_argument("--target", nargs="+", help="Build an explicit CMake target")
    parser.add_argument("--keep-going", action="store_true", help="Collect all Ninja build failures")
    parser.add_argument("--clean-first", action="store_true", help="Clean build outputs before compiling")
    args = parser.parse_args()
    paths_file = ROOT / ".tools/paths.json"
    if not paths_file.is_file():
        parser.error("run python scripts/setup_tools.py first")
    paths = json.loads(paths_file.read_text(encoding="utf-8"))
    environment = os.environ.copy()
    environment["PATH"] = str(Path(paths["mingw_root"]) / "bin") + os.pathsep + environment["PATH"]
    build = ROOT / "build" / args.config.lower()
    command = [paths["cmake"], "-S", str(ROOT), "-B", str(build), "-G", "Ninja",
               f"-DCMAKE_BUILD_TYPE={args.config}",
               f"-DCMAKE_TOOLCHAIN_FILE={ROOT / 'cmake/toolchains/mingw-i686.cmake'}",
               f"-DRR95_MINGW_ROOT={paths['mingw_root']}",
               f"-DCMAKE_MAKE_PROGRAM={paths['ninja']}",
               f"-DSDL3_DIR={paths['sdl3_dir']}"]
    subprocess.run(command, cwd=ROOT, env=environment, check=True)
    command = [paths["cmake"], "--build", str(build)]
    if args.clean_first:
        command.append("--clean-first")
    if args.target:
        command += ["--target", *args.target]
    if args.keep_going:
        command += ["--", "-k", "0"]
    subprocess.run(command, cwd=ROOT, env=environment, check=True)
    if not args.target:
        ctest = Path(paths["cmake"]).with_name("ctest.exe")
        subprocess.run([str(ctest), "--test-dir", str(build), "--output-on-failure"],
                       cwd=ROOT, env=environment, check=True)


if __name__ == "__main__":
    main()

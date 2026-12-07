#!/usr/bin/env python3
"""Audit packaged PE imports and run tests without compiler DLLs or compiler PATH."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

COMPILER_DLL = re.compile(r"^lib(?:gcc_s.*|stdc\+\+.*|winpthread.*|ssp.*)\.dll$", re.I)
SETTINGS_FILE_TESTS = {
    "rr95_draw_distance_tests.exe": "draw-distance.ini",
    "rr95_menu_help_shadow_tests.exe": "menu-help-shadow.ini",
    "rr95_options_shadow_tests.exe": "options-shadow.ini",
    "rr95_race_pause_tests.exe": "race-pause.ini",
}


def check_package(directory, objdump, executables, language_fixtures=None, mp4_fixture=None, mp4_wide_fixture=None):
    directory = Path(directory)
    binaries = sorted(path for path in directory.iterdir() if path.suffix.lower() in {".exe", ".dll"})
    if not binaries:
        raise RuntimeError("package contains no PE binaries")
    for path in binaries:
        if COMPILER_DLL.fullmatch(path.name):
            raise RuntimeError(f"compiler runtime was packaged: {path.name}")
        result = subprocess.run([str(objdump), "-p", str(path)], capture_output=True, text=True, check=True)
        imports = re.findall(r"DLL Name:\s*(\S+)", result.stdout, re.I)
        if not imports:
            raise RuntimeError(f"could not read PE imports: {path.name}")
        unwanted = [name for name in imports if COMPILER_DLL.fullmatch(name)]
        if unwanted:
            raise RuntimeError(f"{path.name} imports compiler runtimes: {unwanted}")
        print(f"{path.name}: {', '.join(imports)}", flush=True)
    with tempfile.TemporaryDirectory(prefix="rr95-package-") as temporary:
        isolated = Path(temporary)
        for binary in binaries:
            shutil.copy2(binary, isolated / binary.name)
        if language_fixtures:
            shutil.copytree(language_fixtures, isolated / "fixtures")
        if mp4_fixture:
            shutil.copy2(mp4_fixture, isolated / "mp4-fixture.mp4")
        if mp4_wide_fixture:
            shutil.copy2(mp4_wide_fixture, isolated / "mp4-sidebars.mp4")
        environment = os.environ.copy()
        windows = Path(environment.get("SystemRoot", "C:/Windows"))
        environment["PATH"] = str(windows / "System32") + os.pathsep + str(windows)
        for name in executables:
            if Path(name).name != name or not (isolated / name).is_file():
                raise RuntimeError(f"missing or invalid test executable: {name}")
            command = [str(isolated / name)]
            if name == "rr95_language_tests.exe":
                if not language_fixtures:
                    raise RuntimeError("language test requires its resource-only DLL fixtures")
                command += [str(isolated / "language-data"), str(isolated / "fixtures")]
            elif name == "rr95_mp4_tests.exe":
                if not mp4_fixture:
                    raise RuntimeError("MP4 test requires its synthetic fixture")
                command += [str(isolated / "mp4-fixture.mp4"), str(isolated)]
            elif name == "rr95_jessie_audio_tests.exe":
                command += [str(isolated / "jessie-audio")]
            elif name == "rr95_ps1_engine_tests.exe":
                command += [str(isolated / "engine-data")]
            elif name == "rr95_siren_3do_tests.exe":
                command += [str(isolated / "siren-data")]
            elif name == "rr95_anniversary_video_tests.exe":
                command += [str(isolated / "anniversary-data")]
            elif name in SETTINGS_FILE_TESTS:
                command += [str(isolated / SETTINGS_FILE_TESTS[name])]
            elif name == "rr95_mci_shim_test.exe":
                if not mp4_fixture or not mp4_wide_fixture:
                    raise RuntimeError("MCI test requires both synthetic MP4 fixtures")
                command += [str(isolated / "mci"), str(isolated / "mp4-fixture.mp4"), str(isolated / "mp4-sidebars.mp4")]
            result = subprocess.run(command, cwd=isolated, env=environment,
                                    capture_output=True, text=True, timeout=120)
            if result.returncode:
                raise RuntimeError(f"isolated {name} failed ({result.returncode}):\n{result.stdout}{result.stderr}")
            print(f"Clean-folder run: {name}: {result.stdout.strip()}", flush=True)
    print("PE imports and clean-folder runs require no MinGW runtime DLLs.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", type=Path, required=True)
    parser.add_argument("--objdump", type=Path, required=True)
    parser.add_argument("--executables", nargs="+", required=True)
    parser.add_argument("--language-fixtures", type=Path)
    parser.add_argument("--mp4-fixture", type=Path)
    parser.add_argument("--mp4-wide-fixture", type=Path)
    args = parser.parse_args()
    try:
        check_package(args.bin, args.objdump, args.executables, args.language_fixtures, args.mp4_fixture, args.mp4_wide_fixture)
    except (RuntimeError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()

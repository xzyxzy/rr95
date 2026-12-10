#!/usr/bin/env python3
"""Audit PE imports and run the game or tests without compiler DLLs or compiler PATH."""

import argparse
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts.windows_runtime import PE_FORMATS, PLAYER_BINARIES, read_pe_imports

SETTINGS_FILE_TESTS = {
    "rr95_draw_distance_tests.exe": "draw-distance.ini",
    "rr95_menu_help_shadow_tests.exe": "menu-help-shadow.ini",
    "rr95_options_shadow_tests.exe": "options-shadow.ini",
    "rr95_race_pause_tests.exe": "race-pause.ini",
}
SEM_FAILCRITICALERRORS = 0x0001
SEM_NOGPFAULTERRORBOX = 0x0002
SEM_NOOPENFILEERRORBOX = 0x8000


def quiet_error_mode():
    if os.name == "nt":
        kernel32 = ctypes.WinDLL("kernel32")
        kernel32.SetErrorMode(kernel32.GetErrorMode() | SEM_FAILCRITICALERRORS
                              | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX)


def exit_status(code):
    return f"{code:#010x}" if code >= 0x80000000 else str(code)


def report_imports(binaries, objdump, arch=None):
    if not binaries:
        raise RuntimeError("package contains no PE binaries")
    for path in binaries:
        imports = read_pe_imports(path, objdump, arch)
        print(f"{path.name}: {', '.join(imports)}", flush=True)


def system_only_environment():
    environment = os.environ.copy()
    windows = Path(environment.get("SystemRoot", "C:/Windows"))
    environment["PATH"] = os.pathsep.join((str(windows / "System32"), str(windows)))
    return environment


def check_player(directory, objdump, arch):
    binaries = [directory / name for name in PLAYER_BINARIES]
    report_imports(binaries, objdump, arch)
    with tempfile.TemporaryDirectory(prefix="rr95-player-") as temporary:
        isolated = Path(temporary)
        for binary in binaries:
            shutil.copy2(binary, isolated / binary.name)
        command = [str(isolated / "rr95.exe"), "--help"]
        result = subprocess.run(command, cwd=isolated, env=system_only_environment(),
                                capture_output=True, text=True, timeout=30)
        output = result.stdout + result.stderr
        if result.returncode or "usage: rr95 " not in output:
            raise RuntimeError(f"Clean-folder rr95.exe --help failed ({exit_status(result.returncode)}):\n{output}")
    print(f"{arch} player starts in a clean folder without compiler runtime DLLs.")


def check_package(directory, objdump, executables, language_fixtures=None, mp4_fixture=None, mp4_wide_fixture=None, arch=None):
    directory = Path(directory)
    binaries = sorted(path for path in directory.iterdir() if path.suffix.lower() in {".exe", ".dll"})
    report_imports(binaries, objdump, arch)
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
        environment = system_only_environment()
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
                raise RuntimeError(f"isolated {name} failed ({exit_status(result.returncode)}):\n{result.stdout}{result.stderr}")
            print(f"Clean-folder run: {name}: {result.stdout.strip()}", flush=True)
    print("PE imports and clean-folder runs require no MinGW runtime DLLs.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", type=Path, required=True)
    parser.add_argument("--objdump", type=Path, required=True)
    parser.add_argument("--arch", choices=PE_FORMATS, help="Require these PE machine types")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--executables", nargs="+")
    mode.add_argument("--player", action="store_true", help="Check only rr95.exe and SDL3.dll")
    parser.add_argument("--language-fixtures", type=Path)
    parser.add_argument("--mp4-fixture", type=Path)
    parser.add_argument("--mp4-wide-fixture", type=Path)
    args = parser.parse_args()
    if args.player and args.arch is None:
        parser.error("--player requires --arch")
    quiet_error_mode()
    try:
        if args.player:
            check_player(args.bin, args.objdump, args.arch)
        else:
            check_package(args.bin, args.objdump, args.executables, args.language_fixtures,
                          args.mp4_fixture, args.mp4_wide_fixture, args.arch)
    except (RuntimeError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()

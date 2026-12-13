#!/usr/bin/env python3
"""Check that rr95.exe takes windows, input, presentation and settings from the shim.

Every Win32 import left in the executable must be on an explicit list: kernel
services, the C runtime, sockets, and isolated helpers for resources, regions,
offscreen GDI text and RIFF or codec queries. Window, message, DirectX, registry,
joystick, MIDI, MCI and file dialog entry points must all resolve to the shim.
"""

import argparse
from pathlib import Path
import re
import subprocess

ANY = None
UCRT_API_SET = re.compile(r"API-MS-WIN-CRT-[A-Z]+-L1-1-0\.DLL")
ALLOWED = {
    "KERNEL32.DLL": ANY,
    "MSVCRT.DLL": ANY,
    "UCRTBASE.DLL": ANY,
    "SDL3.DLL": ANY,
    "WS2_32.DLL": ANY,
    "IPHLPAPI.DLL": {"GetAdaptersAddresses", "GetBestInterface"},
    "USER32.DLL": {
        "DrawTextA", "DrawTextExA", "LoadStringA", "LoadStringW", "LoadIconA", "LoadCursorA", "OffsetRect",
        "SetRect", "IntersectRect", "IsRectEmpty", "PtInRect", "ToAscii", "MessageBeep",
        "RegisterWindowMessageA", "GetKeyboardLayoutNameA", "SystemParametersInfoW", "FillRect", "EqualRect", "FrameRect",
    },
    "GDI32.DLL": {
        "AddFontResourceExA", "RemoveFontResourceExA", "CreateFontA", "CreateRectRgn",
        "CreateRectRgnIndirect", "CombineRgn", "SetRectRgn", "GetRgnBox", "GetRegionData",
        "DeleteObject", "GetStockObject", "SelectObject", "SetBkMode", "SetTextColor", "TextOutA",
        "GetTextExtentPoint32A", "CreateDIBSection", "CreateCompatibleDC", "DeleteDC", "GdiFlush",
        "SetDIBColorTable", "CreatePen", "LineTo", "MoveToEx", "SetBkColor",
        "CreateFontIndirectA", "GetBkMode", "GetCurrentObject", "GetObjectA", "GetTextAlign", "GetTextColor",
        "IntersectClipRect", "PatBlt", "RestoreDC", "SaveDC", "SetTextAlign", "CreateSolidBrush",
        "Ellipse", "RoundRect", "Rectangle", "Polygon", "GdiAlphaBlend",
        "SetMapMode", "SetWindowExtEx", "SetViewportExtEx", "LPtoDP",  # Align the offscreen race HUD and prompt layers.
    },
    "WINMM.DLL": {
        "mmioAdvance", "mmioAscend", "mmioClose", "mmioDescend", "mmioGetInfo", "mmioOpenA",
        "mmioRead", "mmioSeek", "mmioSetInfo", "timeSetEvent", "timeKillEvent",
    },
    "MSACM32.DLL": {"acmMetrics"},
    "COMCTL32.DLL": {"InitCommonControls"},
    "SHELL32.DLL": {"SHGetFolderPathW"},  # Locate the user's Documents folder.
    "OLE32.DLL": {"CoInitializeEx", "CoUninitialize", "CoIncrementMTAUsage", "CoDecrementMTAUsage", "PropVariantClear"},
}
FORBIDDEN_DLLS = {"DDRAW.DLL", "DSOUND.DLL", "ADVAPI32.DLL", "COMDLG32.DLL", "AWEMAN32.DLL",
                  "TAPI32.DLL", "DINPUT.DLL"}
# With RR95_PORTABLE_GDI every drawing call comes from the portable layer, so GDI32 is not imported at all.
PORTABLE_DRAWING = {"DrawTextA", "DrawTextExA", "FillRect", "FrameRect", "OffsetRect", "SetRect", "IntersectRect",
                    "IsRectEmpty", "PtInRect", "EqualRect"}


def read_imports(objdump, exe):
    output = subprocess.run([str(objdump), "-p", str(exe)], capture_output=True, text=True, check=True).stdout
    imports = {}
    current = None
    for line in output.splitlines():
        match = re.match(r"\s*DLL Name:\s*(\S+)", line)
        if match:
            current = match.group(1).upper()
            imports.setdefault(current, set())
            continue
        match = re.match(r"\s+[0-9a-f]{8}\s+(?:<none>|[0-9a-f]+)\s+[0-9a-f]+\s+(\S+)\s*$", line, re.I)
        if current and match:
            imports[current].add(match.group(1))
        elif not line.strip():
            current = None
    return imports


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--objdump", type=Path, required=True)
    parser.add_argument("--portable-gdi", action="store_true")
    args = parser.parse_args()
    if args.portable_gdi:
        FORBIDDEN_DLLS.add("GDI32.DLL")
        ALLOWED["USER32.DLL"] = ALLOWED["USER32.DLL"] - PORTABLE_DRAWING
    imports = read_imports(args.objdump, args.exe)
    if not imports:
        parser.exit(1, "no imports read\n")
    problems = []
    for dll, names in sorted(imports.items()):
        if dll in FORBIDDEN_DLLS:
            problems.append(f"{dll} must come from the shim: {sorted(names)}")
            continue
        if dll not in ALLOWED and not UCRT_API_SET.fullmatch(dll):
            problems.append(f"unexpected DLL {dll}: {sorted(names)}")
            continue
        allowed = ALLOWED.get(dll)
        if allowed is not ANY:
            extra = sorted(names - allowed)
            if extra:
                problems.append(f"{dll} imports outside the helper list: {extra}")
        print(f"{dll}: {len(names)} imports", flush=True)
    if problems:
        parser.exit(1, "\n".join(problems) + "\n")
    print("rr95.exe takes windows, messages, DirectX, registry and media calls from the shim.")


if __name__ == "__main__":
    main()

"""Inspect the PE architecture and imports of Windows build outputs."""

import re
import subprocess

PE_FORMATS = {"x86": "pei-i386", "x64": "pei-x86-64"}
PLAYER_BINARIES = ("rr95.exe", "SDL3.dll")
COMPILER_DLL = re.compile(r"^lib(?:gcc_s.*|stdc\+\+.*|winpthread.*|ssp.*)\.dll$", re.I)


def read_pe_imports(path, objdump, arch=None):
    if not path.is_file():
        raise FileNotFoundError(f"Missing runtime binary: {path}")
    if COMPILER_DLL.fullmatch(path.name):
        raise RuntimeError(f"compiler runtime was packaged: {path.name}")
    result = subprocess.run([str(objdump), "-f", "-p", str(path)], capture_output=True, text=True,
                            errors="replace", timeout=30)
    if result.returncode:
        raise RuntimeError(f"Could not inspect {path.name}: {result.stderr.strip()}")
    if arch is not None:
        match = re.search(r":\s+file format (\S+)[ \t]*$", result.stdout, re.M)
        found = match[1] if match else "unknown format"
        if found != PE_FORMATS[arch]:
            raise RuntimeError(f"{path.name}: expected {PE_FORMATS[arch]} for {arch}, got {found}")
    imports = re.findall(r"DLL Name:\s*(\S+)", result.stdout, re.I)
    if not imports:
        raise RuntimeError(f"could not read PE imports: {path.name}")
    unwanted = [name for name in imports if COMPILER_DLL.fullmatch(name)]
    if unwanted:
        raise RuntimeError(f"{path.name} imports compiler runtimes: {unwanted}")
    return imports

#!/usr/bin/env python3
"""Cut the game functions each behavior test compiles out of src/game, and list the JPEG units.

tests/game_functions.txt names, per test group, the src/game functions the group compiles. For each file that
defines one of them this writes a copy for one architecture: _WIN64 blocks are resolved first, so the copy is
what that architecture compiles, then every other function definition is blanked. Blanking keeps every line,
so a copy keeps its src/game line numbers.
"""

import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
TOKEN = re.compile(r"[A-Za-z_]\w*|[^\s]", re.ASCII)
WIN64 = re.compile(r"#[ \t]*(?:if[ \t]+(!?)[ \t]*defined[ \t]*(?:\([ \t]*_WIN64[ \t]*\)|[ \t]+_WIN64)"
                   r"|(ifn?def)[ \t]+_WIN64)[ \t]*\r?$")
CONDITIONAL = re.compile(r"#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b")
JPEG_HEADERS = {"jinclude.h", "jpeglib.h", "jpegint.h"}


class PreparationFailure(RuntimeError):
    pass


def blank(text):
    return "".join(char if char in "\r\n" else " " for char in text)


def mask_non_code(text, keep_includes=False, keep_defines=False, keep_pack=False, directives=None):
    masked = list(text)
    index = 0
    line_start = True
    while index < len(text):
        start = index
        if line_start and text[index] in " \t\r":
            index += 1
            continue
        if line_start and text[index] == "#":
            if directives is not None:
                directives.append(start)
            if keep_defines and re.match(r"#\s*define\b", text[index:]):
                index += 1
                line_start = False
                continue
            while True:
                end = text.find("\n", index)
                if end < 0:
                    index = len(text)
                    break
                continued = text[index:end].rstrip("\r").endswith("\\")
                index = end + 1
                if not continued:
                    break
            directive = text[start:index]
            if not ((keep_includes and re.match(r"#\s*include\b", directive))
                    or (keep_pack and re.match(r"#\s*pragma[ \t]+pack\b", directive))):
                masked[start:index] = blank(directive)
            line_start = True
            continue
        if text.startswith("//", index):
            while True:
                end = text.find("\n", index)
                if end < 0:
                    index = len(text)
                    break
                continued = text[index:end].rstrip("\r").endswith("\\")
                index = end + 1
                if not continued:
                    break
        elif text.startswith("/*", index):
            end = text.find("*/", index + 2)
            if end < 0:
                raise PreparationFailure("unterminated source comment")
            index = end + 2
        elif text[index] in "\"'":
            quote = text[index]
            index += 1
            while index < len(text):
                if text[index] == "\\":
                    index += 2
                elif text[index] == quote:
                    index += 1
                    break
                else:
                    index += 1
            else:
                raise PreparationFailure("unterminated source literal")
        else:
            line_start = text[index] == "\n"
            index += 1
            continue
        masked[start:index] = blank(text[start:index])
        line_start = index > 0 and text[index - 1] == "\n"
    return "".join(masked)


def matching(tokens, index, opening, closing):
    depth = 0
    for cursor in range(index, len(tokens)):
        token = tokens[cursor].group()
        if token == opening:
            depth += 1
        elif token == closing:
            depth -= 1
            if not depth:
                return cursor
    raise PreparationFailure(f"unbalanced {opening}{closing} in source")


def definitions(text, names=None):
    code = mask_non_code(text)
    tokens = list(TOKEN.finditer(code))
    found = []
    depth = 0
    boundary = 0
    index = 0
    while index < len(tokens):
        token = tokens[index].group()
        if depth == 0 and (names is None or token in names) and index + 1 < len(tokens) and tokens[index + 1].group() == "(":
            parameters_end = matching(tokens, index + 1, "(", ")")
            body = parameters_end + 1
            if body < len(tokens) and tokens[body].group() in {"__attribute__", "__declspec"}:
                if body + 1 >= len(tokens) or tokens[body + 1].group() != "(":
                    raise PreparationFailure(f"unsupported attribute after {token}")
                body = matching(tokens, body + 1, "(", ")") + 1
            if body < len(tokens) and tokens[body].group() == "{":
                end = matching(tokens, body, "{", "}")
                start = boundary
                while start < tokens[index].start() and code[start].isspace():
                    start += 1
                signature = code[start:tokens[body].start()]
                if not signature.strip() or "=" in signature or ";" in signature:
                    raise PreparationFailure(f"unsupported definition of {token}")
                found.append({"name": token, "start": start, "body": tokens[body].start(),
                              "end": tokens[end].end()})
                boundary = tokens[end].end()
                index = end + 1
                continue
        if token == "{":
            depth += 1
        elif token == "}":
            depth -= 1
            if depth < 0:
                raise PreparationFailure("unbalanced source braces")
            if depth == 0:
                boundary = tokens[index].end()
        elif token == ";" and depth == 0:
            boundary = tokens[index].end()
        index += 1
    if depth:
        raise PreparationFailure("unbalanced source braces")
    return found


def resolve_win64(text, x64):
    """Blank the _WIN64 conditionals and every line the architecture does not compile; keep every line."""
    starts = []
    mask_non_code(text, directives=starts)
    starts = set(starts)
    stack, result, offset = [], [], 0
    for line in text.splitlines(keepends=True):
        live = all(state for kind, state in stack if kind == "win64")
        directive = line[line.index("#"):] if offset + len(line) - len(line.lstrip(" \t\r")) in starts else ""
        win64, conditional = WIN64.match(directive), CONDITIONAL.match(directive)
        offset += len(line)
        if win64:
            stack.append(["win64", x64 != (win64.group(1) == "!" or win64.group(2) == "ifndef")])
            result.append(blank(line))
            continue
        if conditional and conditional.group(1) in {"if", "ifdef", "ifndef"}:
            stack.append(["other", True])
        elif conditional:
            if not stack:
                raise PreparationFailure("unbalanced preprocessor conditionals")
            if stack[-1][0] == "win64":
                if conditional.group(1) == "elif":
                    raise PreparationFailure("#elif inside a _WIN64 block is not supported")
                if conditional.group(1) == "else":
                    stack[-1][1] = not stack[-1][1]
                else:
                    stack.pop()
                result.append(blank(line))
                continue
            if conditional.group(1) == "endif":
                stack.pop()
        result.append(line if live else blank(line))
    if stack:
        raise PreparationFailure("unterminated preprocessor conditional")
    return "".join(result)


def manifest_sources(root):
    text = (root / "cmake/game_sources.cmake").read_text(encoding="utf-8")
    sources = {}
    for language, variable in (("C", "RR95_GAME_C_SOURCES"), ("CXX", "RR95_GAME_CXX_SOURCES")):
        blocks = re.findall(rf"set\({variable}\s+(.*?)\)", text, re.S)
        if len(blocks) != 1:
            raise PreparationFailure(f"missing or duplicate {variable}")
        entries = re.findall(r'"\$\{RR95_GAME_DIR\}/([^"\n]+)"', blocks[0])
        remainder = re.sub(r'"\$\{RR95_GAME_DIR\}/[^"\n]+"', "", blocks[0])
        if remainder.strip():
            raise PreparationFailure(f"unsupported source manifest syntax in {variable}")
        for name in entries:
            path = Path(name)
            if path.is_absolute() or ".." in path.parts or "\\" in name or ":" in name:
                raise PreparationFailure(f"unsafe manifest source path: {name}")
            if name in sources:
                raise PreparationFailure(f"duplicate active source: {name}")
            sources[name] = language
    return sources


def read_groups(path):
    groups = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip():
            continue
        group, separator, names = line.partition(":")
        group, names = group.strip(), names.split()
        if (not separator or not re.fullmatch(r"[a-z][a-z_]*", group) or group in groups or not names
                or len(set(names)) != len(names) or any(not re.fullmatch(r"[A-Za-z_]\w*", name) for name in names)):
            raise PreparationFailure(f"{path.name} line {number}: expected 'group: Function Function ...'")
        groups[group] = set(names)
    if "behavior" not in groups:
        raise PreparationFailure(f"{path.name} has no behavior group")
    return groups


def write_changed(path, data):
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def quoted(path):
    return '"' + path.as_posix().replace('"', '\\"') + '"'


def prepare(root, output, arch, listing=None):
    root, output = Path(root).resolve(), Path(output).resolve()
    if output.is_relative_to(root / "src") or root.is_relative_to(output):
        raise PreparationFailure("test function copies must be outside the source tree")
    if arch not in {"x86", "x64"}:
        raise PreparationFailure("the architecture must be x86 or x64")
    groups = read_groups(Path(listing or root / "tests/game_functions.txt"))
    wanted = set().union(*groups.values())
    sources = manifest_sources(root)
    owners, jpeg_units, jpeg_library_units = {}, [], []
    copies = {group: {} for group in groups}
    for name, language in sources.items():
        original = root / "src/game" / name
        # latin-1 keeps every source byte while the scanner reads ASCII syntax.
        text = original.read_bytes().decode("latin-1")
        includes = re.findall(r'^\s*#\s*include\s+"([^"]+)"', mask_non_code(text, keep_includes=True), re.M)
        if any(Path(header).name in JPEG_HEADERS for header in includes):
            if language != "C":
                raise PreparationFailure(f"unsupported C++ JPEG compilation context: {name}")
            jpeg_units.append(name)
        if any(Path(header).name == "jinclude.h" for header in includes):
            jpeg_library_units.append(name)
        present = {definition["name"] for definition in definitions(resolve_win64(text, False))} & wanted
        for symbol in sorted(present):
            if symbol in owners:
                raise PreparationFailure(f"duplicate test function {symbol}: {owners[symbol]} and {name}")
            owners[symbol] = name
        if not present:
            continue
        view = resolve_win64(text, arch == "x64")
        found = definitions(view)
        for group, symbols in groups.items():
            if not present & symbols:
                continue
            cut = view
            for definition in reversed(found):
                if definition["name"] not in symbols:
                    start, end = definition["start"], definition["end"]
                    cut = cut[:start] + blank(cut[start:end]) + cut[end:]
            copies[group][name] = f"#line 1 {json.dumps(original.as_posix())}\n" + cut
    missing = sorted(wanted - owners.keys())
    if missing:
        raise PreparationFailure(f"missing test functions: {missing}")
    lines = ["# Generated by scripts/game_functions.py from tests/game_functions.txt."]
    for variable, names in (("RR95_JPEG_C_SOURCES", jpeg_units), ("RR95_JPEG_LIBRARY_C_SOURCES", jpeg_library_units)):
        lines.append(f"set({variable}")
        lines.extend("    " + quoted(root / "src/game" / name) for name in names)
        lines.append(")")
    for group, files in copies.items():
        lines.append("set(RR95_BEHAVIOR_C_SOURCES" if group == "behavior" else f"set(RR95_{group.upper()}_TEST_SOURCES")
        lines.extend("    " + quoted(output / group / name) for name in files)
        lines.append(")")
    for group, files in copies.items():
        for name in files:
            path, parent = output / group / name, (root / "src/game" / name).parent
            lines.append(f"set_source_files_properties({quoted(path)} PROPERTIES LANGUAGE {sources[name]} "
                         f"INCLUDE_DIRECTORIES {quoted(parent)})")
    for name in jpeg_units:
        if name in copies["behavior"]:
            lines.append(f"set_source_files_properties({quoted(output / 'behavior' / name)} PROPERTIES "
                         "COMPILE_DEFINITIONS RR95_JPEG_ABI=1)")
    for group, files in copies.items():
        for name, text in files.items():
            write_changed(output / group / name, text.encode("latin-1"))
    expected = {output / group / name for group, files in copies.items() for name in files}
    if output.is_dir():
        for path in sorted(output.rglob("*"), key=lambda path: len(path.parts), reverse=True):
            if path.is_dir() and not path.is_symlink():
                if not any(path.iterdir()):
                    path.rmdir()
            elif path not in expected and path != output / "sources.cmake":
                path.unlink()
    write_changed(output / "sources.cmake", ("\n".join(lines) + "\n").encode("utf-8"))
    return owners, copies


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--arch", required=True, choices=["x86", "x64"])
    parser.add_argument("--list", type=Path)
    args = parser.parse_args()
    try:
        owners, copies = prepare(args.root, args.output, args.arch, args.list)
    except (PreparationFailure, OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    files = len({name for group in copies.values() for name in group})
    print(f"Cut {len(owners)} test functions from {files} src/game files for {len(copies)} test groups")


if __name__ == "__main__":
    main()

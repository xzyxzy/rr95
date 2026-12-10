#!/usr/bin/env python3
"""Generate x64 compiler views with checked layout edits and redirected local includes."""

import argparse
import json
from pathlib import Path
import re

if __package__:
    from .prepare_game_sources import PreparationFailure, apply_edits, mask_non_code, unique_keys
else:
    from prepare_game_sources import PreparationFailure, apply_edits, mask_non_code, unique_keys

SUFFIXES = {".c", ".cpp", ".h", ".hpp", ".s", ".inc"}
INCLUDE = re.compile(r'(?m)^\s*#\s*include\s+"([^"\r\n]+)"')


def write_changed(path, data):
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def native_code(text):
    # Native layout edits also target record macros and packing directives.
    return mask_non_code(text, keep_includes=True, keep_defines=True, keep_pack=True)


def quoted(path):
    return '"' + path.as_posix().replace('"', '\\"') + '"'


def prepare(root, compiler_views, output, specification=None):
    root, compiler_views, output = (Path(path).resolve() for path in (root, compiler_views, output))
    if (output.is_relative_to(root / "src") or output.is_relative_to(root / "tests")
            or root.is_relative_to(output) or output == compiler_views
            or compiler_views.is_relative_to(output)):
        raise PreparationFailure("native views must be outside the input source trees")
    specification = Path(specification or root / "src/compat/x64_layouts.json").resolve()
    rules = json.loads(specification.read_text(encoding="utf-8"), object_pairs_hook=unique_keys)
    if not isinstance(rules, dict):
        raise PreparationFailure("native layout edits must be a file map")
    edits, headers = {}, {}
    for relative, rule in rules.items():
        if isinstance(rule, list):
            edits[relative], headers[relative] = rule, []
        elif isinstance(rule, dict) and set(rule) == {"headers", "edits"}:
            edits[relative], headers[relative] = rule["edits"], rule["headers"]
        else:
            raise PreparationFailure(f"invalid native layout rule: {relative}")
        if (not isinstance(headers[relative], list)
                or any(not isinstance(header, str) or not re.fullmatch(r"[A-Za-z_]\w*\.h", header)
                       or not (root / "src/compat" / header).is_file() for header in headers[relative])
                or len(set(headers[relative])) != len(headers[relative])):
            raise PreparationFailure(f"invalid native layout headers: {relative}")
    originals = {}
    for directory in (root / "src", root / "tests"):
        for path in sorted(directory.rglob("*")):
            if path.is_file() and path.suffix.lower() in SUFFIXES:
                original = path.resolve()
                if not original.is_relative_to(directory):
                    raise PreparationFailure(f"native source escapes its source tree: {path}")
                originals[original] = output / original.relative_to(root)
    for relative, changes in edits.items():
        original = (root / relative).resolve()
        if (original not in originals or not original.is_relative_to(root / "src")
                or not isinstance(changes, list) or not (changes or headers[relative])):
            raise PreparationFailure(f"invalid native layout source: {relative}")
        for change in changes:
            if (not isinstance(change, dict) or set(change) != {"old", "new", "count"}
                    or not isinstance(change["old"], str) or not isinstance(change["new"], str)
                    or not change["old"] or change["old"] == change["new"]
                    or not change["old"].isascii() or not change["new"].isascii()
                    or type(change["count"]) is not int or change["count"] < 1
                    or change["old"].count("\n") != change["new"].count("\n")
                    or change["old"].count("\r") != change["new"].count("\r")):
                raise PreparationFailure(f"invalid native layout edit: {relative}")

    def redirect(text, original):
        code = mask_non_code(text, keep_includes=True)
        replacements = []
        for match in INCLUDE.finditer(code):
            header = text[match.start(1):match.end(1)]
            candidates = [original.parent / header, root / "src/compat" / header, root / "src/game" / header]
            for candidate in candidates:
                resolved = candidate.resolve()
                destination = originals.get(resolved)
                if destination is None and candidate.is_file():
                    destination = resolved
                if destination is not None:
                    # Keep the imported source bytes, with UTF-8 include paths on Windows.
                    replacement = destination.as_posix().encode("utf-8").decode("latin-1")
                    replacements.append((match.start(1), match.end(1), replacement))
                    break
        for start, end, replacement in reversed(replacements):
            text = text[:start] + replacement + text[end:]
        return text

    def inject_headers(text, relative, original):
        prefix = "".join(f'#include "{header}"\n' for header in headers.get(relative, []))
        return redirect(prefix, original) + f"#line 1 {json.dumps(original.as_posix())}\n" + text

    planned = {}
    source_map = {}
    for original, destination in originals.items():
        relative = original.relative_to(root).as_posix()
        text = original.read_bytes().decode("latin-1")
        if relative in edits:
            text = apply_edits(text, edits[relative], "x64 layout", original, mask=native_code)
        if original.is_relative_to(root / "src/game"):
            projection = compiler_views / "views" / original.relative_to(root / "src/game")
            if projection.is_file():
                # Layout edits on a projected owner must target the final adapted text.
                text = projection.read_bytes().decode("latin-1")
                if relative in edits:
                    text = apply_edits(text, edits[relative], "x64 layout", original, mask=native_code)
                source_map[projection.resolve()] = destination
        text = redirect(text, original)
        planned[destination] = inject_headers(text, relative, original).encode("latin-1")
        source_map[original] = destination
    for directory in sorted(compiler_views.glob("test_views*")):
        if not directory.is_dir():
            continue
        for projection in sorted(directory.rglob("*")):
            if not projection.is_file() or projection.suffix.lower() not in SUFFIXES:
                continue
            relative = projection.relative_to(directory)
            original = root / "src/game" / relative
            text = projection.read_bytes().decode("latin-1")
            for change in edits.get(original.relative_to(root).as_posix(), []):
                old = change["old"]
                if "\n" in old and "\r\n" in text:
                    old = old.replace("\r\n", "\n").replace("\n", "\r\n")
                count = native_code(text).count(old)
                if count:
                    if count > change["count"]:
                        raise PreparationFailure(f"native test-view drift: {projection}")
                    text = apply_edits(text, [{**change, "count": count}], "x64 test layout", original, mask=native_code)
            text = redirect(text, original)
            destination = output / directory.name / relative
            planned[destination] = inject_headers(text, original.relative_to(root).as_posix(), original).encode("latin-1")
            source_map[projection.resolve()] = destination
    manifest = output / ".native-manifest.json"
    previous = json.loads(manifest.read_text(encoding="utf-8")) if manifest.is_file() else []
    expected = {path.relative_to(output).as_posix() for path in planned}
    # Validate the entire input and stale manifest before changing generated output.
    stale = []
    for relative in previous:
        path = (output / relative).resolve()
        if not path.is_relative_to(output) or path == output:
            raise PreparationFailure("invalid stale native-view path")
        if relative not in expected and path.is_file():
            stale.append(path)
    lines = ["# Generated x64 source map; imported source is unchanged.", "set(RR95_NATIVE_ORIGINALS"]
    ordered = sorted(source_map.items())
    lines.extend("    " + quoted(original) for original, _ in ordered)
    lines.extend([")", "set(RR95_NATIVE_VIEWS"])
    lines.extend("    " + quoted(destination) for _, destination in ordered)
    lines.extend([")", ""])
    for path, data in planned.items():
        write_changed(path, data)
    for path in stale:
        path.unlink()
    write_changed(manifest, (json.dumps(sorted(expected), indent=2) + "\n").encode("utf-8"))
    write_changed(output / "sources.cmake", "\n".join(lines).encode("utf-8"))
    return source_map


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--compiler-views", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        sources = prepare(args.root, args.compiler_views, args.output)
    except (PreparationFailure, OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Prepared {len(sources)} x64 source/header views")


if __name__ == "__main__":
    main()

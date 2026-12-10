#!/usr/bin/env python3
"""Prepare build-only, function-based overrides without editing imported source."""

import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
TOKEN = re.compile(r"[A-Za-z_]\w*|[^\s]", re.ASCII)


class PreparationFailure(RuntimeError):
    pass


def blank(text):
    return "".join(char if char in "\r\n" else " " for char in text)


def mask_non_code(text, keep_includes=False, keep_defines=False, keep_pack=False):
    masked = list(text)
    index = 0
    line_start = True
    while index < len(text):
        start = index
        if line_start and text[index] in " \t\r":
            index += 1
            continue
        if line_start and text[index] == "#":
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


def validate_adaptations(root, adaptations, functions):
    if not isinstance(adaptations, dict) or functions.keys() & adaptations.keys():
        raise PreparationFailure("invalid or overlapping function adaptations")
    for name, adaptation in adaptations.items():
        if (not isinstance(name, str) or not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", name)
                or not isinstance(adaptation, dict)):
            raise PreparationFailure("invalid adaptation function")
        if not {"headers", "edits"} <= adaptation.keys() or adaptation.keys() - {"headers", "edits", "context_edits"}:
            raise PreparationFailure(f"invalid adaptation specification for {name}")
        headers, edits = adaptation["headers"], adaptation["edits"]
        context_edits = adaptation.get("context_edits", [])
        if not isinstance(headers, list) or any(not isinstance(header, str) for header in headers):
            raise PreparationFailure(f"invalid adaptation headers for {name}")
        if len(headers) != len(set(headers)):
            raise PreparationFailure(f"duplicate adaptation headers for {name}")
        for header in headers:
            path = (root / "src/compat" / header).resolve()
            if (not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*\.h", header)
                    or not path.is_relative_to(root / "src/compat") or not path.is_file()):
                raise PreparationFailure(f"invalid adaptation header: {header}")
        if (not isinstance(edits, list) or not isinstance(context_edits, list)
                or not (headers or edits or context_edits)):
            raise PreparationFailure(f"missing adaptation edits for {name}")
        for edit in edits + context_edits:
            if not isinstance(edit, dict) or set(edit) != {"old", "new", "count"}:
                raise PreparationFailure(f"invalid adaptation edit for {name}")
            old, new, count = edit["old"], edit["new"], edit["count"]
            if (not isinstance(old, str) or not isinstance(new, str) or not old or old == new
                    or not old.isascii() or not new.isascii() or type(count) is not int or count < 1
                    or old.count("\n") != new.count("\n") or old.count("\r") != new.count("\r")):
                raise PreparationFailure(f"invalid adaptation edit for {name}")


def apply_edits(text, edits, name, original, mask=None):
    for edit in edits:
        old, new = edit["old"], edit["new"]
        if "\n" in old and "\r\n" in text:
            old = old.replace("\r\n", "\n").replace("\n", "\r\n")
            new = new.replace("\r\n", "\n").replace("\n", "\r\n")
        pattern = re.escape(old)
        if old[0].isalnum() or old[0] == "_":
            pattern = r"(?<![A-Za-z_0-9])" + pattern
        if old[-1].isalnum() or old[-1] == "_":
            pattern += r"(?![A-Za-z_0-9])"
        code = mask(text) if mask else mask_non_code(text)
        matches = [match for match in re.finditer(pattern, code)
                   if text[match.start():match.end()] == old]
        if len(matches) != edit["count"]:
            raise PreparationFailure(f"adaptation drift in {name} ({original}): "
                                     f"expected {edit['count']} occurrences of {old!r}, found {len(matches)}")
        for match in reversed(matches):
            text = text[:match.start()] + new + text[match.end():]
    return text


def mask_functions(text):
    code = mask_non_code(text)
    for definition in reversed(definitions(text)):
        start, end = definition["start"], definition["end"]
        code = code[:start] + blank(code[start:end]) + code[end:]
    return code


def adapt_source(text, found, adaptations, original):
    result = text
    headers = []
    for definition in reversed(found):
        name = definition["name"]
        adaptation = adaptations[name]
        start, end = definition["body"] + 1, definition["end"] - 1
        body = apply_edits(text[start:end], adaptation["edits"], name, original)
        result = result[:start] + body + result[end:]
        headers.extend(header for header in adaptation["headers"] if header not in headers)
    for definition in found:
        name = definition["name"]
        result = apply_edits(result, adaptations[name].get("context_edits", []),
                             name + " declaration context", original, mask_functions)
    return result, headers


def project_source(text, found, functions, original, inline_header, headers=()):
    result = text
    includes_inline = False
    for definition in reversed(found):
        start, body, end = (definition[key] for key in ("start", "body", "end"))
        if functions[definition["name"]] == "inline":
            replacement = blank(text[start:end])
            includes_inline = True
        else:
            signature = text[start:body]
            signature = re.sub(r"__declspec\s*\(\s*naked\s*\)", lambda m: blank(m.group()), signature)
            replacement = signature + ";" + blank(text[body + 1:end])
        result = result[:start] + replacement + result[end:]
    code = mask_non_code(result)
    if re.search(r"\b__asm\b|__declspec\s*\(\s*naked\s*\)", code):
        raise PreparationFailure(f"unhandled MSVC assembly remains in {original}")
    includes = ([inline_header] if includes_inline else []) + list(headers)
    prefix = "".join(f'#include "{header}"\n' for header in dict.fromkeys(includes))
    return prefix + f"#line 1 {json.dumps(original.as_posix())}\n" + result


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


def write_changed(path, data):
    data = data.encode("utf-8")
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def unique_keys(pairs):
    keys = [key for key, _ in pairs]
    duplicates = sorted({key for key in keys if keys.count(key) > 1})
    if duplicates:
        raise PreparationFailure(f"duplicate keys in the override registry: {duplicates}")
    return dict(pairs)


def prepare(root, output, specification=None):
    root = Path(root).resolve()
    output = Path(output).resolve()
    if output.is_relative_to(root / "src") or root.is_relative_to(output):
        raise PreparationFailure("compiler views must be outside the source tree")
    specification = Path(specification or root / "src/compat/overrides.json")
    spec = json.loads(specification.read_text(encoding="utf-8"), object_pairs_hook=unique_keys)
    functions = spec["functions"]
    if (not functions or any(not re.fullmatch(r"[A-Za-z_]\w*", name) for name in functions)
            or any(kind not in {"inline", "external"} for kind in functions.values())):
        raise PreparationFailure("invalid function override registry")
    inline_header = spec["inline_header"]
    if not re.fullmatch(r"[A-Za-z_]\w*\.h", inline_header):
        raise PreparationFailure("invalid inline override header")
    adaptations = spec.get("adaptations", {})
    validate_adaptations(root, adaptations, functions)
    sources = manifest_sources(root)
    owners = {}
    adaptation_owners = {}
    jpeg_units = []
    jpeg_library_units = []
    projections = {}
    test_groups = {"behavior": set(spec.get("test_functions", []))}
    for group, symbols in spec.get("test_function_groups", {}).items():
        if (not re.fullmatch(r"[a-z][a-z_]*", group) or group in test_groups or not symbols
                or any(not re.fullmatch(r"[A-Za-z_]\w*", symbol) for symbol in symbols)):
            raise PreparationFailure("invalid behavior-test group")
        test_groups[group] = set(symbols)
    test_functions = set().union(*test_groups.values())
    test_owners = {}
    grouped_projections = {group: {} for group in test_groups}
    test_projections = grouped_projections["behavior"]
    for name in sources:
        original = root / "src/game" / name
        # latin-1 preserves every source byte while the scanner operates on ASCII syntax.
        text = original.read_bytes().decode("latin-1")
        includes = re.findall(r'^\s*#\s*include\s+"([^"]+)"', mask_non_code(text, keep_includes=True), re.M)
        if any(Path(header).name in {"jinclude.h", "jpeglib.h", "jpegint.h"} for header in includes):
            if sources[name] != "C":
                raise PreparationFailure(f"unsupported C++ JPEG compilation context: {name}")
            jpeg_units.append(name)
        if any(Path(header).name == "jinclude.h" for header in includes):
            jpeg_library_units.append(name)
        found = definitions(text, functions)
        for definition in found:
            symbol = definition["name"]
            if symbol in owners:
                raise PreparationFailure(f"duplicate override definition {symbol}: {owners[symbol]} and {name}")
            owners[symbol] = name
        adapted = definitions(text, adaptations) if adaptations else []
        headers = []
        for definition in adapted:
            symbol = definition["name"]
            if symbol in adaptation_owners:
                raise PreparationFailure(f"duplicate adaptation definition {symbol}")
            adaptation_owners[symbol] = name
        if adapted:
            view_text, headers = adapt_source(text, adapted, adaptations, original)
            found = definitions(view_text, functions)
        else:
            view_text = text
        if found or adapted:
            projections[name] = project_source(view_text, found, functions, original, inline_header, headers)
        elif re.search(r"\b__asm\b|__declspec\s*\(\s*naked\s*\)", mask_non_code(text)):
            raise PreparationFailure(f"unhandled MSVC assembly in active source {name}")
        if test_functions:
            selected = definitions(text, test_functions)
            for definition in selected:
                symbol = definition["name"]
                if symbol in test_owners:
                    raise PreparationFailure(f"duplicate behavior-test function {symbol}")
                test_owners[symbol] = name
            for group, symbols in test_groups.items():
                if not any(definition["name"] in symbols for definition in selected):
                    continue
                view = projections.get(name, f"#line 1 {json.dumps(original.as_posix())}\n" + text)
                # PE unwind metadata can keep unrelated code alive despite --gc-sections.
                # Keep the exact tested bodies/context, not invented link-success shims.
                for definition in reversed(definitions(view)):
                    if definition["name"] not in symbols:
                        start, end = definition["start"], definition["end"]
                        view = view[:start] + blank(view[start:end]) + view[end:]
                grouped_projections[group][name] = view
    missing_tests = sorted(test_functions - test_owners.keys())
    if missing_tests:
        raise PreparationFailure(f"missing behavior-test functions: {missing_tests}")
    missing_adaptations = sorted(adaptations.keys() - adaptation_owners.keys())
    if missing_adaptations:
        raise PreparationFailure(f"missing adaptation definitions: {missing_adaptations}")
    missing = sorted(functions.keys() - owners.keys())
    if missing:
        raise PreparationFailure(f"missing override definitions: {missing}")
    implementations = []
    for relative in spec["implementations"]:
        path = (root / relative).resolve()
        if not path.is_relative_to(root / "src/compat") or not path.is_file():
            raise PreparationFailure(f"invalid override implementation: {relative}")
        implementations.append(path)

    def quoted(path):
        return '"' + path.as_posix().replace('"', '\\"') + '"'

    lines = ["# Generated compiler views; imported source is never rewritten."]
    for language in ("C", "CXX"):
        lines.append(f"set(RR95_PORT_{language}_SOURCES")
        for name, kind in sources.items():
            if kind == language:
                path = output / "views" / name if name in projections else root / "src/game" / name
                lines.append("    " + quoted(path))
        lines.append(")")
    for variable, paths in [
        ("RR95_OVERRIDE_OWNER_SOURCES", [output / "views" / name for name in projections if name in owners.values()]),
        ("RR95_ADAPTATION_OWNER_SOURCES", [output / "views" / name for name in projections if name in adaptation_owners.values()]),
        ("RR95_COMPAT_SOURCES", implementations),
        ("RR95_JPEG_C_SOURCES", [output / "views" / name if name in projections else root / "src/game" / name for name in jpeg_units]),
        ("RR95_JPEG_LIBRARY_C_SOURCES", [output / "views" / name if name in projections else root / "src/game" / name for name in jpeg_library_units]),
        ("RR95_BEHAVIOR_C_SOURCES", [output / "test_views" / name for name in test_projections]),
        ("RR95_GAME_SOURCE_INPUTS", [root / "src/game" / name for name in sources]),
    ]:
        lines.append(f"set({variable}")
        lines.extend("    " + quoted(path) for path in paths)
        lines.append(")")
    view_sets = [("views", projections), ("test_views", test_projections)] + [
        (f"test_views_{group}", views) for group, views in grouped_projections.items() if group != "behavior"
    ]
    for group, views in grouped_projections.items():
        if group == "behavior":
            continue
        lines.append(f"set(RR95_{group.upper()}_TEST_SOURCES")
        lines.extend("    " + quoted(output / f"test_views_{group}" / name) for name in views)
        lines.append(")")
    for subdirectory, views in view_sets:
        for name in views:
            view = output / subdirectory / name
            original_parent = (root / "src/game" / name).parent
            lines.append(f"set_source_files_properties({quoted(view)} PROPERTIES LANGUAGE {sources[name]} INCLUDE_DIRECTORIES {quoted(original_parent)})")
    for name in jpeg_units:
        path = output / "views" / name if name in projections else root / "src/game" / name
        lines.append(f"set_source_files_properties({quoted(path)} PROPERTIES COMPILE_DEFINITIONS RR95_JPEG_ABI=1)")
        if name in test_projections:
            lines.append(f"set_source_files_properties({quoted(output / 'test_views' / name)} PROPERTIES COMPILE_DEFINITIONS RR95_JPEG_ABI=1)")
    # Validate everything first, then emit build-only files. Preserve original encoding.
    for subdirectory, views in view_sets:
        for name, text in views.items():
            path = output / subdirectory / name
            data = text.encode("latin-1")
            if not path.is_file() or path.read_bytes() != data:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
        directory = output / subdirectory
        expected = {directory / name for name in views}
        for path in sorted(directory.rglob("*"), key=lambda path: len(path.parts), reverse=True):
            if path.is_dir() and not path.is_symlink():
                if not any(path.iterdir()):
                    path.rmdir()
            elif path not in expected:
                path.unlink()
    write_changed(output / "sources.cmake", "\n".join(lines) + "\n")
    write_changed(output / "owners.json", json.dumps(owners, indent=2, sort_keys=True) + "\n")
    report = {name: {"owner": owner, **adaptations[name]} for name, owner in adaptation_owners.items()}
    write_changed(output / "adaptations.json", json.dumps(report, indent=2, sort_keys=True) + "\n")
    return owners


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        owners = prepare(args.root, args.output)
    except (PreparationFailure, OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{error}\n")
    adaptations = json.loads((args.output / "adaptations.json").read_text(encoding="utf-8"))
    print(f"Prepared {len(owners)} overrides in {len(set(owners.values()))} upstream owners; "
          f"{len(adaptations)} function adaptations")


if __name__ == "__main__":
    main()

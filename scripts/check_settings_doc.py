#!/usr/bin/env python3
"""Check that docs/SETTINGS.md describes the player-facing settings.

Each setting must appear in the table under its own section heading, and the tables must not list
a setting the schema does not have.
"""

import argparse
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent.parent


def schema_settings(path):
    text = path.read_text(encoding="utf-8")
    constants = {name: int(value) for name, value in re.findall(r"(RR_SCHEMA_\w+)\s*=\s*(\d+)",
                 (path.parent / "settings_schema.h").read_text(encoding="utf-8"))}
    block = re.search(r"rr_schema_sections\[\]\s*=\s*\{(.*?)\n\};", text, re.S).group(1)
    sections = re.findall(r'^\s*\{"([^"]+)"', block, re.M)
    block = re.search(r"rr_schema_fields\[\]\s*=\s*\{(.*?)\n\};", text, re.S).group(1)
    settings = []
    for section, key in re.findall(r'(?:FLAG\(|TEXT\(|\{)\s*(\w+)\s*,\s*"(\w+)"', block):
        index = int(section) if section.isdigit() else constants[section]
        settings.append((sections[index], key))
    return sections, settings


def documented_settings(path):
    found, section = [], None
    for line in path.read_text(encoding="utf-8").splitlines():
        heading = re.match(r"^## \[(.+)\]\s*$", line)
        if heading:
            section = heading.group(1)
            continue
        if line.startswith("## "):
            section = None
        if section is None or not line.startswith("| `"):
            continue
        cell = line.split("|")[1]
        for first, last in re.findall(r"`([a-z_]+\d+)` to `([a-z_]+\d+)`", cell):
            stem, start = re.match(r"(.*?)(\d+)$", first).groups()
            end = int(re.match(r".*?(\d+)$", last).group(1))
            found += [(section, f"{stem}{n}") for n in range(int(start), end + 1)]
            cell = cell.replace(f"`{first}` to `{last}`", "")
        found += [(section, key) for key in re.findall(r"`([a-z0-9_]+)`", cell)]
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--schema", type=Path, default=ROOT / "src/settings/settings_schema.c")
    parser.add_argument("--doc", type=Path, default=ROOT / "docs/SETTINGS.md")
    args = parser.parse_args()
    sections, settings = schema_settings(args.schema)
    expected = settings
    documented = documented_settings(args.doc)
    problems = []
    for section, key in expected:
        if (section, key) not in documented:
            problems.append(f"missing from [{section}]: {key}")
    for section, key in documented:
        if (section, key) not in expected:
            problems.append(f"unexpected setting under [{section}]: {key}")
    for section in sections:
        if f"## [{section}]" not in args.doc.read_text(encoding="utf-8"):
            problems.append(f"no heading for section [{section}]")
    for problem in problems:
        print(f"{args.doc.name}: {problem}")
    print(f"{len(expected)} settings in {len(sections)} sections, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

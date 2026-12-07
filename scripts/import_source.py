#!/usr/bin/env python3
"""Import or refresh pristine plain source from an exact rr95decomp commit."""

import argparse
import io
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import tempfile
import zipfile

if __package__:
    from .prepare_game_sources import PreparationFailure, definitions
else:
    from prepare_game_sources import PreparationFailure, definitions

ROOT = Path(__file__).resolve().parent.parent
REPOSITORY = "xzyxzy/rr95decomp"
BRANCH = "main"
SOURCE_DIR = "src"
BASELINE = "56d425ed3a3eaa92f3a56f2916746a2390a53058"
DEFAULT_COMMIT = BASELINE

# Keep imported files for provenance, but do not compile removed transports.
EXCLUDED = {
    "CDPATH.C", "SERCLOSE.CPP", "SERCREATE.CPP", "SERDIRECTCREATE.CPP",
    "SERIAL.CPP", "SERIALIO.CPP", "SERIALMODEM.CPP", "TAPIKEY.C", "TAPISESSION.C",
    "common/MODEMTICK.C",
}


class ImportFailure(RuntimeError):
    pass


class RecoveryRequired(ImportFailure):
    pass


def gh(*arguments):
    result = subprocess.run(["gh", *arguments], capture_output=True)
    if result.returncode:
        raise ImportFailure(result.stderr.decode("utf-8", errors="replace"))
    return result.stdout


def validate_path(name):
    path = PurePosixPath(name)
    if (not name or path.is_absolute() or "\\" in name or ":" in name
            or "\0" in name or any(part in {"", ".", ".."} for part in name.split("/"))):
        raise ImportFailure(f"unsafe archive path: {name!r}")
    reserved = {"con", "prn", "aux", "nul"}
    reserved.update(f"{prefix}{n}" for prefix in ("com", "lpt") for n in range(1, 10))
    for part in path.parts:
        if part.endswith((".", " ")) or part.split(".")[0].casefold() in reserved:
            raise ImportFailure(f"unsafe Windows path: {name!r}")
    return path


def read_archive(data, joined_away=frozenset()):
    files = {}
    root_name = None
    seen = set()
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        for entry in archive.infolist():
            name = entry.orig_filename.rstrip("/") if entry.is_dir() else entry.orig_filename
            path = validate_path(name)
            if root_name is None:
                root_name = path.parts[0]
            if path.parts[0] != root_name:
                raise ImportFailure("archive has multiple top-level roots")
            folded = name.casefold()
            if folded in seen:
                raise ImportFailure(f"duplicate or case-colliding archive path: {name}")
            seen.add(folded)
            if stat.S_IFMT(entry.external_attr >> 16) == stat.S_IFLNK:
                raise ImportFailure(f"archive contains a symlink: {name}")
            if entry.is_dir():
                continue
            relative = PurePosixPath(*path.parts[1:])
            if relative.is_relative_to(SOURCE_DIR):
                source = relative.relative_to(SOURCE_DIR)
                if str(source) == ".":
                    raise ImportFailure(f"{SOURCE_DIR} must be a directory in the archive")
                files[str(source)] = archive.read(entry)
    if not files:
        raise ImportFailure(f"archive has no {SOURCE_DIR}/ files")
    missing = EXCLUDED - files.keys() - joined_away
    if missing:
        raise ImportFailure(f"exclusion list names absent source: {sorted(missing)}")
    return files


def read_inventory(data):
    try:
        header, listing = data.decode("utf-8").replace("\r\n", "\n").split("\n\n", 1)
        values = {}
        for line in header.splitlines():
            key, value = line.split(": ", 1)
            if key in values:
                raise ValueError("duplicate inventory field")
            values[key] = value
        names = listing.splitlines()
        if (values["Repository"] != f"https://github.com/{REPOSITORY}"
                or values["Branch"] != BRANCH or values["Source"] != SOURCE_DIR
                or values["Destination"] != "src/game"
                or not re.fullmatch(r"[0-9a-f]{40}", values["Commit"])
                or int(values["Files"]) != len(names)
                or names != sorted(set(names))):
            raise ValueError("unexpected inventory metadata")
        for name in names:
            validate_path(name)
        return values["Commit"], names
    except (KeyError, ValueError, UnicodeError) as error:
        raise ImportFailure(f"invalid source inventory: {error}") from error


def inventory_bytes(files, commit):
    return (
        f"Repository: https://github.com/{REPOSITORY}\n"
        f"Branch: {BRANCH}\nCommit: {commit}\n"
        f"Source: {SOURCE_DIR}\nDestination: src/game\n"
        f"Files: {len(files)}\n"
        "Import: source files copied byte-for-byte without edits.\n\n"
        + "\n".join(sorted(files)) + "\n"
    ).encode("utf-8")


def source_lists(files):
    return tuple([name for name in sorted(files)
                  if PurePosixPath(name).suffix.lower() == suffix and name not in EXCLUDED]
                 for suffix in (".c", ".cpp"))


def unit_definitions(files):
    owners = {}
    for name, data in files.items():
        if PurePosixPath(name).suffix.lower() not in {".c", ".cpp"}:
            continue
        try:
            found = definitions(data.decode("latin-1"))
        except PreparationFailure as error:
            raise ImportFailure(f"cannot scan function definitions in {name}: {error}") from error
        for definition in found:
            owners.setdefault(definition["name"], set()).add(name)
    return owners


def assert_no_excluded_joins(old_files, files):
    old_owners = unit_definitions(old_files)
    new_owners = unit_definitions(files)
    stranded = {symbol: sorted(new_owners[symbol]) for symbol, owners in old_owners.items()
                if owners - EXCLUDED and new_owners.get(symbol) and new_owners[symbol] <= EXCLUDED}
    if stranded:
        details = ", ".join(f"{symbol} -> {'/'.join(owners)}" for symbol, owners in sorted(stranded.items()))
        raise ImportFailure("active definitions now exist only in excluded units; "
                            f"review EXCLUDED before refreshing: {details}")


def manifest_bytes(files, commit):
    c_sources, cpp_sources = source_lists(files)
    lines = [f"# Plain source: https://github.com/{REPOSITORY}/tree/{commit}/{SOURCE_DIR}",
             "# No matching overlays or intervention records.",
             'set(RR95_GAME_DIR "${PROJECT_SOURCE_DIR}/src/game")', ""]
    for variable, names in [("RR95_GAME_C_SOURCES", c_sources),
                            ("RR95_GAME_CXX_SOURCES", cpp_sources),
                            ("RR95_EXCLUDED_GAME_SOURCES", sorted(EXCLUDED & files.keys()))]:
        lines.append(f"set({variable}")
        lines.extend(f'    "${{RR95_GAME_DIR}}/{name}"' for name in names)
        lines.extend([")", ""])
    return "\n".join(lines).encode("utf-8")


def source_bytes(directory):
    if directory.is_symlink() or not directory.is_dir():
        raise ImportFailure("src/game is not a regular directory")
    result = {}
    for path in directory.rglob("*"):
        if path.is_symlink():
            raise ImportFailure(f"import contains a symlink: {path}")
        if path.is_file():
            result[path.relative_to(directory).as_posix()] = path.read_bytes()
    return result


def assert_pristine(root, old_files, old_commit, names):
    if names != sorted(old_files):
        raise ImportFailure("inventory does not match its upstream source commit")
    actual = source_bytes(root / "src/game")
    changed = sorted(name for name in old_files.keys() | actual.keys()
                     if old_files.get(name) != actual.get(name))
    if changed:
        raise ImportFailure(f"import is not pristine; refusing refresh: {changed}")
    manifest = (root / "cmake/game_sources.cmake").read_bytes().replace(b"\r\n", b"\n")
    if manifest != manifest_bytes(old_files, old_commit):
        raise ImportFailure("source manifest differs from the upstream baseline")


def remove_path(path):
    if path.is_dir() and not path.is_symlink():
        shutil.rmtree(path)
    else:
        path.unlink()


def install(root, staging, replacements):
    operations = []
    created_parents = []
    try:
        for index, (relative, candidate) in enumerate(replacements):
            destination = root / relative
            missing = []
            parent = destination.parent
            while not parent.exists():
                missing.append(parent)
                parent = parent.parent
            for parent in reversed(missing):
                parent.mkdir()
                created_parents.append(parent)
            operation = {"destination": destination, "backup": staging / f"backup-{index}",
                         "backed_up": False, "installed": False}
            operations.append(operation)
            if destination.exists():
                os.replace(destination, operation["backup"])
                operation["backed_up"] = True
            os.replace(candidate, destination)
            operation["installed"] = True
    except OSError as error:
        failures = []
        for operation in reversed(operations):
            try:
                if operation["installed"]:
                    remove_path(operation["destination"])
                if operation["backed_up"]:
                    os.replace(operation["backup"], operation["destination"])
            except OSError as rollback_error:
                failures.append(str(rollback_error))
        for parent in reversed(created_parents):
            try:
                parent.rmdir()
            except OSError:
                pass
        if failures:
            raise RecoveryRequired(f"refresh failed: {error}; backups retained at {staging}: {failures}") from error
        raise ImportFailure(f"refresh failed and was rolled back: {error}") from error


def import_source(root, commit, refresh=False, dry_run=False, fetch=None):
    root = Path(root)
    fetch = fetch or gh
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ImportFailure("--commit must be a full 40-character Git commit")
    metadata = ["upstream/rr95-files.txt", "cmake/game_sources.cmake"]
    for relative in ["src/game", *metadata]:
        for path in (root / relative, *(root / relative).parents):
            if path == root.parent:
                break
            if path.is_symlink():
                raise ImportFailure(f"refusing a symlinked import path: {path}")
    if not refresh:
        for relative in ["src/game", *metadata]:
            if (root / relative).exists():
                raise ImportFailure(f"{relative} already exists; use --refresh for a pristine import")
    elif not all((root / name).is_file() for name in metadata):
        raise ImportFailure("refresh requires an existing inventory and manifest")

    ancestry = fetch("api", f"repos/{REPOSITORY}/compare/{BASELINE}...{commit}",
                     "--jq", ".status").decode().strip()
    if ancestry not in {"ahead", "identical"}:
        raise ImportFailure(f"source commit does not descend from {BASELINE}: {ancestry}")
    branch = fetch("api", f"repos/{REPOSITORY}/compare/{BRANCH}...{commit}",
                   "--jq", ".status").decode().strip()
    if branch not in {"behind", "identical"}:
        raise ImportFailure(f"source commit is not on {BRANCH}: {branch}")
    old_files = {}
    old_commit = None
    snapshots = {}
    if refresh:
        snapshots = {name: (root / name).read_bytes() for name in metadata}
        old_commit, names = read_inventory(snapshots["upstream/rr95-files.txt"])
        old_files = read_archive(fetch("api", f"repos/{REPOSITORY}/zipball/{old_commit}"))
        assert_pristine(root, old_files, old_commit, names)
    files = read_archive(fetch("api", f"repos/{REPOSITORY}/zipball/{commit}"),
                         EXCLUDED & old_files.keys())
    if refresh:
        assert_no_excluded_joins(old_files, files)
    updates = {"upstream/rr95-files.txt": inventory_bytes(files, commit),
               "cmake/game_sources.cmake": manifest_bytes(files, commit)}
    changed = sorted(name for name in files.keys() | old_files.keys()
                     if files.get(name) != old_files.get(name))
    c_sources, cpp_sources = source_lists(files)
    result = {"commit": commit, "files": len(files), "changed_sources": changed,
              "c_sources": len(c_sources), "cpp_sources": len(cpp_sources)}
    if dry_run or (refresh and not changed and all(snapshots.get(name) == data for name, data in updates.items())):
        return result

    staging = Path(tempfile.mkdtemp(prefix=".rr95-import-", dir=root))
    keep_backups = False
    try:
        source = staging / "game"
        source.mkdir()
        for name, data in files.items():
            output = source / name
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_bytes(data)
        replacements = [("src/game", source)]
        for index, (name, data) in enumerate(updates.items()):
            candidate = staging / f"metadata-{index}"
            candidate.write_bytes(data)
            replacements.append((name, candidate))
        if refresh:
            assert_pristine(root, old_files, old_commit, names)
            if any((root / name).read_bytes() != data for name, data in snapshots.items()):
                raise ImportFailure("import metadata changed during preparation; refusing refresh")
        elif any((root / name).exists() for name in ["src/game", *metadata]):
            raise ImportFailure("import destinations appeared during preparation; refusing overwrite")
        install(root, staging, replacements)
    except RecoveryRequired:
        keep_backups = True
        raise
    finally:
        if not keep_backups:
            shutil.rmtree(staging)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--commit", default=DEFAULT_COMMIT)
    parser.add_argument("--refresh", action="store_true", help="Replace an existing pristine import")
    parser.add_argument("--dry-run", action="store_true", help="Validate and report without writing")
    args = parser.parse_args()
    try:
        result = import_source(ROOT, args.commit, args.refresh, args.dry_run)
    except (ImportFailure, OSError, zipfile.BadZipFile) as error:
        parser.exit(1, f"{error}\n")
    print(f"{'Validated' if args.dry_run else 'Imported'} {result['files']} files at {result['commit']}")
    print(f"Changed source paths: {len(result['changed_sources'])}")
    print(f"Active units: {result['c_sources']} C, {result['cpp_sources']} C++")
    print(f"Excluded units: {len(EXCLUDED)} (shared callers still need integration)")


if __name__ == "__main__":
    main()

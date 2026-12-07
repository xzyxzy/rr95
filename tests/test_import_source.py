import io
from pathlib import Path
import stat
import tempfile
import unittest
from unittest import mock
import zipfile

from scripts import import_source as importer

OLD = "1" * 40
NEW = "2" * 40
OLD_FILES = {"A.C": b"int a;\r\n", "gone/OLD.CPP": b"int old;\n", "SKIP.C": b"int skip;\n"}
NEW_FILES = {"A.C": b"int a = 2;\r\n", "joined/B.CPP": b"int joined;\n", "SKIP.C": b"int skip;\n"}


def archive(files, extra=()):
    output = io.BytesIO()
    with zipfile.ZipFile(output, "w") as package:
        for name, data in files.items():
            package.writestr("root/src/" + name, data)
        for name, data in extra:
            if isinstance(name, str):
                entry = zipfile.ZipInfo(name)
                entry.filename = name  # Keep malformed separators even on Windows.
            else:
                entry = name
            package.writestr(entry, data)
    return output.getvalue()


class ImportTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        patch = mock.patch.object(importer, "EXCLUDED", {"SKIP.C"})
        patch.start()
        self.addCleanup(patch.stop)
        self.archives = {OLD: archive(OLD_FILES), NEW: archive(NEW_FILES)}
        self.calls = []
        self.branch_status = b"behind\n"

    def fetch(self, *arguments):
        self.calls.append(arguments)
        self.assertIn("repos/xzyxzy/rr95decomp/", arguments[1])
        if f"/compare/{importer.BRANCH}..." in arguments[1]:
            return self.branch_status
        if "/compare/" in arguments[1]:
            return b"ahead\n"
        return self.archives[arguments[1].rsplit("/", 1)[-1]]

    def run_import(self, commit=OLD, **options):
        return importer.import_source(self.root, commit, fetch=self.fetch, **options)

    def snapshot(self):
        return {p.relative_to(self.root).as_posix(): p.read_bytes()
                for p in self.root.rglob("*") if p.is_file()}

    def test_first_import_and_exclusions(self):
        result = self.run_import()
        self.assertEqual(importer.source_bytes(self.root / "src/game"), OLD_FILES)
        self.assertFalse((self.root / "LICENSE").exists())
        self.assertEqual((result["c_sources"], result["cpp_sources"]), (1, 1))
        manifest = (self.root / "cmake/game_sources.cmake").read_text()
        active = manifest.split("set(RR95_EXCLUDED_GAME_SOURCES")[0]
        self.assertNotIn("SKIP.C", active)
        self.assertIn("SKIP.C", manifest)

    def test_overwrite_refused_before_network(self):
        self.run_import()
        before = self.snapshot()
        self.calls.clear()
        with self.assertRaisesRegex(importer.ImportFailure, "already exists"):
            self.run_import(NEW)
        self.assertEqual(self.snapshot(), before)
        self.assertEqual(self.calls, [])

    def test_dry_runs_never_write(self):
        self.run_import(dry_run=True)
        self.assertEqual(self.snapshot(), {})
        self.run_import()
        before = self.snapshot()
        result = self.run_import(NEW, refresh=True, dry_run=True)
        self.assertIn("gone/OLD.CPP", result["changed_sources"])
        self.assertEqual(self.snapshot(), before)

    def test_refresh_join_and_metadata(self):
        project_license = self.root / "LICENSE"
        project_license.write_bytes(b"port license")
        self.archives[NEW] = archive(NEW_FILES, extra=[("root/LICENSE", b"archive license\n")])
        self.run_import()
        compat = self.root / "src/compat/replacement.c"
        compat.parent.mkdir()
        compat.write_bytes(b"port implementation")
        hook = self.root / ".git-hooks/local"
        hook.parent.mkdir()
        hook.write_bytes(b"local hook")
        self.run_import(NEW, refresh=True)
        self.assertEqual(importer.source_bytes(self.root / "src/game"), NEW_FILES)
        self.assertFalse((self.root / "src/game/gone/OLD.CPP").exists())
        self.assertEqual(compat.read_bytes(), b"port implementation")
        self.assertEqual(hook.read_bytes(), b"local hook")
        self.assertEqual(project_license.read_bytes(), b"port license")
        inventory = (self.root / "upstream/rr95-files.txt").read_bytes()
        self.assertEqual(importer.read_inventory(inventory), (NEW, sorted(NEW_FILES)))
        self.assertEqual((self.root / "cmake/game_sources.cmake").read_bytes(),
                         importer.manifest_bytes(NEW_FILES, NEW))

    def test_refresh_with_crlf_metadata(self):
        self.run_import()
        for name in ("upstream/rr95-files.txt", "cmake/game_sources.cmake"):
            path = self.root / name
            path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
        self.run_import(NEW, refresh=True)
        self.assertEqual((self.root / "upstream/rr95-files.txt").read_bytes(),
                         importer.inventory_bytes(NEW_FILES, NEW))

    def test_noop_refresh(self):
        self.run_import()
        before = self.snapshot()
        with mock.patch.object(importer, "install", side_effect=AssertionError("unexpected install")):
            result = self.run_import(refresh=True)
        self.assertEqual(result["changed_sources"], [])
        self.assertEqual(self.snapshot(), before)

    def test_local_source_changes_refused(self):
        self.run_import()
        target = self.root / "src/game/A.C"
        for mode in ("edited", "missing", "extra"):
            with self.subTest(mode=mode):
                target.write_bytes(OLD_FILES["A.C"])
                extra = self.root / "src/game/extra.txt"
                extra.unlink(missing_ok=True)
                if mode == "edited":
                    target.write_bytes(b"local port change")
                elif mode == "missing":
                    target.unlink()
                else:
                    extra.write_bytes(b"unexpected file")
                before = self.snapshot()
                with self.assertRaisesRegex(importer.ImportFailure, "not pristine"):
                    self.run_import(NEW, refresh=True)
                self.assertEqual(self.snapshot(), before)

    def test_manifest_changes_refused(self):
        self.run_import()
        target = self.root / "cmake/game_sources.cmake"
        target.write_bytes(target.read_bytes() + b"local edit")
        before = self.snapshot()
        with self.assertRaisesRegex(importer.ImportFailure, "source manifest differs"):
            self.run_import(NEW, refresh=True)
        self.assertEqual(self.snapshot(), before)

    def test_mismatched_or_missing_inventory_refused(self):
        self.run_import()
        target = self.root / "upstream/rr95-files.txt"
        target.write_bytes(target.read_bytes().replace(b"gone/OLD.CPP", b"gone/OTHER.CPP"))
        before = self.snapshot()
        with self.assertRaisesRegex(importer.ImportFailure, "inventory does not match"):
            self.run_import(NEW, refresh=True)
        self.assertEqual(self.snapshot(), before)
        target.unlink()
        with self.assertRaisesRegex(importer.ImportFailure, "requires an existing inventory"):
            self.run_import(NEW, refresh=True)

    def test_join_into_excluded_unit_refused(self):
        helper = b"int helper(void)\r\n{\r\n    return 1;\r\n}\r\n"
        skip = b"int skip(void) { return 0; }\n"
        self.archives[OLD] = archive({"A.C": helper, "SKIP.C": skip})
        self.run_import()
        before = self.snapshot()
        self.archives[NEW] = archive({"SKIP.C": skip + helper})
        for dry_run in (True, False):
            with self.subTest(dry_run=dry_run):
                with self.assertRaisesRegex(importer.ImportFailure, r"only in excluded units.*helper -> SKIP\.C"):
                    self.run_import(NEW, refresh=True, dry_run=dry_run)
                self.assertEqual(self.snapshot(), before)
        self.archives[NEW] = archive({"joined/B.CPP": helper, "SKIP.C": skip + helper})
        self.run_import(NEW, refresh=True)
        self.assertEqual(importer.source_bytes(self.root / "src/game")["joined/B.CPP"], helper)

    def test_excluded_unit_joined_away(self):
        skip = b"int skip(void) { return 0; }\n"
        gone = b"int gone(void) { return 1; }\n"
        self.archives[OLD] = archive({"A.C": b"int a;\n", "SKIP.C": skip, "GONE.C": gone})
        with mock.patch.object(importer, "EXCLUDED", {"SKIP.C", "GONE.C"}):
            self.run_import()
            self.archives[NEW] = archive({"A.C": b"int a;\n", "SKIP.C": skip + gone})
            self.run_import(NEW, refresh=True)
            manifest = (self.root / "cmake/game_sources.cmake").read_text()
            self.assertIn("SKIP.C", manifest)
            self.assertNotIn("GONE.C", manifest)
            with self.assertRaisesRegex(importer.ImportFailure, "absent source"):
                importer.read_archive(archive({"A.C": b"int a;\n", "SKIP.C": skip}))

    def test_invalid_inventory_refused(self):
        with self.assertRaises(importer.ImportFailure):
            importer.read_inventory(b"bad inventory")
        wrong = importer.inventory_bytes(OLD_FILES, OLD).replace(b"Files: 3", b"Files: 4")
        with self.assertRaises(importer.ImportFailure):
            importer.read_inventory(wrong)

    def test_paths_and_case_collisions(self):
        for name in ("../escape", "/absolute", "C:/drive", "root/src/../escape",
                     "root/src/back\\slash", "root/src/file.", "root/src/NUL.C"):
            with self.subTest(name=name), self.assertRaises(importer.ImportFailure):
                importer.read_archive(archive(OLD_FILES, extra=[(name, b"unsafe")]))
        for extra in ("root/src/a.c", "other/file"):
            with self.subTest(name=extra), self.assertRaises(importer.ImportFailure):
                importer.read_archive(archive(OLD_FILES, extra=[(extra, b"duplicate")]))

    def test_symlink_archive_refused(self):
        link = zipfile.ZipInfo("root/src/link")
        link.create_system = 3
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        with self.assertRaisesRegex(importer.ImportFailure, "symlink"):
            importer.read_archive(archive(OLD_FILES, extra=[(link, b"A.C")]))

    def test_bundled_source_notices_preserved(self):
        files = {**OLD_FILES, "jpeg/PORTING.md": b"bundled source notice"}
        self.assertEqual(importer.read_archive(archive(files)), files)

    def test_missing_source_or_exclusion_refused(self):
        for files in ({}, {"A.C": b"int a;"}):
            with self.subTest(files=files), self.assertRaises(importer.ImportFailure):
                importer.read_archive(archive(files))

    def test_invalid_commit_and_ancestry(self):
        with self.assertRaisesRegex(importer.ImportFailure, "40-character"):
            self.run_import("short")
        with self.assertRaisesRegex(importer.ImportFailure, "does not descend"):
            importer.import_source(self.root, OLD, fetch=lambda *_: b"diverged")

    def test_commit_pinned_to_branch(self):
        self.run_import()
        before = self.snapshot()
        for status in (b"ahead\n", b"diverged\n"):
            with self.subTest(status=status):
                self.branch_status = status
                with self.assertRaisesRegex(importer.ImportFailure, "not on main"):
                    self.run_import(NEW, refresh=True, dry_run=True)
                self.assertEqual(self.snapshot(), before)
        self.branch_status = b"identical\n"
        self.calls.clear()
        self.run_import(NEW, refresh=True, dry_run=True)
        self.assertIn(("api", f"repos/xzyxzy/rr95decomp/compare/main...{NEW}", "--jq", ".status"),
                      self.calls)

    def test_changed_during_preparation_refused(self):
        self.run_import()
        def racing_fetch(*arguments):
            result = self.fetch(*arguments)
            if arguments[1].endswith("/zipball/" + NEW):
                (self.root / "src/game/A.C").write_bytes(b"concurrent edit")
            return result
        with self.assertRaisesRegex(importer.ImportFailure, "not pristine"):
            importer.import_source(self.root, NEW, refresh=True, fetch=racing_fetch)
        self.assertEqual((self.root / "src/game/A.C").read_bytes(), b"concurrent edit")
        self.assertEqual((self.root / "src/game/gone/OLD.CPP").read_bytes(), OLD_FILES["gone/OLD.CPP"])
        self.assertFalse(list(self.root.glob(".rr95-import-*")))

    def test_replacement_failures_roll_back_every_target(self):
        self.run_import()
        before = self.snapshot()
        replace = importer.os.replace
        for failure_at in range(1, 7):  # Back up and replace the source tree, inventory and manifest.
            with self.subTest(failure_at=failure_at):
                calls = 0
                def failing_replace(source, destination):
                    nonlocal calls
                    calls += 1
                    if calls == failure_at:
                        raise OSError("injected replacement failure")
                    return replace(source, destination)
                with mock.patch.object(importer.os, "replace", side_effect=failing_replace):
                    with self.assertRaisesRegex(importer.ImportFailure, "rolled back"):
                        self.run_import(NEW, refresh=True)
                self.assertEqual(self.snapshot(), before)
                self.assertFalse(list(self.root.glob(".rr95-import-*")))


class ProjectBaselineTests(unittest.TestCase):
    def test_manifest_matches_inventory(self):
        project = Path(__file__).resolve().parent.parent
        commit, names = importer.read_inventory((project / "upstream/rr95-files.txt").read_bytes())
        self.assertEqual(importer.DEFAULT_COMMIT, commit)
        manifest = (project / "cmake/game_sources.cmake").read_bytes().replace(b"\r\n", b"\n")
        self.assertEqual(manifest, importer.manifest_bytes(dict.fromkeys(names), commit))


if __name__ == "__main__":
    unittest.main()

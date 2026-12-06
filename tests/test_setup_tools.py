import contextlib
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from scripts import setup_tools


class ToolSetupTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.tools = Path(directory.name) / ".tools"
        for relative in ("mingw/mingw32/bin/gcc.exe", "mingw64/mingw64/bin/gcc.exe",
                         "cmake/version/bin/cmake.exe", "ninja/ninja.exe"):
            path = self.tools / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        for triplet in ("i686", "x86_64"):
            (self.tools / f"sdl3/version/{triplet}-w64-mingw32/lib/cmake/SDL3").mkdir(parents=True)

    def run_setup(self, arguments=()):
        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.object(setup_tools.os, "name", "nt"),
              patch.object(sys, "argv", ["setup_tools.py", *arguments]),
              patch.object(setup_tools, "acquire") as acquire,
              contextlib.redirect_stdout(io.StringIO())):
            setup_tools.main()
        paths = json.loads((self.tools / "paths.json").read_text(encoding="utf-8"))
        return paths, {call.args[0][0] for call in acquire.call_args_list}

    def test_default_installs_only_x86_and_common_tools(self):
        paths, packages = self.run_setup()
        self.assertEqual(packages, {"mingw", "cmake", "ninja", "sdl3"})
        self.assertEqual(paths["mingw_root"], str((self.tools / "mingw/mingw32").resolve()))
        self.assertIn("i686-w64-mingw32", paths["sdl3_dir"])
        self.assertNotIn("mingw64_root", paths)

    def test_x64_only_setup_does_not_require_x86(self):
        (self.tools / "mingw/mingw32/bin/gcc.exe").unlink()
        paths, packages = self.run_setup(["--arch", "x64"])
        self.assertEqual(packages, {"mingw64", "cmake", "ninja", "sdl3"})
        self.assertEqual(paths["mingw64_root"], str((self.tools / "mingw64/mingw64").resolve()))
        self.assertIn("x86_64-w64-mingw32", paths["sdl3_x64_dir"])
        self.assertNotIn("mingw_root", paths)

    def test_all_installs_both_architectures(self):
        paths, packages = self.run_setup(["--arch", "all"])
        self.assertEqual(packages, set(setup_tools.PACKAGES))
        self.assertTrue({"mingw_root", "mingw64_root", "sdl3_dir", "sdl3_x64_dir"} <= paths.keys())
        self.assertNotEqual(paths["mingw_root"], paths["mingw64_root"])
        self.assertNotEqual(paths["sdl3_dir"], paths["sdl3_x64_dir"])

    def test_updating_one_architecture_preserves_the_other(self):
        original, _ = self.run_setup()
        both, _ = self.run_setup(["--arch", "x64"])
        for key in ("mingw_root", "sdl3_dir"):
            self.assertEqual(both[key], original[key])
        updated, _ = self.run_setup()
        for key in ("mingw64_root", "sdl3_x64_dir"):
            self.assertEqual(updated[key], both[key])

    def cached_archive(self):
        archive = self.tools / "downloads/test.7z"
        archive.parent.mkdir()
        archive.write_bytes(b"pinned archive fixture")
        checksum = hashlib.sha256(archive.read_bytes()).hexdigest()
        return archive, ("test", ("https://tools.invalid/test.7z", checksum))

    def test_7zip_extraction_is_preferred(self):
        archive, item = self.cached_archive()
        seven_zip = self.tools / "7z.exe"
        seven_zip.touch()
        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.object(setup_tools.shutil, "which", return_value=str(seven_zip)),
              patch.object(setup_tools.subprocess, "run") as run,
              contextlib.redirect_stdout(io.StringIO())):
            setup_tools.acquire(item)
        run.assert_called_once_with(
            [str(seven_zip), "x", "-y", str(archive), f"-o{self.tools / 'test'}"], check=True)
        self.assertEqual((self.tools / "test/.package-sha256").read_text().strip(), item[1][1])

    def test_bsdtar_extracts_without_7zip(self):
        archive, item = self.cached_archive()
        bsdtar = str(self.tools / "bsdtar.exe")
        lookup = {"7z": str(self.tools / "missing-7z.exe"), "bsdtar": bsdtar}
        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.object(setup_tools.shutil, "which", side_effect=lookup.get),
              patch.object(setup_tools.subprocess, "run") as run,
              contextlib.redirect_stdout(io.StringIO())):
            setup_tools.acquire(item)
        run.assert_called_once_with([bsdtar, "-xf", str(archive), "-C", str(self.tools / "test")], check=True)

    def test_windows_tar_extracts_without_7zip_or_bsdtar_on_path(self):
        archive, item = self.cached_archive()
        system_root = self.tools / "Windows"
        (system_root / "System32").mkdir(parents=True)
        (system_root / "System32/tar.exe").touch()
        lookup = {"7z": str(self.tools / "missing-7z.exe"), "tar": "C:/Program Files/Git/usr/bin/tar.exe"}
        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.dict(setup_tools.os.environ, {"SystemRoot": str(system_root)}),
              patch.object(setup_tools.shutil, "which", side_effect=lookup.get),
              patch.object(setup_tools.subprocess, "run") as run,
              contextlib.redirect_stdout(io.StringIO())):
            setup_tools.acquire(item)
        run.assert_called_once_with([str(system_root / "System32/tar.exe"), "-xf", str(archive),
                                     "-C", str(self.tools / "test")], check=True)

    def test_missing_extractor_is_reported(self):
        _, item = self.cached_archive()
        lookup = {"7z": str(self.tools / "missing-7z.exe"), "tar": "C:/Program Files/Git/usr/bin/tar.exe"}
        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.dict(setup_tools.os.environ, {"SystemRoot": str(self.tools / "no-windows")}),
              patch.object(setup_tools.shutil, "which", side_effect=lookup.get),
              patch.object(setup_tools.subprocess, "run") as run,
              contextlib.redirect_stdout(io.StringIO()),
              self.assertRaisesRegex(RuntimeError, "7-Zip or bsdtar")):
            setup_tools.acquire(item)
        run.assert_not_called()
        self.assertFalse((self.tools / "test/.package-sha256").exists())

    def test_matching_marker_skips_extraction(self):
        _, item = self.cached_archive()
        marker = self.tools / "test/.package-sha256"
        marker.parent.mkdir()
        marker.write_text(item[1][1] + "\n", encoding="utf-8")
        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.object(setup_tools.subprocess, "run") as run,
              contextlib.redirect_stdout(io.StringIO())):
            setup_tools.acquire(item)
        run.assert_not_called()

    def test_checksum_mismatch_never_extracts_or_marks_installed(self):
        def download(command, **kwargs):
            Path(command[command.index("--output") + 1]).write_bytes(b"wrong download")

        with (patch.object(setup_tools, "TOOLS", self.tools),
              patch.object(setup_tools.subprocess, "run", side_effect=download) as run,
              contextlib.redirect_stdout(io.StringIO()),
              self.assertRaisesRegex(RuntimeError, "SHA-256 mismatch")):
            setup_tools.acquire(("bad", ("https://tools.invalid/bad.7z", "0" * 64)))
        self.assertEqual(run.call_count, 1)
        self.assertEqual(run.call_args.args[0][0], "curl")
        self.assertFalse((self.tools / "bad").exists())


if __name__ == "__main__":
    unittest.main()

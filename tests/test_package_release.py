from pathlib import Path
import stat
import subprocess
import tempfile
import unittest
from unittest import mock
import zipfile

from scripts import package_release as release
from scripts import windows_runtime


class PackageTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root = Path(directory.name)
        self.data = root / "dropbox.zip"
        self.output = root / "packages"
        self.common = {}
        for name in ("rr95.exe", "SDL3.dll", "LICENSE", "licenses/IJG.txt", "README.txt", "rr95data/UI/base.png"):
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(name.encode())
            self.common[name] = path

    def package(self, files, *, arch="x86"):
        with zipfile.ZipFile(self.data, "w") as archive:
            for name, content in files:
                archive.writestr(name, content)
        return release.write_packages("1.0.0", self.common, self.data, self.output, arch=arch)

    def test_x64_lite_only_needs_no_optional_data_archive(self):
        (lite,) = release.write_packages("1.0.0", self.common, None, self.output, arch="x64")
        self.assertEqual(lite.name, "rr95-1.0.0-win64-lite.zip")
        self.assertEqual(list(self.output.iterdir()), [lite])
        with zipfile.ZipFile(lite) as archive:
            self.assertIsNone(archive.testzip())
            self.assertEqual(archive.read("rr95.exe"), b"rr95.exe")
            self.assertIn("rr95data/README.txt", archive.namelist())

    def test_x64_lite_and_full_keep_the_same_player_payload(self):
        lite, full = self.package([("rr95data/extra.txt", b"optional content")], arch="x64")
        self.assertEqual(lite.name, "rr95-1.0.0-win64-lite.zip")
        self.assertEqual(full.name, "rr95-1.0.0-win64-full.zip")
        with zipfile.ZipFile(lite) as minimum, zipfile.ZipFile(full) as extended:
            self.assertNotIn("rr95data/extra.txt", minimum.namelist())
            self.assertEqual(extended.read("rr95data/extra.txt"), b"optional content")
            for name in self.common:
                self.assertEqual(minimum.read(name), extended.read(name))

    def test_full_adds_only_new_data_and_keeps_repository_files(self):
        extras = {"rr95data/IMAGES/extra.png": b"art", "rr95data/VERSION.TXT": b"1.0.0"}
        lite, full = self.package([("rr95data/ui/BASE.png", b"old copy"), ("rr95data/UI/", b""),
                                   ("rr95.exe", b"not the build"), ("other/file.txt", b"unrelated"), *extras.items()])
        self.assertEqual(lite.name, "rr95-1.0.0-win32-lite.zip")
        self.assertEqual(full.name, "rr95-1.0.0-win32-full.zip")
        common = {name: path.read_bytes() for name, path in self.common.items()}
        with zipfile.ZipFile(release.LITE_TEMPLATE) as template:
            placeholders = {member.filename: template.read(member) for member in template.infolist()}
        self.assertIn("rr95data/README.txt", placeholders)
        self.assertIn("rr95data/VIDEOS/SHOWROOM_UP/SPORT/", placeholders)
        for path, expected in ((lite, placeholders | common), (full, common | extras)):
            with zipfile.ZipFile(path) as archive:
                self.assertCountEqual(archive.namelist(), expected)
                self.assertEqual({name: archive.read(name) for name in archive.namelist()}, expected)

    def test_lite_template_keeps_existing_readme_and_extracts_empty_folders(self):
        lite = self.data.with_name("lite.zip")
        with zipfile.ZipFile(lite, "w") as archive:
            archive.mkdir("rr95data/IMAGES")
            archive.writestr("rr95data/Readme.txt", b"repository guide")
        release.add_lite_placeholders(lite)
        release.add_lite_placeholders(lite)
        with zipfile.ZipFile(lite) as archive:
            names = [name.casefold() for name in archive.namelist()]
            self.assertEqual(len(names), len(set(names)))
            self.assertEqual(archive.read("rr95data/Readme.txt"), b"repository guide")
            archive.extractall(self.output)
        self.assertEqual(list((self.output / "rr95data/VIDEOS/SHOWROOM_UP/SPORT").iterdir()), [])

    def test_no_full_without_extra_data(self):
        for files in ([], [("notes.txt", b"art")], [("rr95data/UI/base.png", b"old copy")]):
            with self.subTest(files=files), self.assertRaisesRegex(ValueError, "no additional files"):
                self.package(files)
            self.assertEqual(list(self.output.iterdir()), [])

    def test_rejects_unsafe_or_colliding_data_paths(self):
        link = zipfile.ZipInfo("rr95data/link")
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        for names in ((link,), ("rr95data/../outside",), ("rr95data/NUL.txt",),
                      ("rr95data/a.png", "RR95DATA/A.png"), ("rr95data/ui",)):
            with self.subTest(names=names), self.assertRaises((ValueError, RuntimeError)):
                self.package([(name, b"data") for name in names])
            self.assertEqual(list(self.output.iterdir()), [])


class ReleaseBuildTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        (self.root / ".git").mkdir()
        patch = mock.patch.object(release, "ROOT", self.root)
        patch.start()
        self.addCleanup(patch.stop)

    def make_build(self, arch, version="1.0.0", *, configured_arch=None, config="Release", sdl_dir=None):
        build = self.root / ("build/x64/release" if arch == "x64" else "build/release")
        mingw = self.root / f"compiler {arch}"
        sdl = self.root / f"SDL3 {arch}"
        (build / "bin").mkdir(parents=True, exist_ok=True)
        for name in ("rr95.exe", "SDL3.dll"):
            (build / "bin" / name).write_bytes(b"binary")
        (sdl / "share/licenses/SDL3").mkdir(parents=True, exist_ok=True)
        (sdl / "share/licenses/SDL3/LICENSE.txt").write_bytes(b"license")
        (build / "CMakeCache.txt").write_text(
            f"RR95_ARCH:STRING={configured_arch or arch}\nCMAKE_BUILD_TYPE:STRING={config}\n"
            f"CMAKE_PROJECT_VERSION:STATIC={version}\nRR95_MINGW_ROOT:PATH={mingw}\n"
            f"SDL3_DIR:UNINITIALIZED={sdl_dir or sdl / 'lib/cmake/SDL3'}\n"
            f"CMAKE_OBJDUMP:FILEPATH={mingw / 'bin/objdump.exe'}\n",
            encoding="utf-8",
        )
        return build, mingw, sdl

    def test_selected_build_supplies_version_binaries_and_licenses(self):
        self.make_build("x86", "1.2.3")
        build, mingw, sdl = self.make_build("x64", "4.5.6")
        self.assertEqual(release.build_version(), "1.2.3")
        self.assertEqual(release.build_version("x64"), "4.5.6")
        with mock.patch.object(release, "read_pe_imports") as inspect, \
                mock.patch.object(release.subprocess, "check_output", return_value=b"assets/rr95data/UI/base.png\0"):
            files = release.common_files("x64")
        self.assertEqual(files["rr95.exe"], build / "bin/rr95.exe")
        self.assertEqual(files["SDL3.dll"], build / "bin/SDL3.dll")
        self.assertEqual(files["licenses/SDL3.txt"], sdl / "share/licenses/SDL3/LICENSE.txt")
        self.assertEqual(files["licenses/GCC-runtime-exception.txt"], mingw / "licenses/gcc/COPYING.RUNTIME")
        self.assertEqual(inspect.call_args_list, [mock.call(files[name], mingw / "bin/objdump.exe", "x64")
                                                  for name in ("rr95.exe", "SDL3.dll")])

    def test_only_x64_ships_the_winpthreads_license(self):
        builds = {arch: self.make_build(arch) for arch in ("x86", "x64")}
        with mock.patch.object(release, "read_pe_imports"), \
                mock.patch.object(release.subprocess, "check_output", return_value=b"assets/rr95data/UI/base.png\0"):
            files = {arch: release.common_files(arch) for arch in builds}
        mingw = builds["x64"][1]
        self.assertEqual(files["x64"]["licenses/winpthreads.txt"], mingw / "licenses/winpthreads/COPYING")
        self.assertEqual(files["x64"].keys() - files["x86"].keys(), {"licenses/winpthreads.txt"})
        self.assertEqual(files["x86"].keys() - files["x64"].keys(), set())

    def test_sdl_license_is_found_from_the_package_cmake_folder(self):
        package = self.root / "SDL3-3.4.20"
        triplets = {"x86": "i686-w64-mingw32", "x64": "x86_64-w64-mingw32"}
        for triplet in triplets.values():
            (package / triplet / "share/licenses/SDL3").mkdir(parents=True)
            (package / triplet / "share/licenses/SDL3/LICENSE.txt").write_bytes(triplet.encode())
        for arch, triplet in triplets.items():
            with self.subTest(arch=arch):
                self.make_build(arch, sdl_dir=package / "cmake")
                with mock.patch.object(release, "read_pe_imports"), \
                        mock.patch.object(release.subprocess, "check_output", return_value=b"assets/rr95data/UI/base.png\0"):
                    files = release.common_files(arch)
                self.assertEqual(files["licenses/SDL3.txt"], package / triplet / "share/licenses/SDL3/LICENSE.txt")

    def test_missing_sdl_license_is_reported_before_packaging(self):
        self.make_build("x64", sdl_dir=self.root / "elsewhere/lib/cmake/SDL3")
        with mock.patch.object(release, "read_pe_imports"), \
                mock.patch.object(release.subprocess, "check_output", return_value=b"assets/rr95data/UI/base.png\0"), \
                self.assertRaisesRegex(RuntimeError, "share/licenses/SDL3/LICENSE.txt above SDL3_DIR"):
            release.common_files("x64")

    def write_data(self, *names):
        for name in names:
            path = self.root / "assets/rr95data" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(name.encode())

    def test_source_zip_without_git_lists_data_from_disk(self):
        (self.root / ".git").rmdir()
        self.make_build("x86")
        self.write_data("UI/base.png", "NAMES.TXT", "UI/Sub/b.png", "a-b.txt")
        (self.root / "assets/rr95data/EMPTY").mkdir()
        with mock.patch.object(release, "read_pe_imports"), \
                mock.patch.object(release.subprocess, "check_output", side_effect=AssertionError("git was run")):
            files = release.common_files("x86")
        data = [name for name in files if name.startswith("rr95data/")]
        self.assertEqual(data, ["rr95data/NAMES.TXT", "rr95data/UI/Sub/b.png", "rr95data/UI/base.png", "rr95data/a-b.txt"])
        self.assertEqual(files["rr95data/UI/base.png"], self.root / "assets/rr95data/UI/base.png")

    def test_git_checkout_packages_only_tracked_data(self):
        self.make_build("x86")
        self.write_data("UI/base.png", "untracked.txt")
        with mock.patch.object(release, "read_pe_imports"), \
                mock.patch.object(release.subprocess, "check_output", return_value=b"assets/rr95data/UI/base.png\0") as git:
            files = release.common_files("x86")
        self.assertEqual([name for name in files if name.startswith("rr95data/")], ["rr95data/UI/base.png"])
        self.assertEqual(git.call_args.args[0][:2], ["git", "ls-files"])

    def test_source_zip_without_data_is_rejected(self):
        (self.root / ".git").rmdir()
        self.make_build("x86")
        with mock.patch.object(release, "read_pe_imports"), self.assertRaisesRegex(RuntimeError, "No files in assets/rr95data"):
            release.common_files("x86")

    def test_misplaced_or_non_release_cache_is_rejected(self):
        for arch, config in (("x86", "Release"), ("x64", "Debug")):
            with self.subTest(arch=arch, config=config):
                self.make_build("x64", configured_arch=arch, config=config)
                with self.assertRaisesRegex(RuntimeError, "Expected a x64 Release build"):
                    release.build_version("x64")

    def test_mixed_architecture_player_is_rejected(self):
        self.make_build("x64")

        def inspect(command, **kwargs):
            binary = Path(command[-1])
            machine = "pei-i386" if binary.name == "SDL3.dll" else "pei-x86-64"
            return subprocess.CompletedProcess(command, 0, f"{binary}: file format {machine}\nDLL Name: KERNEL32.dll\n", "")

        with mock.patch.object(windows_runtime.subprocess, "run", side_effect=inspect):
            with self.assertRaisesRegex(RuntimeError, r"SDL3\.dll: expected pei-x86-64 for x64, got pei-i386"):
                release.common_files("x64")

    def test_player_importing_a_compiler_runtime_is_rejected(self):
        self.make_build("x64")
        image = "rr95.exe: file format pei-x86-64\nDLL Name: KERNEL32.dll\nDLL Name: libwinpthread-1.dll\n"
        with mock.patch.object(windows_runtime.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, image, "")):
            with self.assertRaisesRegex(RuntimeError, "rr95.exe imports compiler runtimes"):
                release.common_files("x64")


if __name__ == "__main__":
    unittest.main()

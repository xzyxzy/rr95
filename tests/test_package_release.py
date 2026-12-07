from pathlib import Path
import stat
import tempfile
import unittest
import zipfile

from scripts import package_release as release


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

    def package(self, files):
        with zipfile.ZipFile(self.data, "w") as archive:
            for name, content in files:
                archive.writestr(name, content)
        return release.write_packages("1.0.0", self.common, self.data, self.output)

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


if __name__ == "__main__":
    unittest.main()

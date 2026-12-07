import argparse
import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

try:
    import numpy as np
except ModuleNotFoundError:
    np = None

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "postcards"))
sys.path.insert(0, str(ROOT / "tools" / "savescreen"))
sys.path.insert(0, str(ROOT / "tools" / "artcompare"))
try:
    from PIL import Image
    import split_postcards as postcards
    import make_savescreen as savescreen
    import artcompare
except ModuleNotFoundError:
    Image = None


@unittest.skipUnless(Image, "Pillow is required for postcard image tests")
class PostcardTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.data = Path(self.temp.name)
        self.images = self.data / "IMAGES"
        self.folder = self.images / "POSTCARD"
        self.folder.mkdir(parents=True)

    def fixture(self, size=(640, 480), seam=None):
        seam = seam if seam is not None else postcards.anchor("POSTCARD", *size)[0]
        for name, color in (("CITY", "red"), ("QCITY", "green"), ("SIERRAR", "blue")):
            image = Image.new("RGB", size, "yellow")
            image.paste(color, (seam, 0, size[0], size[1]))
            image.putpixel((size[0] - 1, size[1] - 1), (1, 2, 3))
            image.save(self.folder / (name + postcards.SUFFIX))

    def split(self, out=None, left=None):
        args = argparse.Namespace(data=self.data, out=out, left=left, oxipng=None)
        with contextlib.redirect_stdout(io.StringIO()):
            postcards.cmd_split(args)

    def check(self, data=None, full=None):
        with contextlib.redirect_stdout(io.StringIO()):
            postcards.cmd_check(argparse.Namespace(data=data or self.data, full=full))

    def test_original_sections(self):
        self.fixture()
        self.split()
        self.assertEqual(postcards.load(self.images / "POSTCARD-wide.png").size, (243, 480))
        self.assertEqual(postcards.load(self.folder / "CITY-wide.png").size, (397, 480))
        joined = postcards.open_art(self.folder / "CITY-wide.png")
        self.assertEqual(joined.getpixel((242, 0)), (255, 255, 0))
        self.assertEqual(joined.getpixel((243, 0)), (255, 0, 0))
        self.assertEqual(joined.getpixel((639, 479)), (1, 2, 3))
        self.check()
        self.assertFalse((self.folder / "BASE-wide.png").exists())

    def test_wide_outer_edges_and_seam_pixels(self):
        self.fixture((1672, 941), 680)
        originals = {p.name: postcards.load(p) for p in self.folder.iterdir()}
        self.split(left="qcity")
        self.assertEqual(postcards.load(self.images / "POSTCARD-wide.png").size, (680, 941))
        for name, image in originals.items():
            right = postcards.load(self.folder / name)
            self.assertEqual(right.size, (992, 941))
            self.assertEqual(postcards.differing(postcards.open_art(self.folder / name), image)[0], 0)
        self.check()

    def test_out_mirrors_images_and_preserves_inputs(self):
        self.fixture()
        original = (self.folder / "CITY-wide.png").read_bytes()
        out = self.data / "other" / "IMAGES"
        self.split(out)
        self.assertEqual((self.folder / "CITY-wide.png").read_bytes(), original)
        self.assertTrue((out / "POSTCARD-wide.png").is_file())
        self.assertTrue((out / "POSTCARD" / "CITY-wide.png").is_file())
        self.check(out.parent)
        with self.assertRaises(SystemExit):
            self.split(out)

    def test_single_full_picture(self):
        Image.new("RGB", (640, 480), "red").save(self.folder / "CITY-wide.png")
        self.split()
        self.check()

    def test_mismatched_height_and_missing_left(self):
        path = self.folder / "CITY-wide.png"
        Image.new("RGB", (397, 480), "red").save(path)
        with self.assertRaisesRegex(SystemExit, "missing postcard left"):
            postcards.open_art(path)
        Image.new("RGB", (243, 481), "yellow").save(self.images / "POSTCARD-wide.png")
        with self.assertRaisesRegex(SystemExit, "same height"):
            postcards.open_art(path)

    def test_base_does_not_underlay_adjacent_pieces(self):
        path = self.folder / "CITY-wide.png"
        Image.new("RGB", (397, 480), "red").save(path)
        Image.new("RGB", (243, 480), "yellow").save(self.images / "POSTCARD-wide.png")
        Image.new("RGB", (640, 480), "blue").save(self.folder / "BASE-wide.png")
        joined = postcards.open_art(path)
        self.assertEqual(joined.getpixel((0, 0)), (255, 255, 0))
        self.assertEqual(joined.getpixel((639, 0)), (255, 0, 0))
        self.assertEqual(postcards.open_art(self.images / "POSTCARD-wide.png").getpixel((639, 0)), (0, 0, 0))

    def test_full_postcard_base_is_rejected(self):
        path = self.folder / "CITY-wide.png"
        Image.new("RGB", (397, 480), "red").save(path)
        Image.new("RGB", (640, 480), "yellow").save(self.images / "POSTCARD-wide.png")
        Image.new("RGB", (640, 480), "blue").save(self.folder / "BASE-wide.png")
        self.assertIsNone(postcards.base_for(path))
        with self.assertRaisesRegex(SystemExit, "missing postcard left"):
            postcards.open_art(path)
        with self.assertRaisesRegex(SystemExit, "not a full-screen base"):
            postcards.compose(Image.new("RGB", (640, 480)), postcards.load(path), "POSTCARD")

    def test_legacy_postcard_base_cannot_supply_missing_left(self):
        path = self.folder / "CITY-wide.png"
        Image.new("RGB", (397, 480), "red").save(path)
        Image.new("RGB", (640, 480), "blue").save(self.folder / "BASE-wide.png")
        self.assertIsNone(postcards.base_for(path))
        with self.assertRaisesRegex(SystemExit, "missing postcard left"):
            postcards.open_art(path)

    def test_full_images_are_unchanged(self):
        self.fixture()
        Image.new("RGB", (243, 480), "blue").save(self.images / "POSTCARD-wide.png")
        path = self.folder / "CITY-wide.png"
        self.assertEqual(postcards.differing(postcards.open_art(path), postcards.load(path))[0], 0)

    def test_street_overlay_is_unchanged(self):
        folder = self.images / "STREET"
        folder.mkdir()
        Image.new("RGB", (640, 480), "yellow").save(self.images / "STREET-wide.png")
        path = folder / "KLUB-wide.png"
        Image.new("RGBA", (258, 250), (255, 0, 0, 128)).save(path)
        image = postcards.open_art(path)
        self.assertEqual(image.size, (640, 480))
        self.assertEqual(image.getpixel((145, 230)), (255, 255, 0))
        self.assertEqual(image.getpixel((146, 230)), (255, 127, 0))
        self.assertEqual(image.getpixel((404, 230)), (255, 255, 0))

    def test_prepared_save_crop_and_compare_match(self):
        self.fixture((1672, 941))
        path = self.folder / "CITY-wide.png"
        before = savescreen.make(path, savescreen.POSTCARD)
        self.split()
        self.assertEqual(postcards.differing(before, savescreen.make(path, savescreen.POSTCARD))[0], 0)
        target = self.data / "compare.png"
        self.assertTrue(artcompare.compose_detail(path, target))
        self.assertEqual(postcards.differing(postcards.load(target), postcards.open_art(path))[0], 0)
        self.assertIn("POSTCARD-JOINED", artcompare.SKIP_DIRS)

    def test_bad_split_never_changes_inputs(self):
        self.fixture()
        Image.new("RGB", (700, 480), "blue").save(self.folder / "BAD-wide.png")
        before = {p.name: p.read_bytes() for p in self.folder.iterdir()}
        with self.assertRaises(SystemExit):
            self.split()
        self.assertEqual(before, {p.name: p.read_bytes() for p in self.folder.iterdir()})
        self.assertFalse((self.images / postcards.BACKUP).exists())

    def test_repeated_split_and_missing_references_fail(self):
        self.fixture()
        self.split()
        with self.assertRaises(SystemExit):
            self.split()
        (self.folder / "QCITY-wide.png").unlink()
        with self.assertRaises(SystemExit):
            self.check()

    def street_fixture(self, size=(1672, 941), boxes=((555, 518, 669, 656), (875, 521, 977, 827))):
        folder = self.images / "STREET"
        folder.mkdir()
        base = Image.new("RGB", size, (1, 2, 3))
        base.save(self.images / "STREET-wide.png")
        for name, box, color in zip(("Klub", "Olley"), boxes, ((250, 30, 40), (30, 240, 50))):
            image = base.copy()
            image.paste(color, box)
            image.save(folder / (name + "-lit.png"))
        return folder

    def split_street(self, out=None):
        with contextlib.redirect_stdout(io.StringIO()):
            postcards.cmd_split_street(argparse.Namespace(data=self.data, out=out, oxipng=None))

    def check_street(self, data=None):
        with contextlib.redirect_stdout(io.StringIO()):
            postcards.cmd_check(argparse.Namespace(data=data or self.data, full=None, folder="STREET"))

    def test_exact_street_regions_and_reconstruction(self):
        folder = self.street_fixture()
        base = (self.images / "STREET-wide.png").read_bytes()
        originals = {p.name: postcards.load(p) for p in folder.iterdir()}
        self.split_street()
        self.assertEqual(base, (self.images / "STREET-wide.png").read_bytes())
        self.assertEqual(postcards.load(folder / "Klub-lit.png").size, (114, 138))
        self.assertEqual(postcards.load(folder / "Olley-lit.png").size, (102, 306))
        self.assertEqual((folder / "Klub-lit.rect").read_text(), "RR95_REGION 1 555 518 1672 941\n")
        for name, original in originals.items():
            self.assertEqual(postcards.differing(postcards.open_art(folder / name), original)[0], 0)
        self.check_street()
        with self.assertRaises(SystemExit):
            self.split_street()

    def test_wide_shaped_patch_and_compare(self):
        folder = self.street_fixture((64, 48), ((20, 15, 45, 20), (52, 28, 59, 45)))
        original = postcards.load(folder / "Klub-lit.png")
        self.split_street()
        self.assertEqual(postcards.load(folder / "Klub-lit.png").size, (25, 5))
        self.assertEqual(postcards.differing(postcards.open_art(folder / "Klub-lit.png"), original)[0], 0)
        target = self.data / "compare-street.png"
        self.assertTrue(artcompare.compose_detail(folder / "Klub-lit.png", target))
        self.assertEqual(postcards.differing(postcards.load(target), original)[0], 0)
        self.check_street()

    def test_shared_street_pixels_are_transparent(self):
        folder = self.street_fixture((64, 48), ((20, 15, 45, 20), (52, 28, 59, 45)))
        path = folder / "Klub-lit.png"
        image = postcards.load(path)
        image.putpixel((30, 17), (1, 2, 3))
        image.save(path)
        self.split_street()
        patch = postcards.load(path)
        self.assertEqual(patch.getpixel((10, 2)), (0, 0, 0, 0))
        self.assertEqual(patch.getpixel((0, 0)), (250, 30, 40, 255))
        self.assertEqual(postcards.differing(postcards.open_art(path), image)[0], 0)
        self.check_street()

    def test_street_out_and_wrong_region_canvas(self):
        folder = self.street_fixture()
        original = (folder / "Klub-lit.png").read_bytes()
        out = self.data / "street-output" / "IMAGES"
        self.split_street(out)
        self.assertEqual((folder / "Klub-lit.png").read_bytes(), original)
        self.check_street(out.parent)
        patch = out / "STREET/Klub-lit.png"
        for value in ("RR95_REGION 2 555 518 1672 941\n", "RR95_REGION 1 555 518 1672 940\n",
                      "RR95_REGION 1 1600 518 1672 941\n", "bad region\n"):
            patch.with_suffix(".rect").write_text(value)
            with self.assertRaises(SystemExit):
                postcards.open_art(patch)
        patch.with_suffix(".rect").write_text("RR95_REGION 1 555 518 1672 941\n")
        (out / "STREET-wide.png").unlink()
        with self.assertRaisesRegex(SystemExit, "missing Street region base"):
            postcards.open_art(patch)

    def test_street_region_uses_root_not_legacy_base(self):
        folder = self.street_fixture()
        self.split_street()
        Image.new("RGB", (1672, 941), "yellow").save(folder / "BASE-wide.png")
        self.check_street()

    def test_identical_street_scene_is_a_noop_patch(self):
        folder = self.street_fixture((64, 48), ((0, 0, 1, 1), (0, 0, 1, 1)))
        base = postcards.load(self.images / "STREET-wide.png")
        base.save(folder / "Klub-lit.png")
        self.split_street()
        self.assertEqual(postcards.load(folder / "Klub-lit.png").size, (1, 1))
        self.assertEqual(postcards.differing(postcards.open_art(folder / "Klub-lit.png"), base)[0], 0)
        self.check_street()

    def test_street_bad_input_is_not_modified(self):
        folder = self.street_fixture()
        Image.new("RGB", (64, 48), "yellow").save(folder / "Klub-lit.png")
        before = {p.name: p.read_bytes() for p in folder.iterdir()}
        with self.assertRaises(SystemExit):
            self.split_street()
        self.assertEqual(before, {p.name: p.read_bytes() for p in folder.iterdir()})
        self.assertFalse((self.images / "STREET-originals.zip").exists())

    def restroom_fixture(self, size=(992, 941), left_size=(680, 941)):
        Image.new("RGB", left_size, "yellow").save(self.images / "POSTCARD-wide.png")
        for index, name in enumerate(("RESTB", "REST2", "REST3", "REST4", "RESTA", "REST6")):
            image = Image.new("RGB", size, (index * 40, 20, 30))
            image.putpixel((0, 0), (1, 2, 3))
            image.putpixel((size[0] - 1, size[1] - 1), (4, 5, 6))
            image.save(self.folder / (name + postcards.SUFFIX))

    def test_restroom_sections_keep_installed_dimensions(self):
        for size, left_size in (((992, 941), (680, 941)), ((397, 480), (243, 480))):
            with self.subTest(size=size):
                self.restroom_fixture(size, left_size)
                Image.new("RGB", (1672, 941), "blue").save(self.folder / "BASE-wide.png")
                cards = postcards.restroom_cards(self.folder)
                self.assertEqual({image.size for image in cards.values()}, {size})
                for name in ("RESTB", "REST2", "REST3", "REST4", "RESTA", "REST6"):
                    path = self.folder / (name + postcards.SUFFIX)
                    joined = postcards.open_art(path)
                    self.assertEqual(joined.size, (left_size[0] + size[0], size[1]))
                    self.assertEqual(joined.getpixel((left_size[0] - 1, 0)), (255, 255, 0))
                    self.assertEqual(joined.getpixel((left_size[0], 0)), (1, 2, 3))
                    self.assertEqual(postcards.differing(joined.crop((left_size[0], 0, joined.width, joined.height)),
                                                        postcards.load(path))[0], 0)

    def test_restroom_rejects_old_full_base_and_missing_left(self):
        self.restroom_fixture()
        Image.new("RGB", (1672, 941), "blue").save(self.folder / "BASE-wide.png")
        for present in (True, False):
            with self.subTest(full_base=present):
                left = self.images / "POSTCARD-wide.png"
                if present:
                    Image.new("RGB", (1672, 941), "yellow").save(left)
                else:
                    left.unlink()
                with self.assertRaisesRegex(SystemExit, "missing postcard left"):
                    postcards.restroom_cards(self.folder)

    def test_restroom_invalid_sections_do_not_write_output(self):
        for size, left_size, error in (((992, 941), (680, 940), "same height"),
                                      ((1672, 941), (680, 941), "full picture")):
            with self.subTest(size=size, left_size=left_size):
                self.restroom_fixture(size, left_size)
                before = {p.name: p.read_bytes() for p in self.folder.iterdir()}
                out = self.data / "restroom-output"
                with self.assertRaisesRegex(SystemExit, error):
                    postcards.cmd_restroom(argparse.Namespace(data=self.data, game=self.data, out=out, oxipng=None))
                self.assertEqual(before, {p.name: p.read_bytes() for p in self.folder.iterdir()})
                self.assertFalse(out.exists())

    def test_restroom_mismatched_templates_are_not_resized(self):
        self.restroom_fixture()
        Image.new("RGB", (783, 941), "red").save(self.folder / "RESTA-wide.png")
        with self.assertRaisesRegex(SystemExit, "RESTA and RESTB are not the same size"):
            postcards.restroom_cards(self.folder)
        self.assertEqual(postcards.load(self.folder / "RESTA-wide.png").size, (783, 941))

    @unittest.skipUnless(np is not None, "numpy is required for restroom generation tests")
    def test_restroom_generated_files_match_templates_and_preserve_inputs(self):
        self.restroom_fixture()
        before = {p.name: p.read_bytes() for p in self.folder.iterdir()}
        game = self.data / "game" / "IMAGES"
        for folder in (game / "POSTCARD", game / "RESTROOM", self.images / "RESTROOM"):
            folder.mkdir(parents=True)
        for name in postcards.RESTROOM_PHOTOS:
            Image.new("RGB", (397, 480), "red").save(game / "POSTCARD" / (name + ".RRI"), "JPEG")
        for n in range(1, 7):
            Image.new("RGB", (640, 480), "red").save(game / "RESTROOM" / f"REST{n}.RRI", "JPEG")
            Image.new("RGB", (1672, 941), "red").save(self.images / "RESTROOM" / f"REST{n}-wide.png")
        out = self.data / "restroom-output"
        args = argparse.Namespace(data=self.data, game=game.parent, out=out, oxipng=None)
        def read(cv2, numpy, path):
            return np.asarray(postcards.load(path).convert("RGB"))[..., ::-1].copy()
        def build(cv2, numpy, label, cards, pictures):
            return {n: cards["RESTB"].copy() for n in postcards.RESTROOM_NEW}
        with patch.object(postcards, "restroom_tools", return_value=(None, np)), \
                patch.object(postcards, "read_bgr", side_effect=read), \
                patch.object(postcards, "restroom_set", side_effect=build), \
                contextlib.redirect_stdout(io.StringIO()):
            def wrong_size(cv2, numpy, label, cards, pictures):
                made = build(cv2, numpy, label, cards, pictures)
                if label == "HD":
                    made[2] = made[2][:, :783]
                return made
            with patch.object(postcards, "restroom_set", side_effect=wrong_size), \
                    self.assertRaisesRegex(SystemExit, "expected .*992.* got .*783"):
                postcards.cmd_restroom(args)
            self.assertFalse(out.exists())
            self.assertEqual(before, {p.name: p.read_bytes() for p in self.folder.iterdir()})
            postcards.cmd_restroom(args)
        self.assertEqual(len(list(out.iterdir())), 8)
        for n in postcards.RESTROOM_NEW:
            self.assertEqual(postcards.load(out / f"REST{n}.RRI").size, (397, 480))
            generated = postcards.load(out / f"REST{n}-wide.png")
            self.assertEqual(generated.size, (992, 941))
            self.assertEqual(postcards.differing(generated, postcards.load(self.folder / "RESTB-wide.png"))[0], 0)
        self.assertEqual(before, {p.name: p.read_bytes() for p in self.folder.iterdir()})

    def test_empty_check_fails(self):
        full = self.data / "full"
        full.mkdir()
        with self.assertRaises(SystemExit):
            self.check(full=full)


if __name__ == "__main__":
    unittest.main()

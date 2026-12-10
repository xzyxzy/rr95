import json
from pathlib import Path
import tempfile
import unittest

from scripts import prepare_native_sources as native


class NativeSourceTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name).resolve()
        self.compiler = self.root / "build/compiler_sources"
        self.output = self.compiler / "native"
        for relative in ("src/game", "src/compat", "src/features", "tests", "build/compiler_sources/views"):
            (self.root / relative).mkdir(parents=True, exist_ok=True)
        self.header = self.root / "src/game/BASE.H"
        self.header.write_bytes(b"// caf\xe9\r\nenum { NativeWidth = 4 };\r\n")
        (self.root / "src/game/OWNER.C").write_text('#include "BASE.H"\nint Target(void) { return NativeWidth; }\n')
        (self.root / "src/compat/bridge.h").write_text('#include "../game/BASE.H"\n')
        (self.root / "src/features/feature.c").write_text(
            '/*\n#include "../game/BASE.H"\n*/\n#include "../game/BASE.H"\n'
            'const char *text = "BASE.H";\n')
        (self.root / "tests/test.c").write_text('#include "../src/game/BASE.H"\n')
        self.spec = self.root / "src/compat/x64_layouts.json"
        self.edits = {"src/game/BASE.H": [{"old": "NativeWidth = 4", "new": "NativeWidth = 8", "count": 1}]}
        self.write_spec()

    def write_spec(self):
        self.spec.write_text(json.dumps(self.edits))

    def prepare(self):
        return native.prepare(self.root, self.compiler, self.output)

    def snapshot(self, directory):
        return {p.relative_to(directory).as_posix(): p.read_bytes() for p in directory.rglob("*") if p.is_file()}

    def test_layout_and_include_changes_keep_original_bytes(self):
        before = self.snapshot(self.root / "src")
        sources = self.prepare()
        self.assertEqual(self.snapshot(self.root / "src"), before)
        header = (self.output / "src/game/BASE.H").read_bytes()
        self.assertIn(b"caf\xe9\r\n", header)
        self.assertIn(b"NativeWidth = 8", header)
        replacement = (self.output / "src/game/BASE.H").as_posix()
        feature = (self.output / "src/features/feature.c").read_text()
        self.assertIn(f'#include "{replacement}"', feature)
        self.assertIn('/*\n#include "../game/BASE.H"\n*/', feature)
        self.assertIn('const char *text = "BASE.H";', feature)
        self.assertIn(f'#include "{replacement}"', (self.output / "tests/test.c").read_text())
        self.assertIn(self.root / "src/game/OWNER.C", sources)
        self.assertIn("RR95_NATIVE_ORIGINALS", (self.output / "sources.cmake").read_text())

    def test_external_relative_headers_keep_their_original_location(self):
        external = self.root / "third_party/library.h"
        external.parent.mkdir()
        external.write_bytes(b"// unchanged external header\n")
        source = self.root / "src/features/feature.c"
        source.write_text('#include "../../third_party/library.h"\n')
        self.prepare()
        view = (self.output / "src/features/feature.c").read_text()
        self.assertIn(f'#include "{external.as_posix()}"', view)
        self.assertEqual(external.read_bytes(), b"// unchanged external header\n")

    def test_projected_owner_and_compatibility_header_resolution(self):
        owner = self.root / "src/game/OWNER.C"
        view = self.compiler / "views/OWNER.C"
        view.write_text('#include "bridge.h"\n#line 1 "original"\n' + owner.read_text())
        sources = self.prepare()
        output = sources[view.resolve()].read_text()
        self.assertIn((self.output / "src/compat/bridge.h").as_posix(), output)
        self.assertIn((self.output / "src/game/BASE.H").as_posix(), output)
        self.assertIn('#line 1 "original"', output)

    def test_selected_function_views_keep_only_applicable_layout_edits(self):
        self.edits["src/game/OWNER.C"] = [{"old": "return NativeWidth;", "new": "return NativeWidth + 1;", "count": 1}]
        self.write_spec()
        folder = self.compiler / "test_views_pool"
        folder.mkdir()
        (folder / "OWNER.C").write_text((self.root / "src/game/OWNER.C").read_text())
        self.prepare()
        view = (self.output / "test_views_pool/OWNER.C").read_text()
        self.assertIn("return NativeWidth + 1;", view)
        (folder / "OWNER.C").write_text('#include "BASE.H"\n')
        self.prepare()
        self.assertNotIn("return NativeWidth", (self.output / "test_views_pool/OWNER.C").read_text())

    def test_multiline_selected_edits_preserve_crlf(self):
        owner = self.root / "src/game/OWNER.C"
        original = b'int Target(void) {\r\n    int value = 4;\r\n    return value;\r\n}\r\n'
        owner.write_bytes(original)
        self.edits["src/game/OWNER.C"] = [
            {"old": "int value = 4;\n    return value;",
             "new": "int value = 8;\n    return value;", "count": 1}]
        self.write_spec()
        selected = self.compiler / "test_views_course_runtime"
        selected.mkdir()
        (selected / "OWNER.C").write_bytes(original)
        sources = self.prepare()
        for path in (sources[owner.resolve()], self.output / "test_views_course_runtime/OWNER.C"):
            self.assertIn(b'int value = 8;\r\n    return value;', path.read_bytes())
        self.assertEqual(owner.read_bytes(), original)
        before = self.snapshot(self.output)
        (selected / "OWNER.C").write_bytes(original + original)
        with self.assertRaisesRegex(native.PreparationFailure, "native test-view drift"):
            self.prepare()
        self.assertEqual(self.snapshot(self.output), before)

    def test_native_include_edits_preserve_comments_and_projected_views(self):
        owner = self.root / "src/game/OWNER.C"
        original = ('/*\n#include "BASE.H"\n*/\n'
                    'const char *text = "#include \\\"BASE.H\\\"";\n'
                    '#include "BASE.H"\nint Target(void) { return NativeWidth; }\n')
        owner.write_text(original)
        bridge = self.root / "src/compat/bridge.h"
        self.edits["src/game/OWNER.C"] = [
            {"old": '#include "BASE.H"', "new": '#include "bridge.h"', "count": 1}]
        self.write_spec()
        projected = self.compiler / "views/OWNER.C"
        projected.write_text(original)
        selected = self.compiler / "test_views_codec"
        selected.mkdir()
        (selected / "OWNER.C").write_text(original)
        sources = self.prepare()
        for path in (sources[owner.resolve()], sources[projected.resolve()],
                     self.output / "test_views_codec/OWNER.C"):
            view = path.read_text()
            self.assertIn((self.output / "src/compat/bridge.h").as_posix(), view)
            self.assertIn('/*\n#include "BASE.H"\n*/', view)
            self.assertIn('const char *text = "#include \\\"BASE.H\\\"";', view)
        self.assertEqual(owner.read_text(), original)
        self.assertIn("BASE.H", bridge.read_text())

    def test_native_packing_edit_leaves_comments_and_original_untouched(self):
        original = (b'// #pragma pack(push, 1)\r\n#pragma pack(push, 1)\r\n'
                    b'typedef struct { void *pointer; } Packed;\r\n#pragma pack(pop)\r\n')
        self.header.write_bytes(original)
        self.edits = {"src/game/BASE.H": [
            {"old": "#pragma pack(push, 1)", "new": "#pragma pack(push, 8)", "count": 1}]}
        self.write_spec()
        self.prepare()
        view = (self.output / "src/game/BASE.H").read_bytes()
        self.assertIn(b'// #pragma pack(push, 1)\r\n#pragma pack(push, 8)\r\n', view)
        self.assertIn(b'#pragma pack(pop)\r\n', view)
        self.assertEqual(self.header.read_bytes(), original)

    def test_native_record_macros_mask_comments_and_literals(self):
        original = ('#define ENTITY_FIELDS \\\n'
                    '    DWORD pointer_slot; /* DWORD pointer_slot; */ \\\n'
                    '    const char *label;\n'
                    'const char *label = "DWORD pointer_slot;";\n')
        self.header.write_text(original)
        self.edits = {"src/game/BASE.H": [
            {"old": "DWORD pointer_slot;", "new": "void *pointer_slot;", "count": 1}]}
        self.write_spec()
        self.prepare()
        view = (self.output / "src/game/BASE.H").read_text()
        self.assertIn('    void *pointer_slot; /* DWORD pointer_slot; */ \\\n', view)
        self.assertIn('const char *label = "DWORD pointer_slot;";', view)
        self.assertEqual(self.header.read_text(), original)

    def test_injected_headers_reach_owner_and_selected_function_views(self):
        self.edits["src/game/OWNER.C"] = {"headers": ["bridge.h"], "edits": []}
        self.write_spec()
        owner = self.root / "src/game/OWNER.C"
        original = owner.read_bytes()
        projected = self.compiler / "views/OWNER.C"
        projected.write_bytes(original)
        selected = self.compiler / "test_views_entity_runtime"
        selected.mkdir()
        (selected / "OWNER.C").write_bytes(original)
        sources = self.prepare()
        prefix = (f'#include "{(self.output / "src/compat/bridge.h").as_posix()}"\n'
                  f'#line 1 "{owner.as_posix()}"\n')
        for path in (sources[owner.resolve()], sources[projected.resolve()],
                     self.output / "test_views_entity_runtime/OWNER.C"):
            self.assertTrue(path.read_text().startswith(prefix))
        self.assertEqual(owner.read_bytes(), original)

    def test_invalid_injected_headers_leave_previous_output_unchanged(self):
        self.prepare()
        before = self.snapshot(self.output)
        for headers in (["missing.h"], ["../bridge.h"], ["bridge.h", "bridge.h"], "bridge.h"):
            with self.subTest(headers=headers):
                self.edits["src/game/OWNER.C"] = {"headers": headers, "edits": []}
                self.write_spec()
                with self.assertRaisesRegex(native.PreparationFailure, "native layout headers"):
                    self.prepare()
                self.assertEqual(self.snapshot(self.output), before)

    def test_selected_function_layout_drift_leaves_previous_output_unchanged(self):
        self.edits["src/game/OWNER.C"] = [
            {"old": "return NativeWidth;", "new": "return NativeWidth + 1;", "count": 1}]
        self.write_spec()
        selected = self.compiler / "test_views_entity_runtime"
        selected.mkdir()
        view = selected / "OWNER.C"
        original = (self.root / "src/game/OWNER.C").read_text()
        view.write_text(original)
        self.prepare()
        before = self.snapshot(self.output)
        view.write_text(original + 'int Extra(void) { return NativeWidth; }\n')
        with self.assertRaisesRegex(native.PreparationFailure, "native test-view drift"):
            self.prepare()
        self.assertEqual(self.snapshot(self.output), before)

    def test_drift_is_rejected_before_any_output_is_changed(self):
        self.prepare()
        before = self.snapshot(self.output)
        self.edits["src/game/BASE.H"][0]["old"] = "NativeWidth = 99"
        self.write_spec()
        with self.assertRaisesRegex(native.PreparationFailure, "adaptation drift"):
            self.prepare()
        self.assertEqual(self.snapshot(self.output), before)

    def test_only_previously_generated_stale_files_are_removed(self):
        old = self.root / "src/game/OLD.H"
        old.write_text("int old;\n")
        self.prepare()
        marker = self.output / "local-note.txt"
        marker.write_text("keep this")
        old.unlink()
        self.prepare()
        self.assertFalse((self.output / "src/game/OLD.H").exists())
        self.assertEqual(marker.read_text(), "keep this")

    def test_native_views_cannot_overwrite_source_trees(self):
        for output in (self.root, self.root / "src", self.root / "tests/native", self.compiler):
            with self.subTest(output=output), self.assertRaises(native.PreparationFailure):
                native.prepare(self.root, self.compiler, output)

    def test_unsafe_stale_manifest_is_rejected(self):
        self.prepare()
        marker = self.root / "keep.txt"
        marker.write_text("keep this")
        (self.output / ".native-manifest.json").write_text('["../../../keep.txt"]')
        with self.assertRaisesRegex(native.PreparationFailure, "stale native-view"):
            self.prepare()
        self.assertEqual(marker.read_text(), "keep this")

    def test_invalid_layout_registry_is_rejected(self):
        for edits in ({"../outside.h": [{"old": "a", "new": "b", "count": 1}]},
                      {"src/game/BASE.H": [{"old": "NativeWidth", "new": "x\ny", "count": 1}]},
                      {"src/game/BASE.H": [{"old": "NativeWidth", "new": "x", "count": True}]}):
            with self.subTest(edits=edits), self.assertRaises(native.PreparationFailure):
                self.spec.write_text(json.dumps(edits))
                self.prepare()


if __name__ == "__main__":
    unittest.main()

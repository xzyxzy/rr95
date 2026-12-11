from pathlib import Path
import tempfile
import unittest

from scripts import game_functions as functions

PROJECT = Path(__file__).resolve().parent.parent


class GameFunctionTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        (self.root / "src/game").mkdir(parents=True)
        (self.root / "cmake").mkdir()
        (self.root / "tests").mkdir()
        self.output = self.root / "build/game_functions"

    def sources(self, files):
        for name, text in files.items():
            path = self.root / "src/game" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode("latin-1"))
        text = ""
        for variable, suffix in (("RR95_GAME_C_SOURCES", ".C"), ("RR95_GAME_CXX_SOURCES", ".CPP")):
            names = [name for name in files if name.upper().endswith(suffix)]
            text += f"set({variable}\n" + "".join(f'    "${{RR95_GAME_DIR}}/{name}"\n' for name in names) + ")\n"
        (self.root / "cmake/game_sources.cmake").write_text(text)

    def groups(self, text):
        (self.root / "tests/game_functions.txt").write_text(text)

    def cut(self, arch="x86"):
        return functions.prepare(self.root, self.output, arch)

    def copy(self, group, name):
        return (self.output / group / name).read_bytes().decode("latin-1")

    def test_copies_keep_selected_bodies_context_and_line_numbers(self):
        text = ("#include \"OWNER.H\"\r\nint g_nCount;\r\n"
                "int Unwanted(void) { return Missing(); }\r\n"
                "int Keeper(int n)\r\n{\r\n    return n + g_nCount;\r\n}\r\n")
        self.sources({"OWNER.C": text, "OTHER.C": "int other;\n"})
        self.groups("behavior: Keeper\n")
        owners, _ = self.cut()
        self.assertEqual(owners, {"Keeper": "OWNER.C"})
        view = self.copy("behavior", "OWNER.C")
        self.assertTrue(view.startswith('#line 1 "'))
        body = view.split("\n", 1)[1]
        self.assertEqual(body.count("\n"), text.count("\n"))
        self.assertEqual([d["name"] for d in functions.definitions(body)], ["Keeper"])
        self.assertIn("int Keeper(int n)\r\n{\r\n    return n + g_nCount;\r\n}", body)
        self.assertIn('#include "OWNER.H"', body)
        self.assertNotIn("Missing", body)
        self.assertFalse((self.output / "behavior/OTHER.C").exists())
        cmake = (self.output / "sources.cmake").read_text()
        self.assertIn("set(RR95_BEHAVIOR_C_SOURCES", cmake)
        self.assertIn("PROPERTIES LANGUAGE C INCLUDE_DIRECTORIES", cmake)

    def test_win64_blocks_are_resolved_for_each_architecture(self):
        text = ("#if defined(_WIN64)\n#include \"native.h\"\n#endif\n"
                "#if defined(_WIN64)\nstatic long long Keeper(long long n)\n#else\nstatic int Keeper(int n)\n#endif\n"
                "{\n#if defined(_WIN64)\n    (void)n;\n#else\n    if (n) {\n#endif\n    return 1;\n"
                "#if !defined(_WIN64)\n    }\n    return 0;\n#endif\n}\n"
                "#if !defined(_WIN64)\nint OnlyX86(void) { return Other(); }\n#endif\n"
                "#ifdef KEEP\nint Kept(void) { return 2; }\n#endif\n")
        self.sources({"OWNER.C": text})
        self.groups("behavior: Keeper\n")
        self.cut("x86")
        x86 = self.copy("behavior", "OWNER.C")
        self.cut("x64")
        x64 = self.copy("behavior", "OWNER.C")
        for view in (x86, x64):
            self.assertEqual(view.count("\n"), text.count("\n") + 1)
            self.assertNotIn("_WIN64", view)
            self.assertIn("#ifdef KEEP", view)
            self.assertEqual([d["name"] for d in functions.definitions(view)], ["Keeper"])
        self.assertIn("static int Keeper(int n)", x86)
        self.assertIn("if (n) {", x86)
        self.assertNotIn("native.h", x86)
        self.assertIn("static long long Keeper(long long n)", x64)
        self.assertIn('#include "native.h"', x64)
        self.assertNotIn("if (n)", x64)
        self.assertNotIn("OnlyX86", x64)

    def test_groups_stay_separate_and_follow_joins(self):
        text = "int Keeper(void) { return 1; }\nint Locale(void) { return 2; }\n"
        for name in ("FIRST.C", "JOINED.C"):
            self.sources({name: text})
            self.groups("behavior: Keeper\nlanguage: Locale\n")
            self.cut()
            self.assertEqual([d["name"] for d in functions.definitions(self.copy("behavior", name))], ["Keeper"])
            self.assertEqual([d["name"] for d in functions.definitions(self.copy("language", name))], ["Locale"])
            self.assertIn("set(RR95_LANGUAGE_TEST_SOURCES", (self.output / "sources.cmake").read_text())
            (self.root / "src/game" / name).unlink()
        self.assertFalse((self.output / "behavior/FIRST.C").exists())

    def test_missing_duplicate_and_malformed_inputs_are_refused(self):
        self.sources({"A.C": "int Keeper(void) { return 1; }\n", "B.C": "int Keeper(void) { return 2; }\n"})
        self.groups("behavior: Keeper\n")
        with self.assertRaisesRegex(functions.PreparationFailure, "duplicate"):
            self.cut()
        self.sources({"A.C": "int Other(void) { return 1; }\n"})
        (self.root / "src/game/B.C").unlink()
        self.sources({"A.C": "int Other(void) { return 1; }\n"})
        with self.assertRaisesRegex(functions.PreparationFailure, "missing"):
            self.cut()
        for listing in ("Keeper\n", "behavior Keeper\n", "language: Keeper\n", "behavior: Keeper Keeper\n"):
            with self.subTest(listing=listing):
                self.groups(listing)
                with self.assertRaises(functions.PreparationFailure):
                    self.cut()
        self.groups("behavior: Other\n")
        self.sources({"A.C": "#if defined(_WIN64)\n#elif X\n#endif\nint Other(void) { return 1; }\n"})
        with self.assertRaisesRegex(functions.PreparationFailure, "elif"):
            self.cut()
        self.sources({"A.C": "#if defined(_WIN64)\nint Other(void) { return 1; }\n"})
        with self.assertRaisesRegex(functions.PreparationFailure, "unterminated"):
            self.cut()
        with self.assertRaisesRegex(functions.PreparationFailure, "outside"):
            functions.prepare(self.root, self.root / "src/game/out", "x86")

    def test_prototypes_calls_strings_comments_macros_and_nested_braces(self):
        text = r'''#define OLD_BODY { __asm mov eax, eax } \
    + 1
// int Target(int n) { return 0; }
/* int Helper(int n) { return 0; } */
const char *label = "Target(0) { } \\\"";
int Target(int);
int Other(void) { return Target(1); }
int Target(int n)
{
    if (n) { n = 2; }
    return n;
}
static inline int Helper(int n) { char c = '}'; return n + c; }
'''
        found = functions.definitions(text)
        self.assertEqual([d["name"] for d in found], ["Other", "Target", "Helper"])
        self.assertEqual(len(functions.definitions(text, {"Target", "Helper"})), 2)
        for broken in ('int Target(void) {', '/* missing end', 'const char *s = "unterminated'):
            with self.subTest(text=broken), self.assertRaises(functions.PreparationFailure):
                functions.definitions(broken, {"Target"})

    def test_multiline_signatures_and_function_pointer_parameters(self):
        text = "int __fastcall\nTarget(\n int n, int (*callback)(int)\n)\n{ return callback(n); }\n"
        self.assertEqual([d["name"] for d in functions.definitions(text)], ["Target"])

    def test_latin1_bytes_and_jpeg_units(self):
        self.sources({"OWNER.C": "// \xe9\r\nint Keeper(void) { return 1; }\r\n",
                      "jpeg/JLIB.C": '#include "jinclude.h"\nint jl;\n',
                      "JUSE.C": '#include "jpeglib.h"\nint ju;\n'})
        self.groups("behavior: Keeper\n")
        self.cut()
        self.assertIn(b"// \xe9\r\n", (self.output / "behavior/OWNER.C").read_bytes())
        cmake = (self.output / "sources.cmake").read_text()
        library = cmake.split("set(RR95_JPEG_LIBRARY_C_SOURCES", 1)[1].split(")", 1)[0]
        units = cmake.split("set(RR95_JPEG_C_SOURCES", 1)[1].split(")", 1)[0]
        self.assertIn("jpeg/JLIB.C", library)
        self.assertNotIn("JUSE.C", library)
        self.assertIn("JUSE.C", units)
        self.sources({"OWNER.C": "int Keeper(void) { return 1; }\n", "JUSE.CPP": '#include "jpeglib.h"\n'})
        with self.assertRaisesRegex(functions.PreparationFailure, "C\\+\\+ JPEG"):
            self.cut()

    def test_every_listed_game_function_is_cut_for_both_architectures(self):
        for arch in ("x86", "x64"):
            with self.subTest(arch=arch):
                owners, copies = functions.prepare(PROJECT, self.root / arch, arch)
                listed = functions.read_groups(PROJECT / "tests/game_functions.txt")
                self.assertEqual(set(owners), set().union(*listed.values()))
                for group, files in copies.items():
                    for name, text in files.items():
                        names = {d["name"] for d in functions.definitions(text)}
                        self.assertLessEqual(names, listed[group], f"{group}/{name}")


if __name__ == "__main__":
    unittest.main()

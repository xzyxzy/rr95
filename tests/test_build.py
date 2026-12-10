import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from scripts import build


class BuildDriverTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.paths = {
            "mingw_root": str(self.root / "compiler32"),
            "sdl3_dir": str(self.root / "sdl32"),
            "cmake": str(self.root / "tools/cmake.exe"),
            "ninja": str(self.root / "tools/ninja.exe"),
        }
        self.environment = {
            "PATH": str(self.root / "tools"),
            "RR95_MINGW64_ROOT": str(self.root / "compiler64"),
            "SDL3_DIR": str(self.root / "sdl64"),
        }

    def run_build(self, arguments=(), paths=None, environment=None, tools=True):
        if paths is not None:
            (self.root / ".tools").mkdir(exist_ok=True)
            (self.root / ".tools/paths.json").write_text(json.dumps(paths), encoding="utf-8")
        found = lambda name: str(self.root / "system" / (name + ".exe")) if tools else None
        with (patch.object(build, "ROOT", self.root),
              patch.object(sys, "argv", ["build.py", *arguments]),
              patch.dict(os.environ, environment if environment is not None else self.environment, clear=True),
              patch.object(build.shutil, "which", side_effect=found),
              patch.object(build.subprocess, "run") as run):
            build.main()
        return run.call_args_list

    def test_x64_works_without_x86_setup(self):
        calls = self.run_build(["--arch", "x64", "--target", "rr95_portability_checks"])
        configure = calls[0].args[0]
        self.assertEqual(configure[0], str(self.root / "system/cmake.exe"))
        self.assertIn(f"-DCMAKE_MAKE_PROGRAM={self.root / 'system/ninja.exe'}", configure)
        self.assertIn("-DRR95_ARCH=x64", configure)
        self.assertIn(f"-DCMAKE_TOOLCHAIN_FILE={self.root / 'cmake/toolchains/mingw-x86_64.cmake'}", configure)
        self.assertIn(f"-DRR95_MINGW_ROOT={self.environment['RR95_MINGW64_ROOT']}", configure)
        self.assertIn(f"-DSDL3_DIR={self.environment['SDL3_DIR']}", configure)
        self.assertIn(f"-DPython3_EXECUTABLE={sys.executable}", configure)
        self.assertEqual(calls[1].args[0][2], str(self.root / "build/x64/debug"))
        self.assertEqual(len(calls), 2)

    def test_x64_does_not_reuse_x86_compiler_or_sdl(self):
        calls = self.run_build(["--arch", "x64", "--config", "Release"], paths=self.paths)
        configure = calls[0].args[0]
        self.assertEqual(configure[0], self.paths["cmake"])
        self.assertNotIn(f"-DRR95_MINGW_ROOT={self.paths['mingw_root']}", configure)
        self.assertNotIn(f"-DSDL3_DIR={self.paths['sdl3_dir']}", configure)
        self.assertIn(str(self.root / "build/x64/release"), configure)
        expected_path = str(Path(self.environment["RR95_MINGW64_ROOT"]) / "bin") + os.pathsep
        self.assertTrue(calls[0].kwargs["env"]["PATH"].startswith(expected_path))
        self.assertEqual(calls[2].args[0][0], str(Path(self.paths["cmake"]).with_name("ctest.exe")))
        self.assertIn(str(self.root / "build/x64/release"), calls[2].args[0])

    def test_x64_uses_project_local_tools_without_environment_overrides(self):
        paths = dict(self.paths, mingw64_root=str(self.root / "local64"),
                     sdl3_x64_dir=str(self.root / "localsdl64"))
        calls = self.run_build(["--arch", "x64"], paths=paths, environment={})
        configure = calls[0].args[0]
        self.assertIn(f"-DRR95_MINGW_ROOT={paths['mingw64_root']}", configure)
        self.assertIn(f"-DSDL3_DIR={paths['sdl3_x64_dir']}", configure)
        self.assertNotIn(f"-DRR95_MINGW_ROOT={paths['mingw_root']}", configure)
        self.assertTrue(calls[0].kwargs["env"]["PATH"].startswith(
            str(Path(paths["mingw64_root"]) / "bin") + os.pathsep))

    def test_x64_environment_overrides_project_local_tools(self):
        paths = dict(self.paths, mingw64_root=str(self.root / "local64"),
                     sdl3_x64_dir=str(self.root / "localsdl64"))
        calls = self.run_build(["--arch", "x64"], paths=paths)
        configure = calls[0].args[0]
        self.assertIn(f"-DRR95_MINGW_ROOT={self.environment['RR95_MINGW64_ROOT']}", configure)
        self.assertIn(f"-DSDL3_DIR={self.environment['SDL3_DIR']}", configure)

    def test_x64_supports_independent_environment_overrides(self):
        paths = dict(self.paths, mingw64_root=str(self.root / "local64"),
                     sdl3_x64_dir=str(self.root / "localsdl64"))
        for key, cmake_key, local_key in (("RR95_MINGW64_ROOT", "RR95_MINGW_ROOT", "sdl3_x64_dir"),
                                           ("SDL3_DIR", "SDL3_DIR", "mingw64_root")):
            with self.subTest(override=key):
                calls = self.run_build(["--arch", "x64"], paths=paths,
                                       environment={key: self.environment[key]})
                configure = calls[0].args[0]
                self.assertIn(f"-D{cmake_key}={self.environment[key]}", configure)
                other_key = "SDL3_DIR" if key == "RR95_MINGW64_ROOT" else "RR95_MINGW_ROOT"
                self.assertIn(f"-D{other_key}={paths[local_key]}", configure)

    def test_x64_rejects_an_x86_only_local_setup_without_overrides(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
            self.run_build(["--arch", "x64"], paths=self.paths, environment={})
        self.assertEqual(failure.exception.code, 2)

    def test_x86_ignores_x64_only_setup(self):
        paths = {key: value for key, value in self.paths.items() if key in ("cmake", "ninja")}
        paths.update(mingw64_root=str(self.root / "local64"), sdl3_x64_dir=str(self.root / "localsdl64"))
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
            self.run_build(paths=paths, environment={})
        self.assertEqual(failure.exception.code, 2)

    def test_x86_remains_default_with_original_output_path(self):
        calls = self.run_build(["--config", "Release"], paths=self.paths)
        configure = calls[0].args[0]
        self.assertIn("-DRR95_ARCH=x86", configure)
        self.assertIn(f"-DCMAKE_TOOLCHAIN_FILE={self.root / 'cmake/toolchains/mingw-i686.cmake'}", configure)
        self.assertIn(f"-DRR95_MINGW_ROOT={self.paths['mingw_root']}", configure)
        self.assertIn(f"-DSDL3_DIR={self.paths['sdl3_dir']}", configure)
        self.assertIn(str(self.root / "build/release"), configure)
        self.assertEqual(len(calls), 3)

    def test_explicit_targets_preserve_build_controls(self):
        calls = self.run_build(["--arch", "x64", "--keep-going", "--clean-first",
                                "--target", "rr95_contract_tests", "rr95_fixed_math_tests"])
        command = calls[1].args[0]
        self.assertIn("--clean-first", command)
        self.assertEqual(command[-6:], ["--target", "rr95_contract_tests", "rr95_fixed_math_tests", "--", "-k", "0"])
        self.assertEqual(len(calls), 2)

    def test_x86_requires_its_setup(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
            self.run_build()
        self.assertEqual(failure.exception.code, 2)

    def test_x64_requires_both_compiler_and_sdl(self):
        for missing in ("RR95_MINGW64_ROOT", "SDL3_DIR"):
            environment = dict(self.environment)
            del environment[missing]
            with self.subTest(missing=missing), contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
                self.run_build(["--arch", "x64"], environment=environment)
            self.assertEqual(failure.exception.code, 2)

    def test_missing_build_tools_report_an_argument_error(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
            self.run_build(["--arch", "x64"], tools=False)
        self.assertEqual(failure.exception.code, 2)


if __name__ == "__main__":
    unittest.main()

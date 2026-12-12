"""Fast packaging checks. These do not install software or modify file associations."""

import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import build_windows as build
import package_windows as package


class WindowsBuildTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name) / "编译 测试"
        self.directory.mkdir()
        self.version = build.project_version()

    def write_build(self):
        info = {"version": self.version, "tested": True, "sha256": {}}
        for name in (build.EXE, build.LIB):
            path = self.directory / name
            path.write_bytes(name.encode())
            info["sha256"][name] = build.sha256(path)
        (self.directory / build.RECORD).write_text(json.dumps(info), encoding="utf-8")
        return info

    def test_version_comes_from_cmake_and_fits_windows(self):
        with patch.object(build, "ROOT", self.directory):
            cmake = self.directory / "CMakeLists.txt"
            cmake.write_text("project(YYMarkdownReader VERSION 2.10.9 LANGUAGES CXX)")
            self.assertEqual(build.project_version(), "2.10.9")
            cmake.write_text("project(YYMarkdownReader VERSION 2.10.65536 LANGUAGES CXX)")
            with self.assertRaises(ValueError):
                build.project_version()

    def test_missing_or_stale_build_is_rejected(self):
        with self.assertRaises(FileNotFoundError):
            package.load_build(self.directory, self.version)
        info = self.write_build()
        self.assertEqual(package.load_build(self.directory, self.version), info)
        with self.assertRaises(ValueError):
            package.load_build(self.directory, "1.0.0" if self.version != "1.0.0" else "2.0.0")

    def test_changed_executable_or_render_library_is_rejected(self):
        for name in (build.EXE, build.LIB):
            with self.subTest(file=name):
                self.write_build()
                (self.directory / name).write_bytes(b"changed")
                with self.assertRaises(ValueError):
                    package.load_build(self.directory, self.version)

    def test_both_binary_versions_are_verified(self):
        for versions in ("1.2.3.0\n1.2.2.0\n", "1.2.2.0\n1.2.3.0\n"):
            with patch("subprocess.check_output", return_value=versions):
                with self.assertRaises(ValueError):
                    package.verify_version("pwsh", self.directory / build.EXE, "1.2.3")

    def test_installer_scope_matches_program_files(self):
        script = (build.ROOT / "scripts/windows.iss").read_text(encoding="utf-8")
        setup = script.split("[Setup]", 1)[1].split("[Tasks]", 1)[0].splitlines()
        self.assertIn("PrivilegesRequired=admin", setup)
        self.assertIn("ArchitecturesInstallIn64BitMode=x64compatible", setup)
        self.assertIn(r"DefaultDirName={commonpf64}\{#Product}", setup)
        self.assertIn(r"{commonprograms}\{#Product}", script)
        self.assertIn(r"{commondesktop}\{#Product}", script)
        registrations = [line for line in script.splitlines() if line.startswith("Root:")]
        self.assertTrue(registrations)
        self.assertTrue(all(line.startswith("Root: HKLM;") for line in registrations))
        self.assertIn("ms-settings:defaultapps?registeredAppMachine=", script)
        self.assertNotIn("UserChoice", script)


if __name__ == "__main__":
    unittest.main()

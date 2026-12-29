"""Tests für anvil_bump.py: `uv run --no-project python -I tools/test_anvil_bump.py` (7 Fälle, ohne Netz)."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anvil_bump as ab  # noqa: E402

ONE_LINE = "FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.1.0)\n"
MULTI = """include(FetchContent)
FetchContent_Declare(
  other
  GIT_REPOSITORY https://example.org/other.git
  GIT_TAG v9.9.9)
FetchContent_Declare(
  ANVIL
  GIT_REPOSITORY https://github.com/maluramichael/anvil.git
  GIT_TAG v0.1.0
  GIT_SHALLOW TRUE)
"""


class BumpTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)

    def tearDown(self):
        self.dir.cleanup()

    def write(self, text: str, name: str = "CMakeLists.txt") -> Path:
        p = self.root / name
        p.parent.mkdir(exist_ok=True)
        p.write_text(text, encoding="utf-8")
        return p

    def test_newest_compares_numbers_not_text(self):
        self.assertEqual(ab.newest(["v0.9.0", "v0.10.0", "v0.2.5", "nightly"]), "v0.10.0")
        with self.assertRaises(ValueError):
            ab.newest(["nightly"])

    def test_find_in_cmakelists_and_cmake_dir(self):
        self.write(ONE_LINE)
        self.assertEqual(ab.find_declaration(self.root)[1], "v0.1.0")
        (self.root / "CMakeLists.txt").write_text("project(x)\n")
        self.write(MULTI, "cmake/anvil.cmake")
        path, tag = ab.find_declaration(self.root)
        self.assertEqual((path.name, tag), ("anvil.cmake", "v0.1.0"))

    def test_set_tag_changes_only_the_anvil_tag(self):
        p = self.write(MULTI)
        self.assertEqual(ab.set_tag(p, "v0.2.0"), "v0.1.0")
        text = p.read_text()
        self.assertIn("GIT_TAG v9.9.9", text)
        self.assertIn("GIT_TAG v0.2.0\n  GIT_SHALLOW", text)
        self.assertEqual(text.count("v0.1.0"), 0)

    def test_missing_declaration_is_an_error(self):
        self.write("project(x)\n")
        with self.assertRaises(ValueError):
            ab.find_declaration(self.root)

    def test_failed_check_restores_the_old_tag(self):
        p = self.write(ONE_LINE)
        with mock.patch.object(ab, "remote_tags", return_value=["v0.1.0", "v0.2.0"]):
            code = ab.main(["--root", str(self.root), "--to", "latest", "--cmd", f"{sys.executable} -c \"raise SystemExit(3)\""])
        self.assertEqual(code, 1)
        self.assertIn("v0.1.0", p.read_text())

    def test_green_check_keeps_the_new_tag(self):
        p = self.write(ONE_LINE)
        with mock.patch.object(ab, "remote_tags", return_value=["v0.1.0", "v0.2.0"]):
            code = ab.main(["--root", str(self.root), "--to", "latest", "--cmd", f"{sys.executable} -c pass"])
        self.assertEqual(code, 0)
        self.assertIn("GIT_TAG v0.2.0", p.read_text())

    def test_unknown_tag_and_dry_run_change_nothing(self):
        p = self.write(ONE_LINE)
        with mock.patch.object(ab, "remote_tags", return_value=["v0.1.0", "v0.2.0"]):
            self.assertEqual(ab.main(["--root", str(self.root), "--to", "v7.0.0"]), 2)
            self.assertEqual(ab.main(["--root", str(self.root), "--to", "latest", "--dry-run"]), 0)
        self.assertEqual(p.read_text(), ONE_LINE)


if __name__ == "__main__":
    unittest.main()

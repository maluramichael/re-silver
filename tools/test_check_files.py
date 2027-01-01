"""uv run --no-project python -I tools/test_check_files.py

The same file in every game: it sets the block "Project" of check_files.py itself.
"""
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPT = Path(__file__).with_name("check_files.py")
spec = importlib.util.spec_from_file_location("check_files", SCRIPT)
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)

PLAIN = {"DATA": "", "BINARY_ALSO": "", "MAX_BYTES": 1_000_000, "ALLOWED": set(), "MAGIC_ALSO": (), "CODE_ALSO": rb"",
         "COMMENTS_MAY_CITE": False, "UTF16": False, "REBUILD": ""}


class Base(unittest.TestCase):
    def setUp(self):
        self.project()

    def project(self, **settings):
        patch = mock.patch.multiple(check, **{**PLAIN, **settings})
        patch.start()
        self.addCleanup(patch.stop)

    def refused(self, path, data=b"x"):
        self.assertIsNotNone(check.problem(path, data), path)

    def fine(self, path, data=b"x"):
        self.assertIsNone(check.problem(path, data), path)


class Fixed(Base):
    def test_refused(self):
        for path, data in [("a/GAME.EXE", b"x"), ("a.zip", b"x"), ("x.txt", b"MZ\x90"), ("x.md", b"PK\x03\x04"), ("notes", b"a\0b"),
                           ("big.png", b"x" * 1_000_001), ("a.cpp", b"int FUN_00401230();"), ("a.mm", b"int sub_401230();"),
                           ("a.h", b"undefined4 x;"), ("a.asm", b"call SUB_00401230"), ("a.cpp", b"// FUN_00401230\n")]:
            self.refused(path, data)

    def test_fine(self):
        for path, data in [("a.png", b"\x89PNG\0"), ("a.icns", b"icns\0"), ("a.cpp", b"// Game.exe 0x00475b30\nint x;"),
                           ("docs/a.md", b"FUN_00401230 is the timer"), ("LICENSE", b"MIT")]:
            self.fine(path, data)

    def test_generated_block(self):
        text = b"# Title\n<!-- some-tool:begin -->\nrules\n<!-- some-tool:end -->\n"
        self.assertIn("line 2", check.problem("AGENTS.md", text))
        for text in [b"<!-- status:start -->\nx\n<!-- status:end -->", b"a:begin\nb:end", b"a:end\na:begin"]:
            self.fine("README.md", text)

    def test_own_source(self):
        self.fine("tools/check_files.py", SCRIPT.read_bytes())


class Project(Base):
    def test_data_and_magic(self):
        self.fine("a.rez")
        self.project(DATA=".rez .wwd", MAGIC_ALSO=(b"LRTC",))
        self.refused("a/LEVEL.REZ")
        self.refused("missions/M2C", b"LRTC")

    def test_own_files(self):
        self.project(DATA=".ogv", ALLOWED={"tests/a.ogv"}, BINARY_ALSO=".gif", UTF16=True, MAX_BYTES=2_000_000)
        self.fine("tests/a.ogv", b"OggS\0")
        self.refused("b.ogv")
        self.fine("a.gif", b"GIF89a\0")
        self.fine("w.cpp", b"\xff\xfe#\0")
        self.fine("big.txt", b"x" * 1_500_000)

    def test_comments_may_cite(self):
        self.project(COMMENTS_MAY_CITE=True)
        self.fine("a.cpp", b"int x; // FUN_00401230\n/* DAT_00785f89\n undefined4 */")
        self.refused("a.cpp", b"int FUN_00401230(); // timer")

    def test_code_also(self):
        self.fine("a.cpp", b"__declspec(naked) void f();")
        self.project(CODE_ALSO=rb"__declspec\(naked\)")
        self.refused("a.cpp", b"__declspec(naked) void f();")

    def test_rebuild_folder(self):
        self.project(REBUILD="src/")
        self.fine("src/a.cpp", b"auto* const sub_401700 = 0;")
        self.refused("src/a.cpp", b"int FUN_00401230();")
        self.refused("engine/a.cpp", b"int sub_401230();")


class Commits(unittest.TestCase):
    def test_file_of_a_removed_commit(self):
        with tempfile.TemporaryDirectory() as folder:
            def git(*args):
                subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "commit.gpgsign=false",
                                "-c", "core.hooksPath=none", *args], cwd=folder, check=True, capture_output=True)

            def run(*args):
                return subprocess.run([sys.executable, "-I", str(SCRIPT), *args], cwd=folder, capture_output=True, text=True,
                                      env={**os.environ, "GIT_DIR": os.path.join(folder, ".git")})

            git("init", "-q")
            git("commit", "-q", "--allow-empty", "-m", "base")
            git("branch", "base")
            Path(folder, "game.exe").write_bytes(b"MZ")
            git("add", "game.exe")
            git("commit", "-q", "-m", "add")
            git("rm", "-q", "game.exe")
            git("commit", "-q", "-m", "remove")
            self.assertEqual(run().returncode, 0)
            found = run("base..HEAD")
            self.assertEqual(found.returncode, 1, found.stderr)
            self.assertIn("game.exe", found.stdout)


if __name__ == "__main__":
    unittest.main()

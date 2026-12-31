"""uv run --no-project python -I tools/test_linux_package.py

The pure parts of linux_package.py, without Docker. The same file in every game: it sets the block "Project" itself.
"""
import importlib.util
import os
import tarfile
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPT = Path(__file__).with_name("linux_package.py")
spec = importlib.util.spec_from_file_location("linux_package", SCRIPT)
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)

BLOCK = {"PROJECT": "re-made", "PROGRAMS": {"app/made": "made", "launcher/made-ui": "re-made-launcher"},
         "FILES": ("LICENSE", "tools/linux/README.txt"), "VERSION_OPTION": "MADE_VERSION", "CMAKE_OPTIONS": (),
         "TEST_PROGRAM": (), "LAUNCHER": ("re-made-launcher", "-shot", "/try/launcher.png"),
         "GAME": ("made", "-data", "/game", "-shot", "/try/game.bmp"), "LOG": "made.log", "READY": "renderer up",
         "MISSING": "global", "MISSING_EXIT": 1, "FOLDERS": {"routes": "routes/*.route"}}


class Base(unittest.TestCase):
    def setUp(self):
        patch = mock.patch.multiple(package, **BLOCK)
        patch.start()
        self.addCleanup(patch.stop)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def file(self, path, text="x"):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")
        return target


class Pack(Base):
    def setUp(self):
        super().setUp()
        for path in ["stage/made", "stage/re-made-launcher", "stage/SDL2-LICENSE.txt", "stage/made.needs",
                     "repo/LICENSE", "repo/tools/linux/README.txt",
                     "repo/routes/a.route"]:
            self.file(path, path)

    def pack(self, name="out.tar.gz"):
        package.pack(self.root / "stage", self.root / "repo", self.root / name)
        return self.root / name

    def test_exactly_the_files_of_the_block(self):
        with tarfile.open(self.pack()) as tar:
            found = {entry.name: entry.mode for entry in tar.getmembers()}
        self.assertEqual(list(found), ["re-made", "re-made/routes", "re-made/LICENSE", "re-made/README.txt", "re-made/SDL2-LICENSE.txt",
                                       "re-made/made", "re-made/re-made-launcher",
                                       "re-made/routes/a.route"])
        self.assertEqual(found["re-made/made"], 0o755)
        self.assertEqual(found["re-made/LICENSE"], 0o644)

    def test_same_bytes(self):
        first = self.pack("a.tar.gz").read_bytes()
        for path in (self.root / "stage").iterdir():
            os.utime(path, (1_000_000, 1_000_000))
        self.assertEqual(first, self.pack("b.tar.gz").read_bytes())

    def test_missing_program_is_named(self):
        (self.root / "stage/re-made-launcher").unlink()
        with self.assertRaises(SystemExit) as raised:
            self.pack()
        self.assertIn("re-made-launcher", str(raised.exception))


class Version(Base):
    def test_from_cmake_lists(self):
        self.assertEqual(package.project_version("cmake_minimum_required(VERSION 3.20)\nproject(made\n  VERSION 1.4.2 LANGUAGES CXX)"), "1.4.2")
        with self.assertRaises(SystemExit):
            package.project_version("cmake_minimum_required(VERSION 3.20)\nproject(made)")

    def build_version(self, argument):
        """The version that build() hands to the container."""
        self.file("repo/CMakeLists.txt", "project(made VERSION 2.0.1)")
        seen = []

        def docker(*command, **_):
            seen.extend(map(str, command))
            for name in BLOCK["PROGRAMS"].values():
                self.file(f"repo/.local/stage/{name}", "program")
                self.file(f"repo/.local/stage/{name}.needs", "NEEDED libc.so.6 GLIBC_2.17")
            self.file("repo/.local/stage/SDL2-LICENSE.txt")

        self.file("repo/LICENSE")
        self.file("repo/tools/linux/README.txt")
        self.file("repo/routes/a.route")
        repo = self.root / "repo"
        with mock.patch.multiple(package, REPO=repo, STAGE=repo / ".local/stage", run=docker), \
                mock.patch("builtins.print"):
            package.build(argument)
        return next(part for part in seen if part.startswith("VERSION="))

    def test_build_without_version_takes_it_from_cmake_lists(self):
        self.assertEqual(self.build_version(None), "VERSION=2.0.1")
        self.assertEqual(self.build_version("3.0.0"), "VERSION=3.0.0")


class Steps(Base):
    def test_build_steps_use_the_block(self):
        steps = package.build_steps()
        self.assertIn('-DMADE_VERSION="$VERSION"', steps)
        self.assertIn("strip -o .local/linux-package/re-made-launcher .local/build-linux-package/launcher/made-ui", steps)
        self.assertNotIn("xvfb-run", steps)
        with mock.patch.object(package, "TEST_PROGRAM", ("tests/made_test", "/nonexistent")):
            self.assertIn("xvfb-run -a .local/build-linux-package/tests/made_test /nonexistent", package.build_steps())

    def test_without_launcher(self):
        with mock.patch.object(package, "LAUNCHER", ()):
            self.assertNotIn("launcher.exit", package.try_steps())
        self.assertIn("launcher.exit", package.try_steps())

    def started(self, game_exit, log):
        self.file("launcher.exit", "0\n")
        self.file("launcher.png")
        self.file("game.exit", game_exit)
        self.file("re-made/made.log", log)

    def test_far_enough_without_data(self):
        self.started("1\n", "Renderer up\nrenderer up\ncannot open GLOBAL.bin")
        self.assertEqual(package.try_problems(self.root, False), [])
        self.started("139\n", "nothing")
        self.assertEqual(len(package.try_problems(self.root, False)), 2)

    def test_with_data_a_picture(self):
        self.started("0\n", "renderer up")
        self.assertEqual(package.try_problems(self.root, True), ["the game drew no picture"])
        self.file("game.bmp")
        self.assertEqual(package.try_problems(self.root, True), [])


if __name__ == "__main__":
    unittest.main()

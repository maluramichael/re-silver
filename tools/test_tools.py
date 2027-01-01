"""Tests of the logic in the tools:

    uv run --no-project --with pillow python -I tools/test_tools.py
"""
from __future__ import annotations

import contextlib
import importlib
import io
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import build
import build_setup
import check
import check_names
import check_recomp
import convert_videos
import desktop_link
import machine
import probe_speed

try:
    import make_icon
except ImportError:  # no pillow
    make_icon = None
spot = importlib.import_module("try")  # "try" is a keyword

RECOMP = b'{"game": "g", "system": "s", "type": "port", "status": "playable"%s}'


def git(repo: Path, *args: str) -> None:
    subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=repo, check=True, capture_output=True)


class Machine(unittest.TestCase):
    def test_a_work_tree_reads_the_settings_of_the_main_one(self):
        with tempfile.TemporaryDirectory() as folder:
            repo, tree = Path(folder, "repo"), Path(folder, "tree")
            repo.mkdir()
            git(repo, "init", "-q")
            git(repo, "commit", "-q", "--allow-empty", "-m", "start")
            git(repo, "worktree", "add", "-q", str(tree))
            self.assertEqual(machine.config(tree, required=False), {})
            with self.assertRaisesRegex(SystemExit, "machine.example.json"):
                machine.config(tree)
            (repo / ".local").mkdir()
            (repo / ".local/machine.json").write_text('{"game_dir": "E:/game"}', encoding="utf-8-sig")
            self.assertEqual(machine.config(tree), {"game_dir": "E:/game"})
            self.assertEqual(machine.main_worktree(tree).resolve(), repo.resolve())

    @unittest.skipUnless(machine.WINDOWS, "named mutexes")
    def test_a_taken_mutex_stops_after_the_limit_and_a_killed_holder_frees_it(self):
        name = f"re-test-slot-{os.getpid()}"
        hold = (f"import sys, time; sys.path.insert(0, {str(TOOLS)!r}); import machine\n"
                f"with machine.mutex(({name!r},), 10, 'busy'): print('held', flush=True); time.sleep(60)")
        with subprocess.Popen([sys.executable, "-c", hold], stdout=subprocess.PIPE, encoding="utf-8") as holder:
            self.assertEqual(holder.stdout.readline().strip(), "held")
            begin = time.monotonic()
            with self.assertRaisesRegex(SystemExit, "busy"), machine.mutex((name,), 1.5, "busy"):
                pass
            self.assertLess(time.monotonic() - begin, 5)
            holder.kill()
            holder.wait()
        with machine.mutex((name,), 5, "busy"):  # abandoned: ours
            pass


class Check(unittest.TestCase):
    def test_steps(self):
        self.assertEqual(check.options([]).steps, ["format", "tidy", "xp", "asan", "linux"])
        self.assertEqual(check.options(["--full"]).steps, [step for step in check.STEPS if step != "xp"])
        self.assertEqual(check.options(["--only", "format,tidy"]).steps, ["format", "tidy"])
        self.assertEqual(check.options(["--fix"]).steps, ["format"])
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            check.options(["--only", "test"])

    def test_one_or_several(self):
        self.assertEqual([check.several(v) for v in ("", "a", ("a", "b"), [""])], [(), ("a",), ("a", "b"), ()])

    def test_leaks(self):
        self.assertEqual(check.leak_problem("x\nleaks: 0 bytes in 3 measurements\n"), "")
        self.assertIn("5 bytes", check.leak_problem("leaks: 5 bytes in 3 measurements\n"))
        self.assertIn("nothing", check.leak_problem("all tests passed\n"))
        self.assertIn("nothing", check.leak_problem("leaks: 0 bytes in 0 measurements\n"))

    def test_settings_are_lines_that_check_sh_can_read(self):
        text = (TOOLS / "check.py").read_text(encoding="utf-8")
        for name in ("ARCH", "FOLDERS", "EXTENSIONS", "TEST_EXE", "BACKGROUND_ENV", "DATA_ENV", "BUILD_TARGET", "TIDY_SKIP"):
            self.assertRegex(text, rf'(?m)^{name} = "', name)
        self.assertRegex(text, r"(?m)^TEST_ARGS = \[")


class Anvil(unittest.TestCase):
    def test_only_a_fixed_tag(self):
        with tempfile.TemporaryDirectory() as folder:
            cmake = Path(folder, "CMakeLists.txt")
            cmake.write_text("FetchContent_Declare(anvil\n  GIT_TAG master)", encoding="utf-8")
            self.assertIn("'master'", check.anvil_problem(Path(folder)))
            cmake.write_text("project(x)", encoding="utf-8")
            self.assertIn("no FetchContent_Declare", check.anvil_problem(Path(folder)))


class Build(unittest.TestCase):
    def test_only_master_in_the_main_work_tree_is_installed(self):
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()):
            repo, tree, installed = Path(folder, "repo"), Path(folder, "tree"), Path(folder, "installed")
            repo.mkdir()
            installed.mkdir()
            git(repo, "init", "-q", "-b", "master")
            git(repo, "commit", "-q", "--allow-empty", "-m", "start")
            git(repo, "worktree", "add", "-q", str(tree))
            for name, _ in build.INSTALLED:
                (Path(folder) / name).write_text("new")
            build.install(Path(folder), str(installed), tree)
            self.assertEqual(list(installed.iterdir()), [])
            build.install(Path(folder), str(installed), repo)
            self.assertEqual(sorted(f.name for f in installed.iterdir()),
                             ["re-silver-launcher.exe", "re-silver-setup.exe", "re-silver.exe"])

    def test_portable_zip(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            for source, _ in build_setup.PORTABLE:
                (repo / source).parent.mkdir(parents=True, exist_ok=True)
                (repo / source).write_text(source)
            self.assertEqual(build_setup.portable("", repo).name, "re-silver-dev-portable.zip")
            archive = build_setup.portable("1.2.3", repo)
            self.assertEqual(archive.name, "re-silver-1.2.3-portable.zip")
            with zipfile.ZipFile(archive) as packed:
                self.assertEqual(sorted(packed.namelist()),
                                 sorted(f"re-silver/{name}" for _, name in build_setup.PORTABLE))


class Spots(unittest.TestCase):
    def test_lines_of_try_txt(self):
        text = "# comment\n\nstart|New game|-game\nlager|Camp|-game haven/h_camptp -hero jug\n"
        self.assertEqual(spot.spots(text), {"start": ("New game", ["-game"]),
                                            "lager": ("Camp", ["-game", "haven/h_camptp", "-hero", "jug"])})
        self.assertTrue(spot.spots((TOOLS / "try.txt").read_text(encoding="utf-8")))

    def test_tiles(self):
        self.assertEqual(spot.tiles(1, 800, 680), ["0,0,800,600"])
        self.assertEqual(spot.tiles(3, 800, 680), ["0,0,400,300", "400,0,400,300", "0,300,400,300"])


class Videos(unittest.TestCase):
    def test_the_one_broken_picture(self):
        known = ["[indeo3] RLE code F9 is not allowed", "Error submitting packet to decoder: Invalid data"]
        self.assertTrue(convert_videos.known_broken_frame(known))
        self.assertFalse(convert_videos.known_broken_frame([]))
        self.assertFalse(convert_videos.known_broken_frame(known + known[1:]))
        self.assertFalse(convert_videos.known_broken_frame(known + ["disk full"]))

    def test_mismatch(self):
        video = {"codec_name": "indeo3", "width": "640", "height": "480", "nb_read_packets": "10"}
        jpeg = {**video, "codec_name": "mjpeg"}
        sound = {"codec_name": "adpcm_ima_wav", "nb_read_packets": "5"}
        self.assertEqual(convert_videos.mismatch(video, jpeg, sound, sound), "")
        self.assertEqual(convert_videos.mismatch(video, jpeg, None, None), "")
        self.assertIn("9 frames", convert_videos.mismatch(video, {**jpeg, "nb_read_packets": "9"}, sound, sound))
        self.assertIn("sound is missing", convert_videos.mismatch(video, jpeg, sound, None))
        self.assertIn("cannot read", convert_videos.mismatch(video, None, sound, sound))


class Speed(unittest.TestCase):
    def test_pictures_differ(self):
        self.assertFalse(probe_speed.different({"normal": "a", "speed8": "a"}))
        self.assertTrue(probe_speed.different({"normal": "a", "speed8": "b"}))


class Names(unittest.TestCase):
    def test_namespaces(self):
        text = ("namespace a::b {\nstruct One {\n  struct Inner {\nenum class Two : int {\nclass Forward;\n"
                "namespace c {\nclass Three final : One {\n}  // namespace c\nunion Four {\n}  // namespace a::b\nstruct Five {\n")
        self.assertEqual(check_names.type_names(text), {"a::b::One", "a::b::Two", "a::b::c::Three", "a::b::Four", "Five"})

    def test_the_same_name_in_two_headers_stops(self):
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as out:
            (Path(folder) / "engine").mkdir()
            (Path(folder) / "engine/a.h").write_text("struct Vertex {\n};\n", encoding="utf-8")
            check_names.main(Path(folder))
            (Path(folder) / "engine/b.h").write_text("class Vertex : Base {\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                check_names.main(Path(folder))
        self.assertIn("Vertex: engine/a.h, engine/b.h", out.getvalue())


class Recomp(unittest.TestCase):
    def test_good_and_bad(self):
        self.assertEqual(check_recomp.problems(RECOMP % b""), [])
        bad = "\n".join(check_recomp.problems(RECOMP % b', "version": "1", "notes": "bring your ISO"'))
        self.assertIn("unknown field 'version'", bad)
        self.assertIn("never ROM, ISO", bad)
        self.assertIn("not valid JSON", check_recomp.problems(b"{")[0])
        self.assertIn("placeholder", "\n".join(check_recomp.problems(RECOMP % b', "notes": "SPIEL"')))


class Windows(unittest.TestCase):
    def test_elsewhere_the_windows_tools_say_so(self):
        with mock.patch.object(machine, "WINDOWS", False):
            for tool in (build.main, build_setup.main, desktop_link.main):
                with self.assertRaisesRegex(SystemExit, "Windows"):
                    tool([])


@unittest.skipUnless(make_icon, "needs pillow")
class Icon(unittest.TestCase):
    def test_ico_has_all_sizes_as_bmp(self):
        from PIL import Image
        frames = [Image.new("RGBA", (size, size), (1, 2, 3, 255)) for size in make_icon.SIZES]
        data = make_icon.ico(frames)
        self.assertEqual(struct.unpack_from("<HHH", data), (0, 1, 5))
        for i, size in enumerate(make_icon.SIZES):
            width, *_, length, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * i)
            self.assertEqual(width, size % 256)
            self.assertEqual(struct.unpack_from("<Iii", data, offset), (40, size, 2 * size))
            self.assertEqual(length, 40 + size * size * 4 + (size + 31) // 32 * 4 * size)


if __name__ == "__main__":
    unittest.main()

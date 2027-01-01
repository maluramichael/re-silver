"""uv run --no-project python -I tools/test_affected.py      tools/affected.py on small made-up repos"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
from pathlib import Path

ENGINE = Path(__file__).resolve().parent / "affected.py"
RULES = '''
EVERYTHING = "*"
SOURCES = r"(src|tests)/.+\\.(cpp|h)$"
INCLUDE_DIRS = ("src", "")
TESTS = r"tests/[^/]+\\.cpp$"
CASE = r"^(?:RE_TEST|RE_TEST_DATA)\\((\\w+)\\)"
GAME, GAME_FILE = ".local/game", "game.ini"
RULES = (
    (r"docs/|.*\\.md$", (), "documentation"),
    (r"CMakeLists\\.txt$|tools/affected", EVERYTHING, "build system or selector"),
    (r"data/(\\w+)\\.txt$", lambda root, m: (m[1],), "read as text by the cases of that name"),
)
'''
FILES = {
    "src/core.h": "#pragma once\nint core();\n",
    "src/core.cpp": '#include "core.h"\nint core() { return 1; }\n',
    "src/ship.h": '#pragma once\n#include "core.h"\nstruct Ship { int speed(); };\n',
    "src/ship.cpp": '#include "ship.h"\nint Ship::speed() { return core(); }\n',
    "src/ship_guns.cpp": '#include "ship.h"\nint Ship::guns() { return 2; }\n',
    "src/menu.h": "#pragma once\nint menu();\n",
    "src/menu.cpp": '#include "menu.h"\nint menu() { return 3; }\n',
    "src/a.h": '#pragma once\n#include "b.h"\n',
    "src/b.h": '#pragma once\n#include "a.h"\nint cycle();\n',
    "src/b.cpp": '#include "b.h"\nint cycle() { return 4; }\n',
    "tests/test_ship.cpp": '#include "ship.h"\nRE_TEST(ship_flies) {}\nRE_TEST_DATA(ship_data) {}\n',
    "tests/test_menu.cpp": '#include "menu.h"\nRE_TEST(menu_opens) {}\n',
    "tests/test_cycle.cpp": '#include "a.h"\nRE_TEST(cycle_holds) {}\n',
    "data/menu_opens.txt": "x\n",
    "docs/readme.md": "x\n",
    "CMakeLists.txt": "x\n",
    ".gitignore": "__pycache__/\n.local/\n",
}


def git(repo, *args):
    return subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=repo, capture_output=True, text=True,
                          check=True).stdout


class Repo(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        """One repo for all tests of a class, each works on a copy: git init and commit cost most of the time."""
        cls.repo = cls.start = Path(tempfile.mkdtemp())
        cls.addClassCleanup(shutil.rmtree, cls.start, True)
        (cls.repo / "tools").mkdir()
        shutil.copy(ENGINE, cls.repo / "tools/affected.py")
        (cls.repo / "tools/affected_rules.py").write_text(RULES, encoding="utf-8")
        for name, text in FILES.items():
            cls.write(cls, name, text)
        git(cls.repo, "init", "-q", "-b", "master")
        git(cls.repo, "add", ".")
        git(cls.repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "start")
        cls.base = git(cls.repo, "rev-parse", "HEAD").strip()

    def setUp(self):
        folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, folder, True)
        self.repo = Path(folder) / "repo"
        shutil.copytree(self.start, self.repo)

    def write(self, name, text):
        (self.repo / name).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / name).write_text(text, encoding="utf-8")

    def select(self, *args):
        done = subprocess.run([sys.executable, "-I", "tools/affected.py", "--base", self.base, "--json", *args],
                              cwd=self.repo, capture_output=True, text=True)
        return json.loads(done.stdout)

    def record(self, cases, linked, data=()):
        folder = self.repo / ".git/affected"
        folder.mkdir()
        (folder / f"record-{self.base}.json").write_text(json.dumps(
            {"commit": self.base, "cases": cases, "failed": [], "linked": linked, "data": list(data)}), encoding="utf-8")


class Graph(Repo):
    def test_a_header_selects_through_other_headers(self):
        self.write("src/core.h", "#pragma once\nint core(); // changed\n")
        self.assertEqual(set(self.select()["cases"]), {"ship_flies", "ship_data"})

    def test_an_implementation_counts_as_its_header(self):
        self.write("src/menu.cpp", '#include "menu.h"\nint menu() { return 4; }\n')
        self.assertEqual(set(self.select()["cases"]), {"menu_opens"})

    def test_an_implementation_of_part_of_a_header(self):
        self.write("src/ship_guns.cpp", '#include "ship.h"\nint Ship::guns() { return 3; }\n')
        self.assertEqual(set(self.select()["cases"]), {"ship_flies", "ship_data"})

    def test_the_code_behind_a_reached_header_counts(self):
        self.write("src/core.cpp", '#include "core.h"\nint core() { return 2; }\n')
        self.assertEqual(set(self.select()["cases"]), {"ship_flies", "ship_data"})

    def test_a_cyclic_include_ends(self):
        self.write("src/b.cpp", '#include "b.h"\nint cycle() { return 5; }\n')
        self.assertEqual(set(self.select()["cases"]), {"cycle_holds"})

    def test_a_changed_test_runs_its_cases(self):
        self.write("tests/test_menu.cpp", '#include "menu.h"\nRE_TEST(menu_opens) { int x = 1; }\n')
        self.assertEqual(self.select()["cases"], {"menu_opens": "its test source changed"})

    def test_a_rename_keeps_both_names(self):
        git(self.repo, "mv", "src/menu.cpp", "src/menu_impl.cpp")
        chosen = self.select()
        self.assertEqual(set(chosen["cases"]), {"menu_opens"})
        self.assertEqual(chosen["error"], "")

    def test_a_deleted_header_selects_by_its_old_links(self):
        os.remove(self.repo / "src/menu.h")
        self.write("src/menu.cpp", "int menu() { return 3; }\n")
        self.write("tests/test_menu.cpp", "RE_TEST(menu_opens) {}\n")
        self.assertIn("menu_opens", self.select()["cases"])

    def test_an_unknown_path_selects_everything(self):
        self.write("assets/new.bin", "x")
        self.assertIn("no rule knows this path", self.select()["everything"][0])

    def test_a_data_file_selects_by_its_rule(self):
        self.write("data/menu_opens.txt", "y\n")
        self.assertEqual(set(self.select()["cases"]), {"menu_opens"})

    def test_documentation_selects_nothing_and_says_so(self):
        self.write("docs/readme.md", "y\n")
        chosen = self.select()
        self.assertEqual((chosen["cases"], chosen["everything"]), ({}, []))
        out = subprocess.run([sys.executable, "-I", "tools/affected.py", "--base", self.base], cwd=self.repo,
                             capture_output=True, text=True).stdout
        self.assertIn("docs/readme.md: nothing (documentation)", out)

    def test_a_changed_selector_selects_everything(self):
        self.write("tools/affected_rules.py", RULES + "\n")
        self.assertTrue(self.select()["everything"])

    def test_the_build_system_selects_everything(self):
        self.write("CMakeLists.txt", "y\n")
        self.assertTrue(self.select()["everything"])

    def test_a_code_change_that_selects_nothing_is_an_error(self):
        self.write("src/lonely.cpp", "int lonely() { return 1; }\n")
        done = subprocess.run([sys.executable, "-I", "tools/affected.py", "--base", self.base], cwd=self.repo,
                              capture_output=True, text=True)
        self.assertEqual(done.returncode, 2)
        self.assertIn("selects no test: src/lonely.cpp", done.stderr)

    def test_the_same_change_gives_the_same_list(self):
        self.write("src/core.h", "#pragma once\nint core(); // changed\n")
        self.assertEqual(self.select(), self.select())

    def test_explain_names_the_reason(self):
        self.write("src/menu.cpp", '#include "menu.h"\nint menu() { return 4; }\n')
        out = subprocess.run([sys.executable, "-I", "tools/affected.py", "--base", self.base, "--explain", "ship_flies"],
                             cwd=self.repo, capture_output=True, text=True).stdout
        self.assertIn("ship_flies: not chosen", out)


class Record(Repo):
    def test_a_cpp_selects_the_cases_that_ran_it(self):
        self.record({"ship_flies": ["src/ship.cpp", "tests/test_ship.cpp"], "ship_data": ["tests/test_ship.cpp"],
                     "menu_opens": ["src/menu.cpp"], "cycle_holds": []}, ["src/ship.cpp", "src/menu.cpp", "src/core.cpp",
                                                                         "src/b.cpp", "tests/test_ship.cpp"])
        self.write("src/ship.cpp", '#include "ship.h"\nint Ship::speed() { return core() + 1; }\n')
        self.assertEqual(self.select()["cases"], {"ship_flies": "ran src/ship.cpp"})

    def test_a_header_selects_the_cases_that_ran_a_file_reading_it(self):
        self.record({"ship_flies": ["src/ship.cpp"], "ship_data": ["tests/test_ship.cpp"], "menu_opens": ["src/menu.cpp"],
                     "cycle_holds": []}, ["src/ship.cpp", "src/menu.cpp", "tests/test_ship.cpp"])
        self.write("src/core.h", "#pragma once\nint core(); // changed\n")
        self.assertEqual(set(self.select()["cases"]), {"ship_flies", "ship_data"})

    def test_global_data_selects_where_its_header_is_read(self):
        self.record({"ship_flies": ["src/ship.cpp"], "ship_data": [], "menu_opens": ["src/menu.cpp"], "cycle_holds": []},
                    ["src/ship.cpp", "src/menu.cpp", "src/core.cpp"], data=["src/core.cpp"])
        self.write("src/core.cpp", '#include "core.h"\nint core() { return 2; }\n')
        self.assertEqual(set(self.select()["cases"]), {"ship_flies"})

    def test_a_case_the_record_does_not_know_goes_by_the_graph(self):
        self.record({"ship_flies": [], "menu_opens": [], "cycle_holds": []}, ["src/core.cpp"])
        self.write("src/core.cpp", '#include "core.h"\nint core() { return 2; }\n')
        self.assertEqual(set(self.select()["cases"]), {"ship_data"})

    def test_changes_since_the_record_count(self):
        self.record({"ship_flies": [], "ship_data": [], "menu_opens": ["src/menu.cpp"], "cycle_holds": []},
                    ["src/menu.cpp"])
        self.write("src/menu.cpp", '#include "menu.h"\nint menu() { return 4; }\n')
        git(self.repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qam", "menu")
        self.base = git(self.repo, "rev-parse", "HEAD").strip()
        self.assertEqual(set(self.select()["cases"]), {"menu_opens"})

    def test_a_source_this_platform_does_not_build_selects_nothing(self):
        self.record({"ship_flies": ["src/ship.cpp"], "ship_data": [], "menu_opens": [], "cycle_holds": []},
                    ["src/ship.cpp", "tests/test_ship.cpp"])
        self.write("src/menu.cpp", '#include "menu.h"\nint menu() { return 4; }\n')
        self.write("src/menu.h", "#pragma once\nint menu(); // changed\n")
        chosen = self.select()
        self.assertEqual((chosen["cases"], chosen["everything"], chosen["error"]), ({}, [], ""))

    def test_a_source_new_since_the_record_goes_by_the_graph(self):
        self.record({"ship_flies": ["src/ship.cpp"], "ship_data": [], "menu_opens": [], "cycle_holds": []},
                    ["src/ship.cpp", "tests/test_ship.cpp"])
        self.write("src/menu_more.cpp", '#include "menu.h"\nint menu() { return 4; }\n')
        self.assertEqual(set(self.select()["cases"]), {"menu_opens"})


class Budget(Repo):
    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(ENGINE.parent))
        import affected
        self.engine, root = affected, affected.ROOT
        self.addCleanup(setattr, affected, "ROOT", root)
        affected.ROOT = self.repo

    def test_the_cheapest_cases_fill_the_budget_and_the_others_are_named(self):
        jobs = self.engine.JOBS
        seconds = {"long": 300.0, "short": 1.0 * jobs, "middle": 6.0 * jobs}
        self.assertEqual(self.engine.within(["long", "middle", "short"], seconds, 10), (["short", "middle"], ["long"]))

    def test_a_case_without_a_time_is_neither_free_nor_first(self):
        cases = [f"new{i}" for i in range(99)]
        chosen, left = self.engine.within([*cases, "quick"], {"quick": 0.1}, 10)
        self.assertEqual(chosen[0], "quick")
        self.assertEqual(len(chosen) + len(left), 100)
        self.assertLess(len(chosen), 10)

    def test_each_case_at_once_gets_its_own_copy_of_the_program(self):
        program = self.repo / "prog.exe"
        program.write_bytes(b"x")
        with mock.patch.object(self.engine.project, "COPIES", False, create=True):
            with self.engine.copies(program, "slots") as lend, lend() as first:
                self.assertEqual(first, (program, self.repo))  # the program itself, in the repo
        with mock.patch.object(self.engine.project, "COPIES", True, create=True), \
                self.engine.copies(program, "slots") as lend:
            with lend() as (a, folder_a), lend() as (b, folder_b):
                self.assertNotEqual(folder_a, folder_b)
                self.assertEqual((a.parent, b.parent, a.name, a.read_bytes()), (folder_a, folder_b, "prog.exe", b"x"))
        self.assertFalse((self.repo / ".local/affected/slots").exists())

    def test_a_green_state_counts_before_and_after_its_commit(self):
        self.write("src/new.cpp", "int fresh() { return 1; }\n")
        os.remove(self.repo / "src/menu.cpp")
        before, status = self.engine.content(), git(self.repo, "status", "--porcelain")
        self.assertEqual(git(self.repo, "status", "--porcelain"), status)  # the real index is untouched
        git(self.repo, "add", "-A")
        git(self.repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "change")
        self.assertEqual(self.engine.content(), before)
        self.write("src/new.cpp", "int fresh() { return 2; }\n")
        self.assertNotEqual(self.engine.content(), before)


class Map(unittest.TestCase):
    def test_functions_main_and_data_of_a_linker_map(self):
        sys.path.insert(0, str(ENGINE.parent))
        import affected
        text = """ x
 Preferred load address is 00400000
  Address         Publics by Value              Rva+Base       Lib:Object
 0001:00000000       ?speed@Ship@@QAEHXZ        00401000 f   game_lib:ship.obj
 0001:00000010       ??1Ship@@QAE@XZ            00401010 f i game_lib:ship.obj
 0001:00000020       ??__Ekx@@YAXXZ             00401020 f   test_ship.obj
 0001:00000030       _main                      00401030 f   test_main.obj
 0002:00000000       ?kTable@@3QBHB             00402000     game_lib:core.obj
 Static symbols
 0001:00000040       ?helper@?A0x1@@YAHXZ        00401040 f   menu.obj
"""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "t.map"
            path.write_text(text, encoding="latin-1")
            functions, main, data = affected.read_map(path)
        self.assertEqual(functions, {0x1000: "game_lib:ship.obj", 0x1030: "test_main.obj", 0x1040: "menu.obj"})
        self.assertEqual((main, data), (0x1030, {"game_lib:core.obj"}))

    def test_pre_push_compares_with_what_the_remote_has(self):
        sys.path.insert(0, str(ENGINE.parent))
        import affected
        self.assertIsNone(affected.pushed(["refs/heads/x 0000000000 refs/heads/x 1111111111"]))
        self.assertIsNone(affected.pushed([]))


if __name__ == "__main__":
    unittest.main()

"""uv run --no-project python -I tools/test_affected.py      tools/affected.py on small made-up repos"""

import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import types
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from unittest import mock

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

    def test_a_change_in_the_moment_of_the_commit_counts(self):
        """Same size and time as in the index: git looks into such a file only if the index is not newer than it."""
        git(self.repo, "update-index", "--refresh")  # the files of the copied repo are new to its index
        before, file = self.engine.content(), self.repo / "src/menu.cpp"
        text, moment = file.read_text(encoding="utf-8"), file.stat().st_mtime_ns
        file.write_text(text.replace("return 3", "return 4"), encoding="utf-8")
        self.assertNotEqual(file.read_text(encoding="utf-8"), text)
        for path in (file, self.repo / ".git/index"):
            os.utime(path, ns=(moment, moment))
        self.assertNotEqual(self.engine.content(), before)


PROGRAM = '''"""A test program with a command line of its own: the case in argv, the game folder in PROBE_GAME."""
import os
import sys
import time
from pathlib import Path
case, game = " ".join(sys.argv[1:]), os.environ["PROBE_GAME"]
if not case:
    print("ok a: one\\nskipped b: two\\nskipped c: three\\nred d: four")
    sys.exit(1)
Path("fixed name").open("x").close()  # beside the program: fails if another case is or was in this folder
time.sleep(0.2)
print(case, "with", Path(game).name, os.environ["PROBE"], "PROBE_PART" in os.environ)
sys.exit(case == "d: four")
'''


class Settings(Repo):
    """The settings of affected_rules.py that only some projects need, and what the engine does without them."""

    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(ENGINE.parent))
        import affected
        self.engine, self.project = affected, types.SimpleNamespace()
        exec(RULES, vars(self.project))
        for name, value in {"ROOT": self.repo, "project": self.project, "JOBS": 2}.items():
            patch = mock.patch.object(affected, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def test_case_can_be_a_function(self):
        text = "RE_TEST(plain) {}\nREPLAY(m01)\n"
        self.assertEqual(self.engine.cases_in(text), ["plain"])
        self.project.CASE = lambda t: [f"replay_{name}" for name in re.findall(r"^REPLAY\((\w+)", t, re.M)]
        self.assertEqual(self.engine.cases_in(text), ["replay_m01"])

    def test_slot_files_gives_each_case_at_once_a_folder_of_its_own(self):
        program = self.repo / "bin/game_test.exe"
        for name in ("game_test.exe", "game.exe", "sound.dll", "notes.txt"):
            self.write(f"bin/{name}", name)
        with self.engine.Slots(program).take() as place:
            self.assertEqual(place, (program, self.repo))
        for patterns, files in (((), ["game_test.exe"]),
                                (("*.exe", "sound.dll", "absent"), ["game.exe", "game_test.exe", "sound.dll"])):
            self.project.SLOT_FILES = patterns
            slots = self.engine.Slots(program)
            with slots.take() as (first, folder), slots.take() as (second, other):
                self.assertNotEqual(folder, other)
                self.assertEqual((first.parent, second.parent), (folder, other))
                self.assertEqual(second.read_text(encoding="utf-8"), "game_test.exe")
                self.write(f"{folder.relative_to(self.repo).as_posix()}/test-temp/left.txt", "by a case")
                (folder / "shot.png").write_text("by a case", encoding="utf-8")
            for _ in range(2):  # each slot once
                with slots.take() as (_, folder):
                    self.assertEqual(sorted(p.name for p in folder.iterdir()), files)
        program.unlink()
        program.write_text("new build", encoding="utf-8")
        with self.engine.Slots(program).take() as (copy, _):
            self.assertEqual(copy.read_text(encoding="utf-8"), "new build")

    def test_serial_cases_run_one_after_another(self):
        seconds = {"menu_a": 2.0, "menu_b": 3.0, "ship": 4.0, "core": 1.0}
        cases, source_of = ["core", "menu_a", "ship", "menu_b"], {"core": "tests/test_core.cpp"}
        self.assertEqual(self.engine.chains(cases, seconds, source_of), [["ship"], ["menu_b"], ["menu_a"], ["core"]])
        self.project.SERIAL = ("^menu_", "^tests/test_core")
        lists = self.engine.chains([*cases, "new"], seconds, {**source_of, "new": "tests/test_core.cpp"})
        self.assertEqual(lists, [["new", "core"], ["menu_b", "menu_a"], ["ship"]])
        self.project.SERIAL = (".",)
        self.assertEqual(self.engine.chains(cases, seconds, source_of), [["ship", "menu_b", "menu_a", "core"]])
        lock, running, most = threading.Lock(), [], []

        def one(case):
            with lock:
                running.append(case)
                most.append(sum(c.startswith("menu") for c in running))
            time.sleep(0.02)
            with lock:
                running.remove(case)
            return case

        with ThreadPoolExecutor(3) as pool:
            self.assertEqual(list(self.engine.in_turn(pool, one, lists)), ["new", "core", "menu_b", "menu_a", "ship"])
        self.assertEqual(max(most), 1)

    def test_the_command_of_a_case_and_its_variables(self):
        program, no_game = Path("t.exe"), str(self.repo / ".local/affected/no-game")
        self.assertEqual(self.engine.case_command(program, "G", "a")[0], ["t.exe", "G", "=a"])
        self.assertEqual(self.engine.case_command(program, "", "")[0], ["t.exe", no_game])
        self.project.ENV = {"PROBE": "1", "PROBE_PART": None}
        self.project.COMMAND = lambda p, game, case: ([str(p), case], {"PROBE_GAME": game})
        with mock.patch.dict(os.environ, {"PROBE_PART": "08:105"}):
            command, env = self.engine.case_command(program, "G", "a")
        self.assertEqual((command, env["PROBE"], env["PROBE_GAME"]), (["t.exe", "a"], "1", "G"))
        self.assertNotIn("PROBE_PART", env)

    def test_every_case_is_listed_once(self):
        listed = types.SimpleNamespace(stdout="a\nb\na\n")
        with mock.patch.object(self.engine.subprocess, "run", return_value=listed):
            self.assertEqual(self.engine.list_cases(Path("t.exe")), ["a", "b"])
        self.project.LIST = lambda program: ["x: one", "x: one"]
        self.project.OTHER_CASES = lambda root: {"script one": ("data/one.txt", True)}
        self.assertEqual(self.engine.list_cases(Path("t.exe")), ["x: one", "script one"])

    def test_a_log_name_is_a_file_name(self):
        names = [self.engine.case_log(self.repo / "last.log", case).name for case in ("a: b/c?", "a: b/c*", "x" * 300)]
        self.assertEqual(len(set(names)), 3)
        for name in names:
            self.assertRegex(name, r"^case-[\w.-]{1,80}\.log$")

    def run_program_of_its_own(self, cases, budget=0):
        """run() with PROGRAM, once in slots: gives the result, the output and the log."""
        self.write(".local/bin/t.py", PROGRAM)
        self.write("data/one.txt", "")
        self.project.__dict__.update(
            PROGRAM=".local/bin/t.py", BUILD=[], SLOT_FILES=(), ENV={"PROBE": "1", "PROBE_PART": None},
            SKIPPED=r"^skipped (.+)$", FAILED=r"^red (.+)$",
            OTHER_CASES=lambda root: {"script one": ("data/one.txt", True), "tool": ("data/tool.txt", False)},
            COMMAND=lambda program, game, case: (
                [sys.executable, "-I", "-c", f"print('{case} by itself')"] if case in ("script one", "tool") else
                [sys.executable, "-I", str(program), *case.split()], {"PROBE_GAME": game}))
        log, out = self.repo / ".local/last.log", io.StringIO()
        with contextlib.redirect_stdout(out):
            result = self.engine.run(cases, log, budget)
        return result, out.getvalue(), log.read_text(encoding="utf-8")

    def test_a_program_with_its_own_output_and_cases_of_other_programs(self):
        self.write(".local/game/game.ini", "")
        (ok, left), out, log = self.run_program_of_its_own(None)
        self.assertEqual((ok, left), (False, []))
        self.assertIn("FAIL d: four\n", out)  # named, not only the exit code of the run without game data
        self.assertEqual(out.count("FAIL"), 1)
        for line in ("b: two with game 1 False", "c: three with game 1 False", "script one by itself",
                     "tool by itself"):
            self.assertIn(line, log)

    def test_without_game_data_the_cases_that_need_none_still_run(self):
        (_, left), out, log = self.run_program_of_its_own(["b: two", "script one", "tool"])
        self.assertEqual(left, ["b: two", "script one"])
        self.assertIn("2 chosen cases with game data did not run", out)
        self.assertIn("tool by itself", log)
        self.assertNotIn("script one by itself", log)

    def test_a_changed_file_of_another_program_selects_by_what_it_starts(self):
        self.project.OTHER_CASES = lambda root: {"script one": ("data/one.txt", True)}
        self.project.STARTS = {r"data/one\.txt$": ("src/menu.cpp",)}
        graph = self.engine.Graph([self.engine.texts(None)])
        self.assertEqual(set(self.engine.select(["src/menu.cpp"], graph).cases), {"menu_opens", "script one"})

    def test_run_cases_hands_the_chosen_cases_to_another_runner(self):
        self.project.__dict__.update(
            PROGRAM="t.exe", BUILD=[], LIST=lambda program: ["a", "b", "c"],
            RUN_CASES=lambda cases: [sys.executable, "-I", "-c",
                                     f"print('ran', {cases}); raise SystemExit({cases} == ['b'])"])
        log = self.repo / "last.log"
        for cases, ran, green in ((None, "ran None", True), (["c", "a"], "ran ['a', 'c']", True),
                                  (["b"], "ran ['b']", False)):
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(self.engine.run(cases, log), (green, []))
            self.assertIn(ran, log.read_text(encoding="utf-8"))

    def test_the_run_without_game_data_names_a_failed_case(self):
        text = "== good\r\nok   x\r\n== bad\r\nok   x\r\nFAIL y\r\n== skipped (no data)\r\n"
        self.project.__dict__.update(PROGRAM="t.exe", BUILD=[], COMMAND=lambda program, game, case: (
            [sys.executable, "-I", "-c", f"import sys; sys.stdout.buffer.write({text.encode()}); sys.exit(1)"], {}))
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(self.engine.run([], self.repo / "last.log"), (False, []))
        self.assertIn("FAIL bad\n", out.getvalue())
        self.assertNotIn("good", out.getvalue())

    def test_a_case_over_the_limit_of_the_record_runs_with_every_change(self):
        self.project.__dict__.update(RECORD_DIR=".local", RECORD_PROGRAM=".local/bin/t.exe", RECORD_BUILD=[])
        self.write(".local/bin/t.map", " Preferred load address is 00400000\n"
                   " 0001:00000000       ?speed@Ship@@QAEHXZ        00401000 f   ship.obj\n")
        codes = {"ship_flies": 0, "ship_data": 0, "cycle_holds": 0, "menu_opens": None}
        self.project.LIST = lambda program: list(codes)

        def debug(command, *_, **__):
            case = command[-1][1:]
            return codes[case], {"t.exe": {0x1000} if case in ("ship_flies", "menu_opens") else set()}

        out = io.StringIO()
        with mock.patch.object(self.engine, "debug", debug), mock.patch.object(self.engine.sys, "platform", "win32"), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            self.assertEqual(self.engine.main(["--record"]), 0)
            self.assertIn("OVER menu_opens", out.getvalue())
            self.assertEqual(self.engine.main(["--released"]), 1)  # the case did not pass either
            record, graph = self.engine.nearest_record(), self.engine.Graph([self.engine.texts(None)])
            self.assertEqual(record.cases["menu_opens"], set())
            self.assertEqual(set(self.engine.select(["src/ship.cpp"], graph, record).cases),
                             {"ship_flies", "menu_opens"})
            self.assertEqual(self.engine.select(["docs/readme.md"], graph, record).cases, {})
            self.assertEqual(self.engine.within(["menu_opens", "ship_flies"], record.seconds, 1e9),
                             (["ship_flies"], ["menu_opens"]))
            codes["cycle_holds"] = 1  # every other failure still makes the record fail
            self.assertEqual(self.engine.main(["--record"]), 1)

    def test_a_record_holds_after_a_rebase(self):
        """Its commit is no longer an ancestor: what differs from it counts as changed, a commit git lost does not."""
        def commit(*files):
            for name, text in files:
                self.write(name, text)
            git(self.repo, "add", ".")
            git(self.repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "x")
        commit(("docs/old.md", "recorded here\n"))
        recorded = git(self.repo, "rev-parse", "HEAD").strip()
        folder = self.repo / ".git/affected"
        folder.mkdir()
        for name in (recorded, "0" * 40):
            (folder / f"record-{name}.json").write_text(json.dumps(
                {"commit": name, "cases": {"ship_flies": ["src/ship.cpp"], "menu_opens": ["src/menu.cpp"]}, "failed": [],
                 "linked": ["src/ship.cpp", "src/menu.cpp"], "data": []}), encoding="utf-8")
        git(self.repo, "checkout", "-q", "-b", "rebased", self.base)
        commit(("src/menu.cpp", '#include "menu.h"\nint menu() { return 4; }\n'))
        self.assertEqual(self.engine.nearest_record().commit, recorded)
        selection, _, paths = self.engine.selection_for("HEAD", None)
        self.assertIn("src/menu.cpp", paths)
        self.assertIn("menu_opens", selection.cases)
        self.assertNotIn("ship_flies", selection.cases)

    def test_an_over_case_does_not_hide_a_change_no_test_knows(self):
        self.record({"ship_flies": []}, ["src/ship.cpp"])
        record = self.engine.nearest_record()
        record.over = {"ship_flies"}
        self.write("src/lonely.cpp", "int lonely() { return 1; }\n")
        graph = self.engine.Graph([self.engine.texts(None)])
        self.assertIn("src/lonely.cpp", self.engine.select(["src/lonely.cpp"], graph, record).error)

    def test_a_run_can_give_a_case_more_time_than_the_record(self):
        self.project.CASE_TIMEOUT_S = 300
        self.assertEqual(self.engine.run_seconds(), 300)
        self.project.RUN_TIMEOUT_S = 14500
        self.assertEqual(self.engine.run_seconds(), 14500)

    @unittest.skipUnless(sys.platform == "win32", "the debugger of the record")
    def test_the_time_limit_ends_a_case_that_is_never_quiet(self):
        busy = "import threading, time\nwhile True: threading.Thread(target=int).start(); time.sleep(0.05)"
        begin = time.monotonic()
        code, _ = self.engine.debug([sys.executable, "-I", "-c", busy], {}, 1)
        self.assertIsNone(code)
        self.assertLess(time.monotonic() - begin, 60)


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
 0001:00000050       _exit                      00401050 f   libucrt:exit.obj
 0002:00000000       ?kTable@@3QBHB             00402000     game_lib:core.obj
 Static symbols
 0001:00000040       ?helper@?A0x1@@YAHXZ        00401040 f   menu.obj
"""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "t.map"
            path.write_text(text, encoding="latin-1")
            functions, main, data, ends = affected.read_map(path)
        self.assertEqual(functions, {0x1000: "game_lib:ship.obj", 0x1030: "test_main.obj", 0x1040: "menu.obj",
                                     0x1050: "libucrt:exit.obj"})
        self.assertEqual((main, data, ends), (0x1030, {"game_lib:core.obj"}, {0x1050}))

    def test_an_object_of_a_shared_name_is_the_one_beside_the_others(self):
        sys.path.insert(0, str(ENGINE.parent))
        import affected
        graph = types.SimpleNamespace(files={"app/main.cpp", "app/options.cpp", "app/show.cpp", "tests/main.cpp",
                                             "tests/test_x.cpp", "tests/test_y.cpp", "engine/flow/show.cpp",
                                             "engine/a.cpp", "engine/a.h"})
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "engine.lib").write_bytes(b"")

            def sources(*objects):
                return affected.sources_of(set(objects), Path(folder), graph)

            game = sources("main.obj", "options.obj", "engine:a.obj", "engine:show.obj", "libucrt:exit.obj")
            tests = sources("main.obj", "test_x.obj", "test_y.obj", "options.obj")
            alone = sources("main.obj", "engine:a.obj")
        self.assertEqual(game, {"main.obj": {"app/main.cpp"}, "options.obj": {"app/options.cpp"},
                                "engine:a.obj": {"engine/a.cpp"}, "engine:show.obj": {"engine/flow/show.cpp"}})
        self.assertEqual(tests["main.obj"], {"tests/main.cpp"})
        self.assertEqual(alone["main.obj"], {"app/main.cpp", "tests/main.cpp"})

    def test_pre_push_compares_with_what_the_remote_has(self):
        sys.path.insert(0, str(ENGINE.parent))
        import affected
        self.assertIsNone(affected.pushed(["refs/heads/x 0000000000 refs/heads/x 1111111111"]))
        self.assertIsNone(affected.pushed([]))


if __name__ == "__main__":
    unittest.main()

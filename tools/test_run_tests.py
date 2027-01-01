"""uv run --no-project python -I tools/test_run_tests.py"""
import contextlib
import io
import json
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_tests

Job, Outcome = run_tests.Job, run_tests.Outcome


def outcome(case: str, output: str, code: int = 0, env: dict | None = None) -> Outcome:
    return Outcome(Job(case, env or {}), output, code, 1.0)


PASSED = "== {0}\nok   a\n     0.1 s\nBESTANDEN (0 Fehler, 0 übersprungen)\n"
FAILED = "== {0}\nFAIL Müller Жук\nFEHLGESCHLAGEN (1 Fehler, 0 übersprungen)\n"


def test_program(outputs: dict[str, tuple[str, int]]):
    """Stands in for subprocess.run of silver_test.exe: --list names the cases, "=name" answers with output and code."""
    def run(command: list[str], **_) -> subprocess.CompletedProcess:
        if command[1:] == ["--list"]:
            return subprocess.CompletedProcess(command, 0, "".join(case + "\n" for case in outputs))
        output, code = outputs[command[2].removeprefix("=")]
        return subprocess.CompletedProcess(command, code, output)
    return run


class RunTests(unittest.TestCase):
    def test_failures_as_the_program_counts_them(self):
        self.assertEqual(outcome("a", PASSED.format("a")).failures(), 0)
        self.assertEqual(outcome("a", "== a\nFAIL x\nFAIL y\nFEHLGESCHLAGEN (2 Fehler, 0 übersprungen)\n", 1).failures(), 2)
        self.assertEqual(outcome("a", "== a\nok   x\n", 3).failures(), 1, "a crash before the last line")
        self.assertEqual(outcome("a", "", 124).failures(), 1, "time limit, no output")
        self.assertEqual(outcome("a", PASSED.format("a"), 1).failures(), 1, "exit code without a counted failure")

    def test_skipped_case(self):
        o = outcome("a", "== a (übersprungen, braucht Spieldaten)\nBESTANDEN (0 Fehler, 1 übersprungen)\n")
        self.assertTrue(o.skipped())
        self.assertEqual(o.failures(), 0)
        self.assertFalse(outcome("a", PASSED.format("a")).skipped())

    def test_filter_as_the_program(self):
        self.assertTrue(run_tests.selected("savegame_x", "game"))
        self.assertTrue(run_tests.selected("playthrough", "=playthrough"))
        self.assertFalse(run_tests.selected("playthrough_seeds", "=playthrough"))
        self.assertTrue(run_tests.selected("anything", ""))

    def test_sharded_case_and_order(self):
        jobs = run_tests.jobs_for(["a", "playthrough_seeds", "b", "c"], {"a": 1.0, "playthrough_seeds": 280.0, "b": 50.0})
        variable, count = run_tests.SHARDS["playthrough_seeds"]
        shards = [j.env[variable] for j in jobs if j.case == "playthrough_seeds"]
        self.assertEqual(sorted(shards), sorted(f"{i}/{count}" for i in range(count)), "every shard once")
        self.assertEqual([j.case for j in jobs][:2], ["c", "b"], "unknown time first, then the longest")
        self.assertEqual(jobs[-1].case, "a")

    def test_results_in_the_format_of_the_program(self):
        outcomes = [outcome("b", "== b\nFAIL x\n     Fortschritt k: 1 von 9\nFEHLGESCHLAGEN (1 Fehler, 0 übersprungen)\n", 1),
                    outcome("a", PASSED.format("a") + "     Fortschritt k: 5 von 9\n"),
                    outcome("s", "== s (übersprungen, braucht Spieldaten)\nBESTANDEN (0 Fehler, 1 übersprungen)\n"),
                    outcome("p", PASSED.format("p"), env={"SILVER_PLAY_SHARD": "0/2"}),
                    outcome("p", "== p\nFAIL seed\nFEHLGESCHLAGEN (1 Fehler, 0 übersprungen)\n", 1,
                            {"SILVER_PLAY_SHARD": "1/2"})]
        text = run_tests.results_json(["a", "b", "s", "p"], outcomes)
        # Byte for byte what anvil src/test_main.cpp write_results prints, also for empty lists.
        self.assertEqual(text, '{\n  "failures": 2,\n  "cases": {\n    "a": true,\n    "b": false,\n    "p": false\n  },\n'
                               '  "skipped": [\n    "s"\n  ],\n  "progress": {\n    "k": [1, 9]\n  }\n}\n')
        self.assertEqual(json.loads(text)["progress"], {"k": [1, 9]}, "the later case in the program's order wins")
        empty = run_tests.results_json(["a"], [outcome("a", PASSED.format("a"))])
        self.assertEqual(empty, '{\n  "failures": 0,\n  "cases": {\n    "a": true\n  },\n  "skipped": [\n  ],\n'
                                '  "progress": {\n  }\n}\n')


class WholeRun(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dir = Path(temp.name)
        self.exe = self.dir / "silver_test.exe"
        self.exe.write_bytes(b"MZ")
        for name in ("SLOTS_DIR", "TIMES", "RESULTS"):
            patcher = mock.patch.object(run_tests, name, self.dir / name.lower())
            patcher.start()
            self.addCleanup(patcher.stop)

    def run_all(self, outputs: dict[str, tuple[str, int]], program=None) -> tuple[int, str]:
        printed = io.StringIO()
        with mock.patch.object(run_tests.subprocess, "run", program or test_program(outputs)), \
                contextlib.redirect_stdout(printed):
            code = run_tests.run(self.exe, "game", "", 2)
        return code, printed.getvalue()

    def test_a_failed_case_fails_the_run(self):
        code, printed = self.run_all({"a": (PASSED.format("a"), 0), "report_x": (FAILED.format("report_x"), 1),
                                      "crash": ("== crash\n", 3)})
        self.assertEqual(code, 1, "exit code of run() and so of build.py")
        self.assertIn("FAIL crash\nFAIL report_x\nFEHLGESCHLAGEN (2 Fehler, 0 übersprungen)", printed)
        self.assertIn("FAIL Müller Жук", printed, "the output of the failed case")
        results = json.loads((self.dir / "results").read_text(encoding="utf-8"))
        self.assertEqual(results["cases"], {"a": True, "report_x": False, "crash": False})

    def test_a_green_run(self):
        code, printed = self.run_all({"a": (PASSED.format("a"), 0), "b": (PASSED.format("b"), 0)})
        self.assertEqual(code, 0)
        self.assertIn("BESTANDEN (0 Fehler, 0 übersprungen)", printed)
        self.assertNotIn(b"\r", (self.dir / "results").read_bytes(), "LF like anvil's write_results, also on Windows")
        self.assertFalse((self.dir / "slots_dir").exists(), "the copies of the program are removed")

    def test_each_job_runs_its_own_copy_in_its_own_slot(self):
        # The cases write fixed names beside the program and under its test-temp (unicode_path_*), so a job must not
        # run the program in .local/bin itself, and two jobs at once must never share a slot.
        cases = {c: (PASSED.format(c), 0) for c in ("a", "b", "c", "d")}
        answer = test_program(cases)
        lock, busy, calls = threading.Lock(), set(), []
        first_two_together = threading.Barrier(2, timeout=10)

        def run(command: list[str], cwd=None, **kwargs) -> subprocess.CompletedProcess:
            if command[1:] == ["--list"]:
                return answer(command, **kwargs)
            program = Path(command[0])
            with lock:
                calls.append((program, Path(cwd), program.is_file(), program in busy))
                busy.add(program)
                first = len(calls) <= 2
            if first:
                first_two_together.wait()  # both slots are in use at the same time
            with lock:
                busy.discard(program)
            return answer(command, **kwargs)

        code, _ = self.run_all(cases, run)
        self.assertEqual(code, 0)
        self.assertEqual(len(calls), len(cases))
        for program, cwd, existed, shared in calls:
            self.assertEqual(program.parent.parent, self.dir / "slots_dir", f"{program} is not a slot copy")
            self.assertEqual(program.name, self.exe.name)
            self.assertTrue(existed, f"{program} was copied before it ran")
            self.assertEqual(cwd, program.parent, "the case runs in its own slot")
            self.assertFalse(shared, f"{program} ran twice at once")
        self.assertEqual(len({program for program, *_ in calls}), 2, "one slot per job at once")

    def test_output_is_utf8(self):
        # Under -I Python ignores PYTHONIOENCODING and writes cp1252 into a pipe or file; machine.py, imported by
        # run_tests, switches to UTF-8, so a failed case with Cyrillic in its output cannot end in UnicodeEncodeError.
        self.assertEqual(sys.stdout.encoding, "utf-8")


if __name__ == "__main__":
    unittest.main()

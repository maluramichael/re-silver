"""uv run --no-project python -I tools/test_run_tests.py"""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_tests

Job, Outcome = run_tests.Job, run_tests.Outcome


def outcome(case: str, output: str, code: int = 0, env: dict | None = None) -> Outcome:
    return Outcome(Job(case, env or {}), output, code, 1.0)


PASSED = "== {0}\nok   a\n     0.1 s\nBESTANDEN (0 Fehler, 0 übersprungen)\n"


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


if __name__ == "__main__":
    unittest.main()

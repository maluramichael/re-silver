"""Test for progress.py: --record takes a fresh test run and leaves the state alone when the run is older than the
last line of the history or when its cases do not match those of tests/. A case that the program of this system lacks,
but the source has, keeps its last result. The chart, docs/progress.md and the README block follow from the committed
files alone, with any length of the history.
Works on a throwaway repository, no game data needed.

Call: uv run --no-project python -I tools/test_progress.py
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from datetime import datetime, timedelta
from pathlib import Path

SCRIPT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else Path(__file__).resolve().parent / "progress.py"
MACRO = re.search(r'^TEST_MACROS = \("(\w+)"', SCRIPT.read_text(encoding="utf-8"), re.M)[1]
ROW_TIME = datetime(2026, 12, 19, 12, 0).astimezone()
HISTORY = ("zeit,commit,funktionen,funktionen_gesamt,extra,extra_gesamt,quelle\n"
           f"{ROW_TIME.isoformat(timespec='minutes')},abc1234,2,2,0,0,gemessen\n")


class RecordTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.repo = Path(self._tmp.name)
        self.results = self.repo / ".local" / "bin" / "test-results.json"
        files = {"tools/progress.py": SCRIPT.read_text(encoding="utf-8"),
                 "progress/features.txt": "Area | One | case_one\nArea | Two | case_two\n",
                 "progress/results.json": json.dumps({"cases": ["case_one", "case_two"], "progress": {}}),
                 "progress/verlauf.csv": HISTORY,
                 "tests/test_a.cpp": f"{MACRO}(case_one) {{}}\n{MACRO}(case_two) {{}}\n",
                 "README.md": "# Game\n\n<!-- status:start -->\n<!-- status:end -->\n",
                 ".local/bin/test-results.json": json.dumps(
                     {"failures": 1, "cases": {"case_one": True, "case_two": False}, "skipped": [], "progress": {}})}
        for name, text in files.items():
            path = self.repo / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8", newline="\n")
        for cmd in (["init", "-q"], ["add", "tools"],
                    ["-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "core.hooksPath=.none",
                     "commit", "-qm", "t"]):
            subprocess.run(["git", *cmd], cwd=self.repo, check=True, stdin=subprocess.DEVNULL)

    def record(self, age: timedelta) -> subprocess.CompletedProcess:
        when = (ROW_TIME + age).timestamp()
        os.utime(self.results, (when, when))
        return subprocess.run([sys.executable, "-I", "-X", "utf8", "tools/progress.py", "--record"], cwd=self.repo,
                              stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8")

    def state(self) -> dict:
        return {p.relative_to(self.repo).as_posix(): p.read_bytes()
                for p in self.repo.rglob("*") if p.is_file() and ".git" not in p.parts}

    def test_older_run_changes_nothing(self):
        before = self.state()
        r = self.record(timedelta(days=-2))
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn("older than the last recorded state", r.stdout)
        self.assertEqual(self.state(), before)

    def test_fresh_run_is_recorded(self):
        r = self.record(timedelta(hours=1))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        rows = (self.repo / "progress/verlauf.csv").read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(rows), 3)
        self.assertEqual(rows[-1].split(",")[2:4], ["1", "2"])
        self.assertEqual(json.loads((self.repo / "progress/results.json").read_text(encoding="utf-8"))["cases"],
                         ["case_one"])

    def refused(self, cases: list[str], reason: str):
        self.results.write_text(json.dumps(
            {"failures": 0, "cases": dict.fromkeys(cases, True), "skipped": [], "progress": {}}), encoding="utf-8")
        before = self.state()
        r = self.record(timedelta(hours=1))
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn(reason, r.stdout)
        self.assertEqual({k: v for k, v in self.state().items() if v != before.get(k)}, {})

    def test_run_with_a_removed_case_changes_nothing(self):
        self.refused(["case_one", "case_two", "case_gone"], "has 1 cases that tests/ no longer has (case_gone)")

    def test_run_without_a_new_case_changes_nothing(self):
        self.refused(["case_one"], "lacks 1 cases of tests/ (case_two)")

    def test_files_left_out_on_a_system_are_not_required(self):
        (self.repo / "tests/CMakeLists.txt").write_text(
            'list(FILTER S EXCLUDE REGEX "/test_(display|setup)\\\\.cpp$")\n', encoding="utf-8")
        (self.repo / "tests/test_display.cpp").write_text(f"{MACRO}(case_window) {{}}\n", encoding="utf-8")
        r = self.record(timedelta(hours=1))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_case_of_another_system_keeps_its_result(self):
        (self.repo / "tests/test_a.cpp").unlink()
        source = self.repo / "tests" / "d3d" / "test_x.cpp"
        source.parent.mkdir(parents=True)
        # case_two with a macro of its own, as a game has it (RE_TEST_WINDOWS, RE_TEST_NEEDS)
        source.write_text(("SPIEL_TEST(case_one) {}\n#ifdef _WIN32\n  SPIEL_TEST_NEEDS(case_two, why()) {}\n"
                           "SPIEL_TEST(case_new) {}\n#endif\n"
                           "// SPIEL_TEST(case_off) {}\n"
                           "#define REPLAY(level) \\\n    SPIEL_TEST_DATA(replay_##level) { run(#level); }\nREPLAY(m01)\n"
                           "#define NAMED(name) \\\n    SPIEL_TEST(name) {}\n").replace("SPIEL_TEST", MACRO),
                          encoding="utf-8")
        (self.repo / "progress/results.json").write_text(json.dumps(
            {"cases": ["case_gone", "case_off", "case_two", "replay_m01"], "progress": {"scripts": [7, 9]}}),
            encoding="utf-8")
        self.results.write_text(json.dumps(
            {"failures": 0, "cases": {"case_one": True}, "skipped": [], "progress": {}}), encoding="utf-8")
        r = self.record(timedelta(hours=1))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        state = json.loads((self.repo / "progress/results.json").read_text(encoding="utf-8"))
        self.assertEqual(state, {"cases": ["case_one", "case_two", "replay_m01"], "progress": {"scripts": [7, 9]}})

    # --- chart, docs/progress.md and README block

    def write(self, *args: str, **env: str) -> subprocess.CompletedProcess:
        return subprocess.run([sys.executable, "-I", "-X", "utf8", "tools/progress.py", *args], cwd=self.repo,
                              env={**os.environ, **env}, stdin=subprocess.DEVNULL, capture_output=True, text=True,
                              encoding="utf-8")

    def text(self, name: str) -> str:
        return (self.repo / name).read_text(encoding="utf-8")

    def history(self, *states: tuple[str, int, int]):
        (self.repo / "progress/verlauf.csv").write_text(HISTORY.splitlines()[0] + "\n" + "".join(
            f"{when},abc1234,{done},{total},0,0,gemessen\n" for when, done, total in states), encoding="utf-8")

    def chart(self, *states: tuple[str, int, int]) -> str:
        self.history(*states)
        r = self.write()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(self.write("--check").returncode, 0)
        for name in ("docs/progress.svg", "docs/progress-dark.svg"):
            ET.fromstring(self.text(name))
            self.assertNotRegex(self.text(name), r"nan|inf|%")
        return self.text("docs/progress.svg")

    def test_history_without_a_row(self):
        chart = self.chart()
        self.assertIn("no recorded test run yet", chart)
        self.assertIn("2 of 2 known features tested", chart)
        self.assertIn("No recorded test run yet", self.text("README.md"))

    def test_history_of_one_day_is_a_point(self):
        for states in ([("2026-12-19T12:00+01:00", 1, 2)],
                       [("2026-12-19T12:00+01:00", 0, 2), ("2026-12-19T13:00+01:00", 1, 2)]):
            chart = self.chart(*states)
            self.assertEqual(chart.count("<circle"), 2)
            self.assertNotIn("<path", chart)
            self.assertEqual(chart.count("19 Dec 2026"), 1)

    def test_curve_has_the_last_state_of_each_day(self):
        chart = self.chart(("2026-12-01T09:00+01:00", 1, 40), ("2026-12-01T18:00+01:00", 10, 40),
                           ("2026-12-02T09:00+01:00", 10, 50), ("2026-12-05T09:00+01:00", 30, 60))
        paths = re.findall(r'<path d="([^"]+)" fill="none"', chart)
        self.assertEqual(len(paths), 2)  # known, tested
        # y axis 0 to 60: 286 is 0, 136 is 60
        for path, ends in zip(paths, (["186.0", "161.0", "136.0"], ["261.0", "261.0", "211.0"])):
            points = [path[1:].split("C")[0], *(c.split(" ")[-1] for c in path.split("C")[1:])]
            self.assertEqual([p.split(",")[1] for p in points], ends)
            self.assertEqual([p.split(",")[0] for p in points], ["62.0", "244.5", "792.0"])

    def test_large_numbers_keep_few_grid_lines(self):
        for most in (5, 60, 61, 155, 300, 301, 3940):
            lines = self.chart(("2026-12-01T09:00+01:00", 0, most), ("2026-12-02T09:00+01:00", 1, most)).count("<line")
            self.assertTrue(2 <= lines <= 7, (most, lines))

    def test_outputs_do_not_depend_on_time_zone_or_order_of_the_rows(self):
        states = [("2026-03-27T23:30+01:00", 0, 2), ("2026-03-30T00:30+02:00", 1, 2), ("2026-04-02T12:00+02:00", 2, 2)]
        self.chart(*states)
        before = self.state()
        self.history(*reversed(states))
        for zone in ("UTC", "America/New_York", "Asia/Tokyo"):
            self.assertEqual(self.write(TZ=zone).returncode, 0)
            after = self.state()
            self.assertEqual({k for k in after if after[k] != before.get(k)}, {"progress/verlauf.csv"})

    def test_check_covers_both_charts(self):
        self.write()
        self.assertEqual(self.write("--check").returncode, 0)
        for name in ("docs/progress.svg", "docs/progress-dark.svg"):
            old = self.text(name)
            (self.repo / name).unlink()
            r = self.write("--check")
            self.assertEqual(r.returncode, 1)
            self.assertIn(name, r.stdout)
            (self.repo / name).write_text(old, encoding="utf-8")

    def test_readme_block_is_short_and_the_areas_are_in_the_docs(self):
        self.write()
        readme, docs = self.text("README.md"), self.text("docs/progress.md")
        self.assertIn("**2 of 2 known features tested.** As of 19 Dec 2026, details in "
                      "[docs/progress.md](docs/progress.md).", readme)
        self.assertIn('srcset="docs/progress-dark.svg"', readme)
        self.assertIn('src="docs/progress.svg"', readme)
        self.assertNotIn("Area", readme)
        self.assertIn("| Area | 2 of 2 |", docs)
        self.assertIn('srcset="progress-dark.svg"', docs)
        for text in (readme, docs):
            self.assertNotIn("%", text.replace('width="100%"', ""))

    def test_second_number_is_only_in_the_docs(self):
        script = self.text("tools/progress.py")
        (self.repo / "tools/progress.py").write_text(
            re.sub(r"^EXTRA = .*", 'EXTRA = ("scripts", 9000, "script records")', script, flags=re.M), encoding="utf-8")
        self.write()
        self.assertIn("Script records: 0 of 9,000.", self.text("docs/progress.md"))
        self.assertNotIn("cript records", self.text("README.md") + self.text("docs/progress.svg"))

    def test_status_stays_below_what_you_get(self):
        block = "<!-- status:start -->\n<!-- status:end -->"
        (self.repo / "README.md").write_text(
            f"# Game\n\n> [!WARNING]\n> New.\n\n## What you get\n\n- A\n\n## Status\n\n{block}\n\n## Your ideas wanted\n",
            encoding="utf-8")
        self.write()
        self.assertEqual(re.findall(r"^## (.*)", self.text("README.md"), re.M),
                         ["What you get", "Status", "Your ideas wanted"])
        (self.repo / "README.md").write_text(f"# Game\n\n## Your ideas wanted\n\nTell us.\n\n## Status\n\n{block}\n",
                                             encoding="utf-8")
        self.write()
        self.assertEqual(re.findall(r"^## (.*)", self.text("README.md"), re.M), ["Status", "Your ideas wanted"])


if __name__ == "__main__":
    unittest.main()

"""Test for progress.py: --record takes a fresh test run and leaves the state alone when the run is older than the
last line of the history. Works on a throwaway repository, no game data needed.

Call: uv run --no-project python -I tools/test_progress.py
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from datetime import datetime, timedelta
from pathlib import Path

SCRIPT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else Path(__file__).resolve().parent / "progress.py"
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


if __name__ == "__main__":
    unittest.main()

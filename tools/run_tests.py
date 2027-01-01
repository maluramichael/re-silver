"""Runs silver_test.exe with one process per case, several at once, and writes the test-results.json of a full run.

    uv run --no-project python -I tools/run_tests.py [--game <folder>] [--jobs n] [--exe <test program>] [filter]

The test program runs its cases one after the other (anvil src/test_main.cpp); this script starts it once per case
with the exact filter "=name" and keeps --jobs of them running, the longest first by the times of the last run. Each
slot has its own copy of the program in .local/bin/run/<slot>, because the cases write fixed names beside it and under
its test-temp; the slots are removed after the run. The case playthrough_seeds is played in SHARDS processes
(SILVER_PLAY_SHARD, tests/test_playthrough.cpp).
Without a filter it writes .local/bin/test-results.json as the program itself would (tools/progress.py --record).
The filter means what it means to the program: a part of the name, or "=name" for exactly one case.
Exit code 1 when a case fails, crashes or nothing ran.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO

BIN = REPO / ".local/bin"
SLOTS_DIR = BIN / "run"
TIMES = BIN / "test-times.json"
RESULTS = BIN / "test-results.json"
# Cases that split their work over several processes: name -> (variable, number of processes).
SHARDS = {"playthrough_seeds": ("SILVER_PLAY_SHARD", 7)}
JOBS = 8
NO_WINDOW = 0x08000000 if machine.WINDOWS else 0  # CREATE_NO_WINDOW: no console window when started without one


@dataclass
class Job:
    case: str
    env: dict[str, str] = field(default_factory=dict)

    @property
    def label(self) -> str:
        return self.case + "".join(f" {k}={v}" for k, v in self.env.items())


@dataclass
class Outcome:
    job: Job
    output: str
    code: int
    seconds: float

    def failures(self) -> int:
        """Failed checks as the program counts them; a run without its last line (crash, time limit) counts one."""
        found = re.search(r"^(?:BESTANDEN|FEHLGESCHLAGEN) \((\d+) Fehler", self.output, re.M)
        if not found:
            return 1
        return max(int(found[1]), 1 if self.code else 0)

    def skipped(self) -> bool:
        return re.search(rf"^== {re.escape(self.job.case)} \(übersprungen", self.output, re.M) is not None

    def progress(self) -> list[tuple[str, int, int]]:
        return [(k, int(a), int(b)) for k, a, b in re.findall(r"^\s+Fortschritt (\S+): (-?\d+) von (-?\d+)$",
                                                               self.output, re.M)]


def selected(name: str, filter_: str) -> bool:
    """As the test program chooses (anvil src/test_main.cpp, selected)."""
    return name == filter_[1:] if filter_.startswith("=") else filter_ in name


def jobs_for(cases: list[str], last_times: dict[str, float]) -> list[Job]:
    """One job per case, a sharded case as several; the longest first, unknown ones before the known short ones."""
    jobs = []
    for case in cases:
        if case in SHARDS:
            variable, count = SHARDS[case]
            jobs += [Job(case, {variable: f"{i}/{count}"}) for i in range(count)]
        else:
            jobs.append(Job(case))

    def cost(job: Job) -> float:
        seconds = last_times.get(job.case, float("inf"))
        return seconds / SHARDS[job.case][1] if job.case in SHARDS else seconds

    return sorted(jobs, key=cost, reverse=True)


def results_json(cases: list[str], outcomes: list[Outcome]) -> str:
    """The text the test program writes after a run without a filter (anvil src/test_main.cpp, write_results)."""
    by_case: dict[str, list[Outcome]] = {}
    for o in outcomes:
        by_case.setdefault(o.job.case, []).append(o)
    ran = [c for c in cases if c in by_case and not all(o.skipped() for o in by_case[c])]
    skipped = [c for c in cases if c in by_case and all(o.skipped() for o in by_case[c])]
    progress: dict[str, tuple[int, int]] = {}
    for case in cases:  # in the order of the program: a later case overwrites a key
        for o in by_case.get(case, []):
            for key, done, total in o.progress():
                progress[key] = (done, total)
    def items(rows: list[str]) -> str:
        return "".join(("," if i else "") + "\n    " + row for i, row in enumerate(rows))

    def quoted(text: str) -> str:  # as json_escape there: backslash and quote escaped, control characters left out
        return '"' + "".join("\\" + c if c in '"\\' else c for c in text if ord(c) >= 0x20) + '"'

    passed = {c: not any(o.failures() for o in by_case[c]) for c in ran}
    return (f'{{\n  "failures": {sum(o.failures() for o in outcomes)},\n  "cases": {{'
            + items([f"{quoted(c)}: {'true' if passed[c] else 'false'}" for c in ran])
            + '\n  },\n  "skipped": [' + items([quoted(c) for c in skipped])
            + '\n  ],\n  "progress": {' + items([f"{quoted(k)}: [{v[0]}, {v[1]}]" for k, v in sorted(progress.items())])
            + "\n  }\n}\n")


def slot_programs(exe: Path, count: int) -> list[Path]:
    """A copy of the test program per slot."""
    programs = []
    for i in range(count):
        target = SLOTS_DIR / str(i) / exe.name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(exe, target)
        programs.append(target)
    return programs


def run(exe: Path, game: str, filter_: str, jobs: int) -> int:
    listed = subprocess.run([str(exe), "--list"], capture_output=True, encoding="utf-8", errors="replace")
    if listed.returncode:
        sys.exit(f"{exe} --list failed (exit {listed.returncode})")
    cases = [c for c in listed.stdout.splitlines() if c and selected(c, filter_)]
    if not cases:
        print(f"FAIL no case matches '{filter_}'")
        return 1
    last_times = json.loads(TIMES.read_text(encoding="utf-8")) if TIMES.is_file() else {}
    todo = jobs_for(cases, last_times)
    if not filter_:
        RESULTS.unlink(missing_ok=True)  # after a crash no old state may be recorded
    env = {**os.environ, "SILVER_BACKGROUND": "1"}
    begin = time.monotonic()
    outcomes: list[Outcome] = []

    def one(job: Job, program: Path) -> Outcome:
        start = time.monotonic()
        done = subprocess.run([str(program), game, "=" + job.case], env={**env, **job.env}, cwd=program.parent,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace",
                              creationflags=NO_WINDOW)
        return Outcome(job, done.stdout, done.returncode, time.monotonic() - start)

    try:
        free = slot_programs(exe, min(jobs, len(todo)))
        print(f"{len(cases)} cases in {len(todo)} processes, {len(free)} at once")
        with ThreadPoolExecutor(len(free)) as pool:
            running = {}
            while todo or running:
                while todo and free:
                    program = free.pop()
                    running[pool.submit(one, todo.pop(0), program)] = program
                finished, _ = wait(running, return_when=FIRST_COMPLETED)
                for future in finished:
                    free.append(running.pop(future))
                    o = future.result()
                    outcomes.append(o)
                    state = "übersprungen" if o.skipped() else "FAIL" if o.failures() else "ok"
                    print(f"{time.monotonic() - begin:6.1f} s  {state:<4} {o.job.label} ({o.seconds:.1f} s)", flush=True)
                    if o.failures():  # the whole output of a failed case at once, not at the end
                        print(o.output.rstrip() + f"\n     exit {o.code}\n", flush=True)
    finally:
        # A copy of the program per slot (7 MB) and the leftovers of its cases. A file that a stray process still
        # holds stays until the next run.
        shutil.rmtree(SLOTS_DIR, ignore_errors=True)

    times = {**last_times}
    for case in cases:
        spent = [o.seconds for o in outcomes if o.job.case == case]
        times[case] = round(sum(spent), 1)
    TIMES.write_text(json.dumps(times, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    if not filter_:
        RESULTS.write_text(results_json(cases, outcomes), encoding="utf-8", newline="\n")  # LF, as anvil writes it
        print(f"Results: {RESULTS}")
    failed = sorted({o.job.label for o in outcomes if o.failures()})
    skipped = sorted({o.job.case for o in outcomes if o.skipped()})
    failures = sum(o.failures() for o in outcomes)
    print("Slowest processes:")
    for o in sorted(outcomes, key=lambda o: o.seconds, reverse=True)[:10]:
        print(f"{o.seconds:9.1f} s  {o.job.label}")
    for label in failed:
        print(f"FAIL {label}")
    print(f"{'FEHLGESCHLAGEN' if failures else 'BESTANDEN'} ({failures} Fehler, {len(skipped)} übersprungen) "
          f"in {time.monotonic() - begin:.0f} s")
    return 1 if failures else 0


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("filter", nargs="?", default="")
    p.add_argument("--game", metavar="FOLDER")
    p.add_argument("--jobs", type=int, default=min(JOBS, os.cpu_count() or 1))
    p.add_argument("--exe", type=Path, default=BIN / ("silver_test.exe" if machine.WINDOWS else "silver_test"))
    o = p.parse_args(argv)
    game = o.game or machine.config()["game_dir"]
    return run(o.exe.resolve(), os.path.abspath(game), o.filter, max(1, o.jobs))


if __name__ == "__main__":
    sys.exit(main())

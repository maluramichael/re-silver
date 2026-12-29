"""Fortschritt der Engine messen, festhalten und als Chart zeigen.

Vorlage: re-playbook/templates/tools/progress.py (aus re-sacredgold, Kurve und Verlauf wie re-stta; HANDBUCH.md
Abschnitt 16). Im Projekt nur den Block "Projekt" unten anpassen.

Deterministisch: Die Ausgaben hängen nur an eingecheckten Dateien, gleicher Stand ergibt Byte für Byte dieselben
Ausgaben, auch auf GitHub ohne Spieldaten.
  Eingaben (eingecheckt):
  - progress/features.txt    Bereich | Funktion | Testfälle (eine Funktion zählt, wenn alle ihre Fälle bestanden)
  - progress/results.json    bestandene Fälle und Fortschrittszahlen aus dem letzten vollen Testlauf (--record)
  - progress/verlauf.csv     eine Zeile je aufgezeichnetem geänderten Stand
  Ausgaben (eingecheckt, nur von diesem Skript geschrieben):
  - docs/progress.svg        chart: a bar with the state of today, below it tested and known features, one point a day
  - docs/progress-dark.svg   the same for the dark mode of GitHub
  - docs/progress.md         Tabelle je Bereich
  - README.md                Block zwischen <!-- status:start --> und <!-- status:end -->, immer oben vor den Bildern

Aufzeichnen ist ein eigener Schritt mit Spieldaten: --record liest .local/bin/test-results.json (schreibt das
Testprogramm bei einem Lauf ohne Filter neben sich, re-sacredgold tests/main.cpp) und übernimmt es nur, wenn kein
Fall übersprungen wurde (ein Lauf ohne Spieldaten zählt nicht). A run older than the last line of verlauf.csv
is not taken either, nor one whose cases do not match tests/ (a build from before a rebase). A case that the program
lacks on this system (a test of Direct3D 9 on the Mac), but that the source in tests/ still has, keeps its last
result; the progress numbers of the last run are then kept too.
  {"failures": 0, "cases": {"name": true, ...}, "skipped": [...], "progress": {"schluessel": [erledigt, gesamt]}}

Aufruf:
  uv run --no-project python -I tools/progress.py            Ausgaben aus den Eingaben neu schreiben
  uv run --no-project python -I tools/progress.py --record   letzten vollen Testlauf übernehmen, dann schreiben
  uv run --no-project python -I tools/progress.py --run      Testprogramm im Hintergrundmodus, dann --record
  uv run --no-project python -I tools/progress.py --check    nichts schreiben, Exit 1, wenn Ausgaben veraltet sind
  uv run --no-project python -I tools/progress.py --backfill frühere Stände aus der Git-History rekonstruieren
Auf GitHub (ohne uv): python -I tools/progress.py --check
"""

from __future__ import annotations

import argparse
import csv
import html
import io
import json
import os
import re
import subprocess
import sys
from datetime import date, datetime
from pathlib import Path

# Projekt
GAME = "Silver"  # name of the game, title of the chart
TEST_EXE = "silver_test.exe"  # liegt in .local/bin
BACKGROUND_ENV = "SILVER_BACKGROUND"  # Hintergrundmodus für --run (HANDBUCH.md Abschnitt 18)
TEST_MACROS = ("SILVER_TEST", "SILVER_TEST_DATA")  # Makros, mit denen Testfälle registriert werden (für --backfill)
# Optional second number from "progress", shown only in docs/progress.md: (key, total, label) or None.
# re-sacredgold: ("script_host", 2203278, "script records with an effect").
EXTRA = None
# Commits auf master, an denen --backfill einen Stand rekonstruiert (Betreff beginnt so). Leer: jeder Commit.
BACKFILL_SUBJECTS: tuple[str, ...] = ()

REPO = Path(__file__).resolve().parent.parent
FEATURES = REPO / "progress" / "features.txt"
RESULTS = REPO / "progress" / "results.json"
HISTORY = REPO / "progress" / "verlauf.csv"
TEST_RESULTS = REPO / ".local" / "bin" / "test-results.json"
SVG = REPO / "docs" / "progress.svg"
SVG_DARK = REPO / "docs" / "progress-dark.svg"
MD = REPO / "docs" / "progress.md"
README = REPO / "README.md"
HEADER = ["zeit", "commit", "funktionen", "funktionen_gesamt", "extra", "extra_gesamt", "quelle"]


def parse_features(text: str) -> list[tuple[str, str, list[str]]]:
    out = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        area, name, tests = (p.strip() for p in line.split("|"))
        out.append((area, name, [] if tests == "-" else [t.strip() for t in tests.split(",")]))
    return out


def git(*args: str) -> str:
    return subprocess.run(["git", *args], cwd=REPO, capture_output=True, text=True, encoding="utf-8").stdout


def read_text(path: Path) -> str:
    # Zeilenenden vereinheitlichen: mit core.autocrlf kommen Dateien auf Windows mit CRLF aus dem Checkout.
    return path.read_text(encoding="utf-8").replace("\r\n", "\n") if path.exists() else ""


def load_history() -> list[dict]:
    text = read_text(HISTORY)
    return list(csv.DictReader(io.StringIO(text))) if text else []


def history_text(rows: list[dict]) -> str:
    rows = sorted(rows, key=lambda r: r["zeit"])
    buf = io.StringIO()
    w = csv.DictWriter(buf, fieldnames=HEADER, lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
    return buf.getvalue()


def load_results() -> dict:
    text = read_text(RESULTS)
    return json.loads(text) if text else {"cases": [], "progress": {}}


def measure(features, results: dict) -> dict:
    passed = set(results.get("cases", []))
    areas: dict[str, list] = {}
    for area, name, tests in features:
        done = bool(tests) and all(t in passed for t in tests)
        areas.setdefault(area, []).append((name, done, tests))
    extra = [0, 0]
    if EXTRA:
        extra = list(results.get("progress", {}).get(EXTRA[0], [0, EXTRA[1]]))
    return {"areas": areas, "extra": extra}


def count(m: dict) -> tuple[int, int]:
    return (sum(d for v in m["areas"].values() for _, d, _ in v), sum(len(v) for v in m["areas"].values()))


LIGHT = {"bg": "#ffffff", "ink": "#1f2328", "mute": "#59636e", "grid": "#d1d9e0", "tested": "#0969da"}
DARK = {"bg": "#0d1117", "ink": "#e6edf3", "mute": "#9198a1", "grid": "#30363d", "tested": "#4493f8"}


def day_text(day: str) -> str:
    """2026-12-05 as "5 Dec 2026", the same on every system and in every language."""
    d = date.fromisoformat(day)
    return f"{d.day} {'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split()[d.month - 1]} {d.year}"


def smooth_path(xs: list[float], ys: list[float]) -> str:
    """A curve through all points that never overshoots them (monotone cubic), so it shows no number that never was."""
    path = f"M{xs[0]:.1f},{ys[0]:.1f}"
    if len(xs) < 2:
        return path
    slope = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(len(xs) - 1)]
    inner = [0 if a * b <= 0 else 2 * a * b / (a + b) for a, b in zip(slope, slope[1:])]
    tangent = [slope[0], *inner, slope[-1]]
    for i in range(len(xs) - 1):
        h = (xs[i + 1] - xs[i]) / 3
        path += (f"C{xs[i] + h:.1f},{ys[i] + tangent[i] * h:.1f} "
                 f"{xs[i + 1] - h:.1f},{ys[i + 1] - tangent[i + 1] * h:.1f} {xs[i + 1]:.1f},{ys[i + 1]:.1f}")
    return path


def svg(rows: list[dict], done: int, total: int, color: dict[str, str]) -> str:
    """The bar shows done of total, the curve the history (sorted by time) with the last state of each day."""
    width, height, margin = 820, 330, 28
    full = width - 2 * margin
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" '
           'font-family="-apple-system,Segoe UI,Helvetica,Arial,sans-serif">',
           f'<rect width="{width}" height="{height}" rx="10" fill="{color["bg"]}" stroke="{color["grid"]}"/>']

    def text(x: float, y: float, s: str, size: int, fill: str = "ink", anchor: str = "start", weight: int = 400) -> None:
        out.append(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{color[fill]}" text-anchor="{anchor}" '
                   f'font-weight="{weight}">{html.escape(s)}</text>')

    text(margin, 36, GAME, 17, weight=600)
    text(width - margin, 36, f"{done} of {total} known features tested", 14, "mute", "end")
    out.append(f'<rect x="{margin}" y="54" width="{full}" height="16" rx="8" fill="{color["grid"]}"/>')
    if done:
        out.append(f'<rect x="{margin}" y="54" width="{max(16, full * done / total):.1f}" height="16" rx="8" '
                   f'fill="{color["tested"]}"/>')
    text(margin, 112, "Features over time", 13, weight=600)
    text(margin + 140, 112, "tested", 12, "tested", weight=600)
    text(margin + 190, 112, "known", 12, "mute")

    days = {r["zeit"][:10]: (int(r["funktionen"]), int(r["funktionen_gesamt"])) for r in rows}
    left, right, top, bottom = margin + 34, width - margin, 136, 286
    most = max([n for state in days.values() for n in state] or [total])
    step = 20 if most <= 60 else 50 * -(-most // 300)  # at most six steps
    y_max = max(1, -(-most // step)) * step

    def y(value: int) -> float:
        return bottom - (bottom - top) * value / y_max

    for value in range(0, y_max + 1, step):
        out.append(f'<line x1="{left}" x2="{right}" y1="{y(value):.1f}" y2="{y(value):.1f}" stroke="{color["grid"]}"/>')
        text(left - 8, y(value) + 4, str(value), 11, "mute", "end")
    if not days:
        text((left + right) / 2, (top + bottom) / 2 - 8, "no recorded test run yet", 13, "mute", "middle")
        return "\n".join([*out, "</svg>"]) + "\n"

    # Whole days, not timestamps: those would depend on the time zone of the machine.
    first, last = min(days), max(days)
    start = date.fromisoformat(first).toordinal()
    span = max(1, date.fromisoformat(last).toordinal() - start)
    xs = [left + (date.fromisoformat(d).toordinal() - start) / span * (right - left) for d in days]
    tested, known = ([y(state[i]) for state in days.values()] for i in (0, 1))
    if len(days) == 1:  # one point is no curve
        out.append(f'<circle cx="{xs[0]:.1f}" cy="{known[0]:.1f}" r="4" fill="none" stroke="{color["mute"]}" stroke-width="1.5"/>')
        out.append(f'<circle cx="{xs[0]:.1f}" cy="{tested[0]:.1f}" r="4" fill="{color["tested"]}"/>')
    else:
        curve = smooth_path(xs, tested)
        out.append(f'<path d="{curve}L{xs[-1]:.1f},{bottom}L{xs[0]:.1f},{bottom}Z" fill="{color["tested"]}" opacity=".14"/>')
        out.append(f'<path d="{smooth_path(xs, known)}" fill="none" stroke="{color["mute"]}" stroke-width="1.5" '
                   'stroke-dasharray="4 4"/>')
        out.append(f'<path d="{curve}" fill="none" stroke="{color["tested"]}" stroke-width="2.5" stroke-linecap="round"/>')
        text(right, bottom + 22, day_text(last), 11, "mute", "end")
    text(left, bottom + 22, day_text(first), 11, "mute")
    return "\n".join([*out, "</svg>"]) + "\n"


def picture(folder: str, alt: str) -> str:
    """The chart over the full width, light or dark as the reader has set GitHub."""
    return (f'<p align="center">\n<picture>\n<source media="(prefers-color-scheme: dark)" srcset="{folder}{SVG_DARK.name}">\n'
            f'<img src="{folder}{SVG.name}" alt="{alt}" width="100%">\n</picture>\n</p>')


STATUS_BLOCK = r"<!-- status:start -->.*?<!-- status:end -->"
# Was nicht vor dem Statusblock stehen darf: Galerie, Bilder (außer Badges: verlinkte Bilder "[![" und
# /assets/badge/, das Kopfbild docs/images/banner.*) und andere Überschriften (außer "What you get"). "Testers wanted" is
# the layout before 2026-12-29: without it the first run in a repo that still has it would tear the README apart.
BELOW_STATUS = re.compile(
    r"^(?:<!-- gallery:start -->|## (?!Status$|What you get$|Testers wanted$)|(?!\[!\[|[^\n]*(?:/assets/badge/|docs/images/banner\.))[^\n]*(?:!\[|<img\b))", re.M)


def place_status(text: str, block: str) -> str:
    """Der Statusblock steht ganz oben, unter Titel, Badges und Einleitung und vor den Bildern.
    Steht er schon dort, bleibt er an seiner Stelle, sonst wandert er samt Überschrift dorthin."""
    full = f"<!-- status:start -->\n{block}\n<!-- status:end -->"
    if "<!-- status:start -->" not in text:
        text = text.replace("## Status\n", "## Status\n\n<!-- status:start -->\n<!-- status:end -->\n", 1)
    found = re.search(STATUS_BLOCK, text, flags=re.S)
    if found and not BELOW_STATUS.search(text[: found.start()]):
        return text[: found.start()] + full + text[found.end():]
    rest = re.sub(rf"(?:^## Status\n+)?{STATUS_BLOCK}\n*", "", text, count=1, flags=re.S | re.M)
    first = BELOW_STATUS.search(rest)
    at = first.start() if first else len(rest)
    return rest[:at].rstrip("\n") + f"\n\n## Status\n\n{full}\n\n" + rest[at:]


def render(features, results: dict, rows: list[dict]) -> dict[Path, str]:
    """Alle Ausgaben als Text, nur aus den Eingaben (keine Uhr, kein Testlauf)."""
    rows = sorted(rows, key=lambda r: r["zeit"])  # --backfill adds the earlier states at the end
    m = measure(features, results)
    areas = m["areas"]
    done, total = count(m)
    e_done, e_total = m["extra"]
    summary = f"{done} of {total} known features tested"
    as_of = f"As of {day_text(rows[-1]['zeit'][:10])}" if rows else "No recorded test run yet"
    md = ["# Progress", "",
          "Generated by `tools/progress.py` from the last recorded full test run. \"Known\" is our own list of what the "
          "game can do (`progress/features.txt`). A feature counts as tested only when all of its test cases pass "
          "(`progress/results.json`). History: `progress/verlauf.csv`.", "",
          f"**{summary}.** {as_of}.", ""]
    if EXTRA:
        md += [f"{EXTRA[2].capitalize()}: {e_done:,} of {e_total:,}.", ""]
    md += [picture("", summary), "", "| Area | Tested | Features |", "|---|---|---|"]
    for area, items in areas.items():
        d = sum(x for _, x, _ in items)
        names = ", ".join(("**" + n + "**") if ok else n for n, ok, _ in items)
        md.append(f"| {area} | {d} of {len(items)} | {names} |")
    md += ["", "Bold: tested. Plain: open."]

    block = (f"**{summary}.** {as_of}, details in [docs/progress.md](docs/progress.md).\n\n"
             + picture("docs/", summary))
    return {SVG: svg(rows, done, total, LIGHT), SVG_DARK: svg(rows, done, total, DARK), MD: "\n".join(md) + "\n",
            README: place_status(read_text(README), block)}


def still_in_source(names: set[str]) -> set[str]:
    """The test cases among these names that the source in tests/ still registers, on any system."""
    # Any macro in capitals, not only TEST_MACROS: games register cases with their own ones (RE_TEST_WINDOWS(name),
    # RE_TEST_NEEDS(name, why)). Extra hits do no harm, only names that have passed before are asked for. Only at the
    # start of a line: a case that is commented out must not keep its old result.
    macro = re.compile(r"^[ \t]*[A-Z][A-Z0-9_]*\(\s*([\w#]+)\s*[,)]", re.M)
    found = [n for path in (REPO / "tests").rglob("*.cpp")
             for n in macro.findall(path.read_text(encoding="utf-8", errors="replace"))]
    # A macro can build the name (replay_##level, used as REPLAY(m01_a)): then the start of the name counts.
    known = "|".join(n.split("##")[0] + r"\w+" if "##" in n else n for n in found)
    return {n for n in names if known and re.fullmatch(known, n)}


def required_cases() -> set[str]:
    """The test cases that the test program has on every system: neither inside an #if nor in a file that
    tests/CMakeLists.txt leaves out on some system."""
    left_out = [r.replace("\\\\", "\\")
                for r in re.findall(r'EXCLUDE REGEX "([^"]+)"', read_text(REPO / "tests" / "CMakeLists.txt"))]
    # An #if, its end, or a case.
    mark = re.compile(rf"^[ \t]*(?:#[ \t]*(if|endif)|(?:{'|'.join(TEST_MACROS)})\(\s*(\w+)\s*\))", re.M)
    names = set()
    for path in (REPO / "tests").rglob("*.cpp"):
        if any(re.search(r, path.as_posix()) for r in left_out):
            continue
        # Without the macro definitions, a case in one of them has a placeholder for its name.
        text = re.sub(r"^[ \t]*#[ \t]*define\b(?:.*\\\n)*.*", "",
                      path.read_text(encoding="utf-8", errors="replace"), flags=re.M)
        depth = 0
        for m in mark.finditer(text):
            if m[1]:
                depth += 1 if m[1] == "if" else -1
            elif depth == 0:
                names.add(m[2])
    return names


def mismatch(ran: set[str]) -> str:
    """Why a run with these cases is not one of the current source, empty if it is."""
    # The age check in record() misses a build from before a rebase that ran after the last recorded state.
    for names, what in ((ran - still_in_source(ran), "has {} cases that tests/ no longer has"),
                        (required_cases() - ran, "lacks {} cases of tests/")):
        if names:
            return f"{what.format(len(names))} ({', '.join(sorted(names)[:3])})"
    return ""


def record(features, rows: list[dict]) -> tuple[dict, list[dict]] | None:
    if not TEST_RESULTS.exists():
        print(f"keine test-results.json: erst {TEST_EXE} ohne Filter mit Spieldaten laufen lassen (oder --run)")
        return None
    # A run from before the last recorded state is a leftover of an older build, for example .local/bin of a checkout
    # that has not been built for days. Taking it would replace newer results with older ones, and the pre-push hook
    # records on every push.
    if rows and TEST_RESULTS.stat().st_mtime < datetime.fromisoformat(rows[-1]["zeit"]).timestamp():
        print(f"test-results.json is older than the last recorded state ({rows[-1]['zeit']}), not taken: "
              "build and run the tests again (or --run)")
        return None
    raw = json.loads(TEST_RESULTS.read_text(encoding="utf-8"))
    if raw.get("skipped"):
        print(f"letzter Lauf ohne Spieldaten ({len(raw['skipped'])} Fälle übersprungen), nicht übernommen")
        return None
    ran = raw.get("cases", {})
    if why := mismatch(set(ran)):
        print(f"test-results.json {why}, not taken: build and run the tests again (or --run)")
        return None
    if raw.get("failures", 1):
        print(f"letzter Lauf mit {raw.get('failures')} Fehlern, Stand wird trotzdem übernommen")
    old = load_results()
    elsewhere = still_in_source(set(old.get("cases", [])) - set(ran))
    progress = {**(old.get("progress", {}) if elsewhere else {}), **raw.get("progress", {})}
    results = {"cases": sorted({k for k, v in ran.items() if v is True} | elsewhere),
               "progress": {k: progress[k] for k in sorted(progress)}}
    m = measure(features, results)
    d, tot = count(m)
    new = {"zeit": datetime.now().astimezone().isoformat(timespec="minutes"),
           "commit": git("rev-parse", "--short", "HEAD").strip(), "funktionen": d, "funktionen_gesamt": tot,
           "extra": m["extra"][0], "extra_gesamt": m["extra"][1], "quelle": "gemessen"}
    key = ("funktionen", "funktionen_gesamt", "extra", "extra_gesamt")
    if not rows or any(str(rows[-1][k]) != str(new[k]) for k in key) or rows[-1]["quelle"] != "gemessen":
        rows = rows + [new]
    return results, rows


def run_tests() -> None:
    exe = REPO / ".local" / "bin" / TEST_EXE
    env = dict(os.environ, **{BACKGROUND_ENV: "1"})
    # Spieldaten: game_dir aus .local/machine.json (nicht eingecheckt, tools/machine.example.json)
    game = json.loads((REPO / ".local" / "machine.json").read_text(encoding="utf-8"))["game_dir"]
    r = subprocess.run([str(exe), game], cwd=REPO, env=env, capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    print(r.stdout.strip().splitlines()[-2] if r.stdout.strip() else f"{TEST_EXE} ohne Ausgabe")


def backfill(features) -> list[dict]:
    """Frühere Stände: an Commits auf master die Testfälle, die es damals gab. Gepusht wurde nur mit bestandenem
    Test, also gilt ein vorhandener Fall als bestanden (Quelle "rekonstruiert")."""
    rows = []
    macro = re.compile(rf"\b(?:{'|'.join(TEST_MACROS)})\((\w+)\)")
    log = git("log", "--first-parent", "--format=%H %cI %s", "master").splitlines()
    for line in reversed(log):
        sha, when, subject = line.split(" ", 2)
        if BACKFILL_SUBJECTS and not subject.startswith(BACKFILL_SUBJECTS):
            continue
        names = set()
        for path in git("ls-tree", "-r", "--name-only", sha, "tests/").split():
            if path.endswith(".cpp"):
                names |= set(macro.findall(git("show", f"{sha}:{path}")))
        if not names:
            continue
        d, tot = count(measure(features, {"cases": sorted(names)}))
        rows.append({"zeit": when[:16] + when[19:], "commit": sha[:7], "funktionen": d, "funktionen_gesamt": tot,
                     "extra": 0, "extra_gesamt": EXTRA[1] if EXTRA else 0, "quelle": "rekonstruiert"})
    return rows


def main() -> int:
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--record", action="store_true")
    g.add_argument("--run", action="store_true")
    g.add_argument("--check", action="store_true")
    g.add_argument("--backfill", action="store_true")
    a = ap.parse_args()
    features = parse_features(read_text(FEATURES))
    results = load_results()
    rows = load_history()

    if a.backfill:
        rows = [r for r in rows if r["quelle"] != "rekonstruiert"] + backfill(features)
    if a.run:
        run_tests()
    if a.record or a.run:
        got = record(features, rows)
        if got is None:
            return 1
        results, rows = got
    outputs = render(features, results, rows)
    inputs = {RESULTS: json.dumps(results, indent=1, ensure_ascii=False) + "\n", HISTORY: history_text(rows)}

    if a.check:
        stale = [p.relative_to(REPO).as_posix() for p, text in outputs.items() if read_text(p) != text]
        if stale:
            print("Fortschritt veraltet, bitte tools/progress.py laufen lassen und committen: " + ", ".join(stale))
            return 1
        print("Fortschritt passt zum Stand")
        return 0

    for path, text in ({**inputs, **outputs} if (a.record or a.run or a.backfill) else outputs).items():
        path.parent.mkdir(exist_ok=True)
        if read_text(path) != text:
            path.write_text(text, encoding="utf-8", newline="\n")
    d, tot = count(measure(features, results))
    print(f"Funktionen {d} von {tot}; {len(rows)} Stände im Verlauf")
    return 0


if __name__ == "__main__":
    sys.exit(main())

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
  - docs/progress.svg        Kurve über die Zeit
  - docs/progress.md         Tabelle je Bereich
  - README.md                Block zwischen <!-- status:start --> und <!-- status:end -->, immer oben vor den Bildern

Aufzeichnen ist ein eigener Schritt mit Spieldaten: --record liest .local/bin/test-results.json (schreibt das
Testprogramm bei einem Lauf ohne Filter neben sich, re-sacredgold tests/main.cpp) und übernimmt es nur, wenn kein
Fall übersprungen wurde (ein Lauf ohne Spieldaten zählt nicht). A run older than the last line of verlauf.csv
is not taken either.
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
import io
import json
import os
import re
import subprocess
import sys
from datetime import datetime
from pathlib import Path

# Projekt
TEST_EXE = "silver_test.exe"  # liegt in .local/bin
BACKGROUND_ENV = "SILVER_BACKGROUND"  # Hintergrundmodus für --run (HANDBUCH.md Abschnitt 18)
TEST_MACROS = ("SILVER_TEST", "SILVER_TEST_DATA")  # Makros, mit denen Testfälle registriert werden (für --backfill)
# Optionale zweite Kurve aus "progress": (Schlüssel, Gesamtzahl, Beschriftung) oder None.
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


def pct(a: int, b: int) -> str:
    return f"{100 * a / b:.0f} %" if b else "-"


def svg(rows: list[dict]) -> str:
    """Anteil erledigter Funktionen (und der zweiten Zahl) über die Zeit, y-Achse 0 bis 100 %."""
    w, h, l, r, t, u = 720, 260, 44, 16, 16, 30
    grid = "".join(
        f'<line x1="{l}" x2="{w - r}" y1="{t + (100 - p) / 100 * (h - t - u)}" y2="{t + (100 - p) / 100 * (h - t - u)}" '
        f'stroke="#ddd"/><text x="{l - 6}" y="{t + (100 - p) / 100 * (h - t - u) + 4}" text-anchor="end">{p} %</text>'
        for p in (0, 25, 50, 75, 100)
    )
    head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" font-family="sans-serif" '
            f'font-size="11" fill="#555"><rect width="{w}" height="{h}" fill="#fff"/>{grid}')
    if not rows:
        return head + f'<text x="{l + 10}" y="{h / 2}">no recorded test run yet</text></svg>\n'
    ts = [datetime.fromisoformat(x["zeit"]).timestamp() for x in rows]
    t0, t1 = ts[0], max(ts[-1], ts[0] + 1)
    px = lambda s: l + (s - t0) / (t1 - t0) * (w - l - r)
    py = lambda p: t + (100 - p) / 100 * (h - t - u)

    def line(key: str, total: str, color: str, measured_only: bool = False) -> str:
        # Die zweite Zahl gibt es oft erst ab einem bestimmten Messfall: frühere Stände (0) nicht zeichnen.
        sel = [(s, x) for s, x in zip(ts, rows) if not measured_only or int(x[key] or 0) > 0]
        val = lambda x: 100 * int(x[key] or 0) / max(1, int(x[total] or 0))
        pts = " ".join(f"{px(s):.1f},{py(val(x)):.1f}" for s, x in sel)
        dots = "".join(f'<circle cx="{px(s):.1f}" cy="{py(val(x)):.1f}" r="2.5" fill="{color}"/>' for s, x in sel)
        return f'<polyline fill="none" stroke="{color}" stroke-width="2" points="{pts}"/>{dots}'

    first = rows[0]["zeit"][:16].replace("T", " ")
    last = rows[-1]["zeit"][:16].replace("T", " ")
    extra = ""
    if EXTRA:
        extra = (f'{line("extra", "extra_gesamt", "#e07b00", True)}'
                 f'<text x="{l + 370}" y="{h - 9}" fill="#e07b00">{EXTRA[2]}</text>')
    return (
        f'{head}{line("funktionen", "funktionen_gesamt", "#2a6fdb")}'
        f'<text x="{l}" y="{h - 9}">{first}</text><text x="{w - r}" y="{h - 9}" text-anchor="end">{last}</text>'
        f'<text x="{l + 150}" y="{h - 9}" fill="#2a6fdb">game features with a passing test</text>{extra}'
        "</svg>\n"
    )


STATUS_BLOCK = r"<!-- status:start -->.*?<!-- status:end -->"
# Was nicht vor dem Statusblock stehen darf: Galerie, Bilder (außer Badges: verlinkte Bilder "[![" und
# /assets/badge/, das Kopfbild docs/images/banner.*) und andere Überschriften (außer "Testers wanted" und
# "What you get").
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
    m = measure(features, results)
    areas = m["areas"]
    done, total = count(m)
    e_done, e_total = m["extra"]
    extra = f" {EXTRA[2].capitalize()}: {e_done:,} of {e_total:,} ({pct(e_done, e_total)})." if EXTRA else ""
    as_of = rows[-1]["zeit"][:16].replace("T", " ") if rows else "no recorded run"
    md = ["# Progress", "",
          "Generated by `tools/progress.py` from the last recorded full test run. A feature counts as done only when "
          "all of its test cases pass (list: `progress/features.txt`, results: `progress/results.json`). History: "
          "`progress/verlauf.csv`.", "",
          f"**Features: {done} of {total} ({pct(done, total)}).{extra}**", "", "![Progress](progress.svg)", "",
          "| Area | Done | Features |", "|---|---|---|"]
    for area, items in areas.items():
        d = sum(x for _, x, _ in items)
        names = ", ".join(("**" + n + "**") if ok else n for n, ok, _ in items)
        md.append(f"| {area} | {d} of {len(items)} | {names} |")
    md += ["", "Bold: done, with a passing test. Plain: open."]

    by_area = ", ".join(f"{a} {sum(x for _, x, _ in v)}/{len(v)}" for a, v in areas.items())
    block = (f"**Features: {done} of {total} ({pct(done, total)}).{extra}** {by_area}. As of {as_of}, details in "
             "[docs/progress.md](docs/progress.md).\n\n![Progress](docs/progress.svg)")
    return {SVG: svg(rows), MD: "\n".join(md) + "\n", README: place_status(read_text(README), block)}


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
    if raw.get("failures", 1):
        print(f"letzter Lauf mit {raw.get('failures')} Fehlern, Stand wird trotzdem übernommen")
    results = {"cases": sorted(k for k, v in raw.get("cases", {}).items() if v is True),
               "progress": {k: raw["progress"][k] for k in sorted(raw.get("progress", {}))}}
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

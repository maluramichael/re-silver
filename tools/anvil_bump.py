# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Hebt in einem Spiel den anvil-Tag an und lässt dort die Tests laufen (ersetzt sync-common.ps1 für den C++-Code).

Vorlage: re-playbook/templates/tools/anvil_bump.py (HANDBUCH.md Abschnitt 27). Nur Standardbibliothek, Aufruf mit
`uv run tools/anvil_bump.py`. Das Spiel bindet anvil per FetchContent auf einen festen Tag ein:

    FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.3.0)

  anvil_bump.py                        zeigt den eingetragenen und den neuesten Tag (ändert nichts)
  anvil_bump.py --to latest            neuesten Tag eintragen, dann Bau und Tests
  anvil_bump.py --to v0.2.0            diesen Tag eintragen (muss in anvil vorhanden sein)
  anvil_bump.py --to latest --dry-run  nur zeigen, was geändert würde
  anvil_bump.py --to latest --cmd "uv run --no-project python -I tools/check.py --full"   eigener Prüfbefehl

A game sets its own check in the block 'Project' (CHECK_COMMAND, CHECK_COMMAND_OTHER), --cmd wins over it.
Ohne --cmd und mit leerem Block läuft cmake im Ordner build/anvil-bump (configure, build, ctest). Schlägt der Befehl fehl, wird der alte Tag
wieder eingetragen und der Exitcode ist 1: ein Spiel läuft nie mit einem Tag, der seine Tests bricht.
Lokal live gegen einen Checkout, ohne Tag: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>.
"""

from __future__ import annotations

import argparse
import re
import os
import shlex
import subprocess
import sys
from pathlib import Path

REPO = "https://github.com/maluramichael/anvil.git"
# FetchContent_Declare(anvil ... GIT_TAG <tag> ...), auch über mehrere Zeilen, Name ohne Rücksicht auf Groß/klein.
DECLARE = re.compile(r"FetchContent_Declare\(\s*anvil\b(?P<body>.*?)\)", re.IGNORECASE | re.DOTALL)
TAG = re.compile(r"(?P<head>\bGIT_TAG\s+)(?P<tag>\S+)")
SEMVER = re.compile(r"^v(\d+)\.(\d+)\.(\d+)$")

# Project. The command that checks a raised tag, run like --cmd. Both empty: cmake configure, build and ctest.
CHECK_COMMAND = "uv run --no-project python -I tools/build.py"
CHECK_COMMAND_OTHER = "sh tools/build-mac.sh -t"


def tag_key(tag: str) -> tuple[int, int, int]:
    m = SEMVER.match(tag)
    if not m:
        raise ValueError(f"kein Tag der Form vX.Y.Z: {tag}")
    return int(m.group(1)), int(m.group(2)), int(m.group(3))


def newest(tags: list[str]) -> str:
    valid = [t for t in tags if SEMVER.match(t)]
    if not valid:
        raise ValueError("anvil hat keinen Tag der Form vX.Y.Z")
    return max(valid, key=tag_key)


def remote_tags(repo: str = REPO) -> list[str]:
    out = subprocess.run(["git", "ls-remote", "--tags", "--refs", repo], capture_output=True, text=True, check=True).stdout
    return [line.split("refs/tags/", 1)[1] for line in out.splitlines() if "refs/tags/" in line]


def find_declaration(root: Path) -> tuple[Path, str]:
    """Datei und eingetragener Tag der FetchContent_Declare(anvil ...)-Zeile (CMakeLists.txt, cmake/*.cmake)."""
    candidates = [root / "CMakeLists.txt", *sorted((root / "cmake").glob("*.cmake"))] if (root / "cmake").is_dir() else [root / "CMakeLists.txt"]
    for path in candidates:
        if not path.is_file():
            continue
        decl = DECLARE.search(path.read_text(encoding="utf-8"))
        if decl:
            tag = TAG.search(decl.group("body"))
            if tag:
                return path, tag.group("tag")
    raise ValueError(f"keine FetchContent_Declare(anvil ... GIT_TAG ...) in {root}")


def set_tag(path: Path, new_tag: str) -> str:
    """Trägt new_tag ein, liefert den alten Tag. Ändert nur den Tag in der anvil-Deklaration."""
    text = path.read_text(encoding="utf-8")
    decl = DECLARE.search(text)
    if not decl:
        raise ValueError(f"keine anvil-Deklaration in {path}")
    body = decl.group("body")
    tag = TAG.search(body)
    if not tag:
        raise ValueError(f"kein GIT_TAG in der anvil-Deklaration in {path}")
    new_body = body[: tag.start("tag")] + new_tag + body[tag.end("tag") :]
    start = decl.start("body")
    path.write_text(text[:start] + new_body + text[decl.end("body") :], encoding="utf-8", newline="")
    return tag.group("tag")


def default_commands() -> list[list[str]]:
    b = "build/anvil-bump"
    return [
        ["cmake", "-S", ".", "-B", b],
        ["cmake", "--build", b, "--config", "Release"],
        ["ctest", "--test-dir", b, "-C", "Release", "--output-on-failure"],
    ]


def check_commands(cmd: str | None, system: str) -> list[str | list[str]]:
    """--cmd, else the block 'Project' for this system (os.name), else cmake and ctest."""
    line = cmd or (system != "nt" and CHECK_COMMAND_OTHER) or CHECK_COMMAND
    if not line:
        return default_commands()
    # Unter Windows nimmt CreateProcess die Zeile selbst auseinander; shlex würde die \ in Pfaden schlucken.
    return [line if system == "nt" else shlex.split(line)]


def run_checks(root: Path, cmd: str | None) -> bool:
    for c in check_commands(cmd, os.name):
        print("$", c if isinstance(c, str) else " ".join(c), flush=True)
        if subprocess.run(c, cwd=root).returncode != 0:
            return False
    return True


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", default=".", help="Projektordner des Spiels (Standard: aktueller Ordner)")
    ap.add_argument("--to", metavar="TAG", help="vX.Y.Z oder latest; ohne --to wird nur angezeigt")
    ap.add_argument("--cmd", help="Prüfbefehl statt cmake/ctest")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    try:
        path, current = find_declaration(root)
        tags = remote_tags()
        latest = newest(tags)
        print(f"{path.relative_to(root)}: anvil {current}, neuester Tag {latest}")
        if not args.to:
            return 0
        target = latest if args.to == "latest" else args.to
        if target not in tags:
            raise ValueError(f"Tag {target} gibt es in {REPO} nicht")
    except (ValueError, subprocess.CalledProcessError) as e:
        print(f"anvil_bump: {e}", file=sys.stderr)
        return 2
    if target == current:
        print("schon auf diesem Tag")
        return 0
    if args.dry_run:
        print(f"würde {current} -> {target} eintragen und prüfen")
        return 0
    set_tag(path, target)
    print(f"{current} -> {target} eingetragen, prüfe ...")
    if run_checks(root, args.cmd):
        print(f"anvil {target}: Bau und Tests grün. Committen: git add {path.relative_to(root)}")
        return 0
    set_tag(path, current)
    print(f"anvil {target}: Prüfung fehlgeschlagen, {current} wieder eingetragen", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())

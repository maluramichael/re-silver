"""Starts a freshly built silver.exe right at the spot it is about, without menu and intro, with real mouse and
keyboard. The spots are in tools/try.txt, one line per feature. Without a name you get the list.

    uv run --no-project python -I tools/try.py                  list, then type a number or a name
    uv run --no-project python -I tools/try.py keller           starts it
    uv run --no-project python -I tools/try.py keller --shot    unseen: a picture to .local/shots after some seconds, then ends
    uv run --no-project python -I tools/try.py alle             all spots at once, each in its own window
    uv run --no-project python -I tools/try.py zuschauen [--count 4] [--speed 8]
                                       autopilots, each with its own seed, as tiles without focus and sound; Esc or X ends one

--card <nr> also puts the picture of --shot into ~/.claude/screenshots/re-silver/<nr>/.
Template: re-playbook templates, reference re-sacredgold tools/try.py.
"""
from __future__ import annotations

import argparse
import math
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hidden
import machine
from machine import REPO

BIN = REPO / ".local/bin"
EXE = BIN / "silver.exe"
SHOT_LIMIT_S = 120


def spots(text: str) -> dict[str, tuple[str, list[str]]]:
    """Name to description and switches, from the lines of tools/try.txt."""
    found = {}
    for line in text.splitlines():
        if line.strip() and not line.startswith("#"):
            name, description, switches = line.split("|", 2)
            found[name] = (description, switches.split())
    return found


def tiles(count: int, width: int, height: int) -> list[str]:
    """One "x,y,w,h" per window over the main screen, the task bar stays free."""
    columns = math.ceil(math.sqrt(count))
    rows = math.ceil(count / columns)
    w, h = width // columns, (height - 80) // rows
    return [f"{n % columns * w},{n // columns * h},{w},{h}" for n in range(count)]


def screen() -> tuple[int, int]:
    """Real pixels of the main screen."""
    if not machine.WINDOWS:
        sys.exit("try: zuschauen places its windows with Windows calls")
    import ctypes
    user = ctypes.windll.user32
    user.SetProcessDPIAware()
    return user.GetSystemMetrics(0), user.GetSystemMetrics(1)


def choose(known: dict) -> str:
    for number, (name, (description, _)) in enumerate(known.items(), 1):
        print(f"{number}  {name:<10} {description}")
    print("   alle       all at once")
    print("   zuschauen  autopilots as tiles")
    pick = input("Number or name: ").strip()
    return list(known)[int(pick) - 1] if pick.isdigit() and 0 < int(pick) <= len(known) else pick


def shoot(name: str, command: list[str], card: str) -> None:
    picture = REPO / f".local/shots/try-{name}.bmp"
    picture.parent.mkdir(parents=True, exist_ok=True)
    # -shot sets the background mode itself.
    process = hidden.popen([*command, "-shot", picture.as_posix(), "-shot-at", "3", "-quit", "6"], cwd=BIN)
    try:
        code = process.wait(SHOT_LIMIT_S)
    except subprocess.TimeoutExpired:
        process.kill()
        sys.exit(f"try: stopped after {SHOT_LIMIT_S} s")
    print(f"picture: {picture} (exit {code})")
    if card:
        keep = Path.home() / ".claude/screenshots/re-silver" / card
        keep.mkdir(parents=True, exist_ok=True)
        shutil.copy2(picture, keep)


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("name", nargs="?")
    p.add_argument("--shot", action="store_true")
    p.add_argument("--count", type=int, default=4)
    p.add_argument("--speed", default="8")
    p.add_argument("--card", default="")
    o = p.parse_args(argv)
    game = machine.config()["game_dir"]
    if not EXE.is_file():
        sys.exit("silver.exe is missing: uv run --no-project python -I tools/build.py")
    known = spots((REPO / "tools/try.txt").read_text(encoding="utf-8-sig"))
    name = o.name or choose(known)
    if name == "zuschauen":
        for n, place in enumerate(tiles(o.count, *screen())):
            subprocess.Popen([str(EXE), "-showcase", "-showcase-window", place, "-showcase-speed", o.speed,
                              "-autopilot-seed", str(n + 1), "-data", game], cwd=BIN)
        return
    if name != "alle" and name not in known:
        sys.exit(f"unknown: {name} (there are: {', '.join(known)}, alle, zuschauen)")
    for spot in known if name == "alle" else [name]:
        command = [str(EXE), "-data", game, *known[spot][1]]
        if o.shot:
            shoot(spot, command, o.card)
        else:
            subprocess.Popen(command, cwd=BIN)  # played by hand, meant to be seen


if __name__ == "__main__":
    main()

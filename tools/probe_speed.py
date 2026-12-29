"""Probe of the speed mode (docs/module-ablauf.md): same input, same tick, same picture. Every case runs normally, with
-speed 8 and with -headless; the pictures have to be byte for byte the same. Needs .local/bin/silver.exe and the game
data. One instance at a time, in the background and without sound.

    uv run --no-project python -I tools/probe_speed.py [--game <folder>] [--out <folder>]
"""
from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hidden
import machine
from machine import REPO

CASES = (
    # a room with room animations, walking, magic and foes
    ("boiler", 450, ["-game", "gno/boilarea", "-orbs", "0,1", "-enemy", "fsgrunt:-1200,1000",
                     "-input", "wait,1;click,200,330;wait,3;ctrlclick,420,260;wait,2;key,f1"]),
    # a new game: prologue, David's house and the training fight with both autopilots
    ("newgame", 3600, ["-game", "-autopilot", "-combat-bot"]),
    # the flow of the game: title film, main menu, start, game menu
    ("shell", 500, ["-shell", "-skipintro", "-input", "wait,6;click,320,353;wait,8;key,esc"]),
)
MODES = (("normal", []), ("speed8", ["-speed", "8"]), ("headless", ["-headless"]))


def different(hashes: dict[str, str]) -> bool:
    return len(set(hashes.values())) != 1


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--game", metavar="FOLDER")
    p.add_argument("--out", type=Path, default=REPO / ".local/probe-speed", metavar="FOLDER")
    o = p.parse_args(argv)
    game = o.game or machine.config()["game_dir"]
    out = o.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    exe, log = REPO / ".local/bin/silver.exe", REPO / ".local/bin/silver.log"

    failed = False
    for case, tick, args in CASES:
        hashes = {}
        for mode, more in MODES:
            shot = out / f"{case}-{mode}.bmp"
            shot.unlink(missing_ok=True)
            process = hidden.popen([str(exe), "-data", game, "-mute", "-shot", str(shot), "-shot-tick", str(tick),
                                    "-quit-tick", str(tick), *args, *more])
            try:
                process.wait(600)
            except subprocess.TimeoutExpired:
                process.kill()
                sys.exit(f"{case} {mode}: does not come to an end")
            if not shot.is_file():
                sys.exit(f"{case} {mode}: no picture, see {log}")
            hashes[mode] = hashlib.sha256(shot.read_bytes()).hexdigest()
            times = [line for line in log.read_text(encoding="utf-8", errors="replace").splitlines()
                     if "s Spielzeit in" in line]
            print(f"{case:<8} {mode:<8} {hashes[mode][:12].upper()}  {times[-1] if times else ''}")
        if different(hashes):
            print(f"FAILED: {case}: the pictures differ")
            failed = True
    if failed:
        sys.exit("probe_speed failed")
    print(f"all cases byte for byte the same, pictures in {out}")


if __name__ == "__main__":
    main()

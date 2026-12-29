"""Co-op with two real, hidden silver.exe on this computer (docs/coop.md).

The host opens a room with a foe in it, the guest joins over 127.0.0.1. Both walk, both fight, the foe falls, then the
guest waits at the exit until the host comes along. Both write every tick they show into silver.log; what they say
about the same tick has to be the same.

  uv run --no-project python -I tools/coop_smoke.py [--exe <silver.exe>] [--game <game folder>] [--out-dir <folder>]

Without --game: game_dir from .local/machine.json. Nothing appears on the screen, the pictures come from the engine.
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hidden  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
ROOM, EXIT, NEXT_ROOM = "gno/screen5", 1, "gno/screen4"
SECONDS = 36
STATE = re.compile(r"Koop-Takt (\d+) (\S+) (.*)")
ACTOR = re.compile(r"(\S+):(\d),(-?\d+),(-?\d+),(-?\d+)")  # id:player,x,z,hp


def start(name: str, exe: Path, game: Path, out: Path, args: list[str]):
    folder = out / name
    folder.mkdir(parents=True, exist_ok=True)
    own = folder / "silver.exe"  # silver.log lies beside the exe, so each side gets its own
    shutil.copy2(exe, own)
    (folder / "silver.log").unlink(missing_ok=True)
    return hidden.popen([str(own), "-data", str(game), "-mute", "-scale", "1", "-quit", str(SECONDS), *args],
                        cwd=folder)


def states(folder: Path) -> dict[int, tuple[str, dict, bool]]:
    text = (folder / "silver.log").read_bytes().decode("utf-8", "replace")
    out = {}
    for tick, room, rest in STATE.findall(text):
        actors = {f"{i}#{n}": (int(p), int(x), int(z), int(hp))
                  for n, (i, p, x, z, hp) in enumerate(ACTOR.findall(rest))}
        out[int(tick)] = (room, actors, "waiting" in rest)
    return out


def way(track: list[tuple]) -> int:
    return max((abs(a[1] - track[0][1]) + abs(a[2] - track[0][2]) for a in track), default=0)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", type=Path, default=REPO / ".local/bin/silver.exe")
    ap.add_argument("--game", type=Path)
    ap.add_argument("--out-dir", type=Path, default=REPO / ".local/coop-smoke")
    args = ap.parse_args()
    game = args.game or Path(json.loads((REPO / ".local/machine.json").read_text(encoding="utf-8"))["game_dir"])
    out = args.out_dir.resolve()
    problems = []

    def check(ok, text):
        print(("ok   " if ok else "FAIL ") + text)
        if not ok:
            problems.append(text)

    host = start("host", args.exe, game, out, [
        "-game", ROOM, "-state", "2", "-arrive", str(EXIT), "-coop-host", "-combat-bot", "-equip", "16",
        "-enemy", "156:1530,1000",
        "-input", f"wait,5;shot,{(out / 'host-fight.bmp').as_posix()};wait,8;walk,1520,3100,900;wait,11;"
                  f"shot,{(out / 'host-wait.bmp').as_posix()};exit,{EXIT};wait,10;"
                  f"shot,{(out / 'host-next.bmp').as_posix()}"])
    time.sleep(2)  # the host has to listen first
    guest = start("guest", args.exe, game, out, [
        "-coop-join", "127.0.0.1", "-combat-bot",
        "-input", f"wait,3;shot,{(out / 'guest-fight.bmp').as_posix()};wait,13;exit,{EXIT};wait,7;"
                  f"shot,{(out / 'guest-wait.bmp').as_posix()};wait,10;"
                  f"shot,{(out / 'guest-next.bmp').as_posix()}"])
    for process in (host, guest):
        try:
            process.wait(SECONDS + 30)
        finally:
            if process.poll() is None:
                process.kill()

    h, g = states(out / "host"), states(out / "guest")
    both = sorted(set(h) & set(g))
    check(len(both) > 300, f"the guest saw {len(both)} ticks of the host")
    wrong = [t for t in both if h[t] != g[t]]
    check(not wrong, f"the same room, places and health in all of them (different: {wrong[:5]})")
    here = [t for t in both if h[t][0] == ROOM]
    guest_hero = [a for t in here for a in h[t][1].values() if a[0] == 1]
    david = [a for t in here for i, a in h[t][1].items() if i.startswith("HDAVID")]
    check(way(david) > 100, f"David walked {way(david)}")
    check(way(guest_hero) > 100, f"the guest walked {way(guest_hero)}")
    foes = [[a[3] for i, a in h[t][1].items() if i.startswith("foe")] for t in here]
    check(any(f and f[0] > 0 for f in foes) and (not foes[-1] or max(foes[-1]) <= 0), "the foe fell")
    waited = sum(h[t][2] for t in here)
    check(waited > 30, f"the guest waited {waited} ticks at the exit")
    check(bool(both) and h[both[-1]][0] == NEXT_ROOM and any(a[0] == 1 for a in h[both[-1]][1].values()),
          f"both went on into {NEXT_ROOM}")
    print("OK" if not problems else f"{len(problems)} problems, logs and pictures in {out}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

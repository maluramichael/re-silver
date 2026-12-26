"""Takes the gallery pictures of the README and writes the gallery.

    uv run --no-project --with pillow python -I tools/shots.py [--only a,b] [--copy <folder>]   needs the game data
    uv run --no-project python -I tools/shots.py --check        gallery fits docs/images/shots.txt, all pictures there
    uv run --no-project python -I tools/shots.py --readme       writes only the gallery, takes no pictures

Template: re-playbook/templates/tools/shots.py (handbook 21). A project changes only the block "Project" and writes
docs/images/shots.txt, one line each:  name | caption (English) | arguments of the engine
    menu   | Main menu               | -mode menu -shot-at 4
    chapel | The hero at the chapel  | -level 1 -cam 1200,800 -shot-at 6
Every picture: engine in background mode (no window, no focus, no sound), fixed size, from its own frame buffer, saved
as docs/images/<name>.jpg. The engine must be deterministic then: the same scene gives the same picture.
The gallery stands between <!-- gallery:start --> and <!-- gallery:end --> in the README, two columns.

re-silver differs from the template: every start goes through tools/hidden.py, the arguments hold the placeholders
{out} (picture file), {saves} (.local/playthrough, made by the playthrough test), {ini} (docs/images/shots.ini) and
{game}; a line that starts with "launcher" starts the launcher, and the game folder comes from .local/machine.json.
"""
import argparse
import html
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# Project
EXE = {"win32": ".local/bin/silver.exe", "darwin": ".local/bin-mac/silver"}  # below the repo, by sys.platform
# The launcher looks for re-silver.exe beside itself (the name the setup gives the game), so both are copied there.
APP = ".local/shots/app"
LIMIT_S = 120  # per picture
WIDTH = 1024  # of the JPEG files, smaller pictures stay as they are
PIXEL = False  # pixel art: nearest neighbour

IMAGES = REPO / "docs/images"
README = REPO / "README.md"
BLOCK = re.compile(r"<!-- gallery:start -->.*?<!-- gallery:end -->", re.S)


def read_list(text: str) -> list[tuple[str, str, list[str]]]:
    shots = []
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, caption, args = (part.strip() for part in (line + "||").split("|")[:3])
        if not re.fullmatch(r"[a-z0-9-]+", name):
            raise SystemExit(f"shots.txt: name '{name}' may only have a-z, 0-9 and -")
        shots.append((name, caption, shlex.split(args, posix=True)))
    return shots


def picture(name: str) -> str:
    return f"{name}.{'png' if name == 'launcher' else 'jpg'}"


def gallery(shots) -> str:
    """HTML: a Markdown table always has a header row, GitHub shows it as an empty line above the pictures."""
    rows = ["<table>"]
    for i in range(0, len(shots), 2):
        rows.append("<tr>")
        for name, caption, _ in shots[i:i + 2]:
            text = html.escape(caption, quote=True)
            rows.append(f'<td width="50%"><img src="docs/images/{picture(name)}" alt="{text}"><br>{text}</td>')
        rows.append("</tr>")
    return "\n".join([*rows, "</table>"])


def with_gallery(text: str, shots) -> str:
    block = f"<!-- gallery:start -->\n{gallery(shots)}\n<!-- gallery:end -->"
    if BLOCK.search(text):
        return BLOCK.sub(lambda _: block, text)
    return f"{text.rstrip()}\n\n## Screenshots\n\n{block}\n"


def write_readme(shots) -> None:
    README.write_bytes(with_gallery(README.read_text(encoding="utf-8"), shots).encode())


def check(shots) -> int:
    bad = [f"missing: docs/images/{picture(name)}" for name, _, _ in shots if not (IMAGES / picture(name)).is_file()]
    text = README.read_text(encoding="utf-8")
    if with_gallery(text, shots) != text:
        bad.append("the gallery in README.md does not fit docs/images/shots.txt: tools/shots.py --readme")
    print("\n".join(bad) if bad else f"gallery fits ({len(shots)} pictures)")
    return 1 if bad else 0


def main_worktree() -> Path:
    git = subprocess.run(["git", "-C", str(REPO), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                         capture_output=True, text=True, check=True)
    return Path(git.stdout.strip()).parent


def game_folder() -> Path:
    # A work tree has no .local/machine.json of its own: then the one of the main work tree.
    for root in (REPO, main_worktree()):
        config = root / ".local/machine.json"
        if config.is_file():
            return Path(json.loads(config.read_text(encoding="utf-8-sig"))["game_dir"])
    raise SystemExit("no .local/machine.json: copy tools/machine.example.json and fill it in, or set GAME_DIR")


def command(args: list[str], game: Path, raw: Path) -> list[str]:
    """The command line behind tools/hidden.py for one line of shots.txt."""
    values = {"{out}": str(raw), "{game}": str(game), "{saves}": str(REPO / ".local/playthrough"),
              "{ini}": str(IMAGES / "shots.ini")}
    out = []
    for arg in args:
        for key, value in values.items():
            arg = arg.replace(key, value)
        out.append(arg)
    if out[:1] == ["launcher"]:
        return [str(REPO / APP / ("re-silver-launcher" + Path(EXE[sys.platform]).suffix)), "-background", *out[1:]]
    return [str(REPO / EXE[sys.platform]), "-data", str(game), *out]


def take(shots, copy: Path | None) -> list[str]:
    from PIL import Image
    if sys.platform not in EXE:
        raise SystemExit(f"no engine for {sys.platform} in EXE")
    data = Path(os.environ.get("GAME_DIR") or game_folder())
    for path in (REPO / EXE[sys.platform], data):
        if not path.exists():
            raise SystemExit(f"not there: {path}")
    stamp, failed = time.strftime("%Y%m%d-%H%M%S"), []
    # The raw pictures stay as evidence, nobody deletes them.
    keep = Path.home() / ".claude/screenshots" / "re-silver" / "gallery" / stamp
    keep.mkdir(parents=True, exist_ok=True)
    tmp = REPO / ".local/shots"
    tmp.mkdir(parents=True, exist_ok=True)
    if any(args[:1] == ["launcher"] for _, _, args in shots):
        game_exe = REPO / EXE[sys.platform]
        app = REPO / APP
        app.mkdir(parents=True, exist_ok=True)
        shutil.copy2(game_exe, app / ("re-silver" + game_exe.suffix))
        shutil.copy2(game_exe.parent / ("re-silver-launcher" + game_exe.suffix), app)
    for name, _, args in shots:
        raw = tmp / f"{name}.bmp"
        raw.unlink(missing_ok=True)
        code = subprocess.run([sys.executable, "-I", str(REPO / "tools/hidden.py"), "--timeout", str(LIMIT_S),
                               *command(args, data, raw)], stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL).returncode
        if not raw.is_file():
            print(f"{name}: no picture ({code})")
            failed.append(name)
            continue
        with Image.open(raw) as source:
            width = min(WIDTH, source.width)  # the launcher window is narrower
            size = (width, round(source.height * width / source.width))
            small = source.convert("RGB").resize(size, Image.NEAREST if PIXEL else Image.LANCZOS)
        target = IMAGES / picture(name)
        small.save(target, **({"optimize": True} if target.suffix == ".png" else {"quality": 88}))
        shutil.move(raw, keep / raw.name)  # the home folder can be on another drive
        if copy:
            copy.mkdir(parents=True, exist_ok=True)
            small.save(copy / f"{stamp}-{target.name}")
        print(f"{name}: docs/images/{target.name}")
    return failed


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--readme", action="store_true")
    parser.add_argument("--only", default="")
    parser.add_argument("--copy", type=Path)
    options = parser.parse_args()
    shots = read_list((IMAGES / "shots.txt").read_text(encoding="utf-8"))
    if options.check:
        return check(shots)
    failed = []
    if not options.readme:
        only = [n for n in options.only.split(",") if n]
        unknown = set(only) - {name for name, _, _ in shots}
        if unknown:
            raise SystemExit(f"not in shots.txt: {', '.join(sorted(unknown))}")
        failed = take([s for s in shots if not only or s[0] in only], options.copy)
    write_readme(shots)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

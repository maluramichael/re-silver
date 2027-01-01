# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Finds code in a game that anvil offers: shared code lives once in anvil, the games keep no copy.

Template: re-playbook/templates/tools/anvil_first.py, copied into a game as tools/anvil_first.py without any change.

    uv run --no-project python -I tools/anvil_first.py                      report every finding, exit 0
    ... anvil_first.py --block sound --gate      one block, exit 1 if there is a finding (acceptance of a game card)
    ... anvil_first.py --list-blocks             the block names, their detector and their anvil files

Two detectors over the tracked .h/.cpp/.c/.mm files under engine/, app/, launcher/, setup/ and src/ (third_party/,
tools/oracle/ and tests are left out):
  1. markers: a system call or a constant that only the block needs, or a file named like the anvil header
     (longer than THIN_LINES, so a thin header of `using` lines is fine)
  2. copies: a run of RUN_LINES lines of code or more that is the same as in the block's files of anvil (comments,
     preprocessor lines, numbers and string contents do not count). The anvil source is --anvil, else the first of
     ANVIL_PLACES.

Exceptions in tools/anvil_first.txt, one per line, always with the reason:
    <block>      <reason>     the block is not looked for
    <path glob>  <reason>     the files are not looked at by either detector (`*` also matches `/`: src/**)

On GitHub no anvil source exists before the build: --source-optional (check.py, check.sh) then judges the markers alone.

Exit code 0: done (without --gate also with findings). 1: --gate and findings. 2: it could not be checked (no anvil
source with --gate, a block that the anvil source does not have, unknown block, bad exception line).
"""
from __future__ import annotations

import argparse
import hashlib
import re
import subprocess
import sys
from collections import Counter
from fnmatch import fnmatchcase
from pathlib import Path

FOLDERS = ("engine", "app", "launcher", "setup", "src")
NAME_RULE_FOLDERS = ("engine", "app", "setup", "src")
EXTENSIONS = (".h", ".cpp", ".c", ".mm")
ANVIL_TOPS = ("include", "src", "win32", "sdl")
ANVIL_PLACES = (".local/build/_deps/anvil-src", "build/_deps/anvil-src", "../anvil")
EXCEPTIONS = "tools/anvil_first.txt"
THIN_LINES = 15
RUN_LINES = 12


def block(name: str, header: str, files: str = "", marker: str = "", names: str = "") -> tuple:
    """One block: the header to use, anvil's files (globs), the marker and the file names that give it away."""
    files = files or f"include/re/{name}.h src/{name}.cpp"
    return name, (header, re.compile(marker) if marker else None, frozenset(names.split()), tuple(files.split()))


def both(name: str) -> str:
    return f"{name}.h {name}.cpp"


INFLATE = "include/re/inflate.h src/inflate.cpp"

BLOCKS = dict([
    block("bytes", "re/bytes.h", names="bytes.h"),
    block("com_ptr", "re/com_ptr.h", names="com_ptr.h"),
    block("lock", "re/lock.h", names="lock.h"),
    block("log", "re/log.h"),
    block("clock", "re/clock.h"),
    block("os", "re/os.h"),
    block("files", "re/file.h", "include/re/file.h src/file*.cpp include/re/ci_path.h"),
    block("ini", "re/ini.h", marker=r"(Get|Write)PrivateProfile", names=both("ini")),
    block("crc32", "re/inflate.h", INFLATE, marker=r"(?i:0xEDB88320)"),
    block("inflate", "re/inflate.h", names=both("inflate")),
    block("deflate", "re/deflate.h", names=both("deflate")),
    block("sha256", "re/sha256.h", names=both("sha256")),
    block("png", "re/png.h", names=both("png")),
    block("sim_math", "re/sim_math.h", names="sim_math.h"),
    block("wire", "re/wire.h"),
    block("lobby_protocol", "re/lobby_protocol.h", names=both("lobby_protocol")),
    block("sound", "re/audio_output.h",
          "include/re/audio_output.h include/re/audio_options.h include/re/*/audio_output.h win32/audio_output.* "
          "sdl/audio_output.*", marker=r"DirectSoundCreate|waveOutOpen"),
    block("mixer", "re/mixer.h", "include/re/mixer.h src/mixer.cpp include/re/pcm_feed.h src/pcm_feed.*",
          names=both("mixer")),
    block("wave", "re/wave.h", marker=r"kImaStep|ima_step_table", names=both("wave")),
    block("smacker", "re/smacker.h", marker=r"SMK2", names=both("smacker")),
    block("window", "re/window.h",
          "include/re/window.h include/re/window_types.h include/re/*/window.h win32/window*.cpp sdl/window.cpp",
          marker=r"CreateWindowEx[AW]|RegisterClass(Ex)?[AW]"),
    block("present_d3d9", "re/win32/present_d3d9.h", "include/re/win32/present_d3d9.h win32/present_d3d9.cpp"),
    block("text", "re/system_font.h", "include/re/system_font.h src/text/system_font_freetype.cpp",
          marker=r"FT_Init_FreeType"),
    block("system_font", "re/system_font.h", "src/text/system_font_gdi.cpp src/text/system_font_coretext.mm"),
    block("setup", "re/setup.h", "include/re/setup.h src/setup/*", marker=r"SHBrowseForFolder"),
    block("launcher", "re/launcher/standard.h", "include/re/launcher/standard.h src/launcher/standard.cpp"),
    block("settings", "re/settings_keys.h", "include/re/settings_keys.h"),
    block("menu", "re/menu_standard.h", "include/re/menu_standard.h include/re/menu.h"),
    block("gamepad", "re/gamepad.h", "include/re/gamepad.h include/re/*/gamepad.h win32/gamepad.* sdl/gamepad.*"),
    block("key_names", "re/key_names.h"),
    block("user_dir", "re/user_dir.h"),
])


# ---------------------------------------------------------------- fingerprints (from tools/atlas/atlas.py of the playbook)

K = 40          # tokens per window
MIN_WORDS = 9   # different identifiers in a window; keeps number tables and include lists out
TOKEN = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'|[A-Za-z_]\w*|\.?\d[\w.\']*|::|->|&&|\|\||[^\s\w]')
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/|("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\')', re.S)
MASK = (1 << 61) - 1


def strip_comments(text: str) -> str:
    return COMMENT.sub(lambda m: m.group(1) if m.group(1) else "\n" * m.group(0).count("\n") or " ", text)


def tokens(text: str) -> tuple[list[str], list[int], list[int]]:
    """Tokens, the number of their line of code, and the line in the file of every line of code.
    Comments and preprocessor lines are left out; numbers and strings become one token each."""
    toks, lines, in_file = [], [], []
    for at, line in enumerate(strip_comments(text).split("\n"), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        in_file.append(at)
        for t in TOKEN.findall(line):
            c = t[0]
            toks.append("S" if c in "\"'" else "0" if c.isdigit() or (c == "." and len(t) > 1) else t)
            lines.append(len(in_file))
    return toks, lines, in_file


def fingerprints(text: str) -> tuple[list[tuple[int, int, int]], list[int]]:
    """(hash, first, last line of code) of every window, and the file lines of the lines of code. Every window, not
    atlas.py's one of eight: a run of RUN_LINES lines must not get shorter at its ends."""
    toks, lines, in_file = tokens(text)
    if len(toks) < K:
        return [], in_file
    ids: dict[str, int] = {}
    for t in toks:
        if t not in ids:
            ids[t] = int.from_bytes(hashlib.blake2b(t.encode(), digest_size=7).digest(), "big")
    vals = [ids[t] for t in toks]
    word = [t if (t[0].isalpha() or t[0] == "_") and t not in "S" else "" for t in toks]
    base, top = 1_000_003, pow(1_000_003, K - 1, MASK)
    h, seen, out = 0, Counter(), []
    for i, v in enumerate(vals):
        if i >= K:
            h = (h - vals[i - K] * top) % MASK
            seen[word[i - K]] -= 1
            if not seen[word[i - K]]:
                del seen[word[i - K]]
        h = (h * base + v) % MASK
        seen[word[i]] += 1
        if i >= K - 1 and len(seen) - ("" in seen) >= MIN_WORDS:
            out.append((h, lines[i - K + 1], lines[i]))
    return out, in_file


# ---------------------------------------------------------------- the two detectors

class Unchecked(Exception):
    """Something is wrong with the input: exit code 2."""


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def exceptions(repo: Path) -> tuple[set[str], list[str]]:
    """The blocks and the path globs that the repo leaves out."""
    blocks, globs = set(), []
    path = repo / EXCEPTIONS
    for number, line in enumerate(read(path).split("\n") if path.is_file() else [], 1):
        parts = line.split(None, 1)
        if not parts or parts[0].startswith("#"):
            continue
        key, where = parts[0], f"{EXCEPTIONS}:{number}"
        if len(parts) < 2:
            raise Unchecked(f"{where}: '{key}' has no reason: <block or path glob>  <reason>")
        if key in BLOCKS:
            blocks.add(key)
        elif any(c in key for c in "/*?.["):
            globs.append(key)
        else:
            raise Unchecked(f"{where}: '{key}' is neither a path glob nor a block ({' '.join(BLOCKS)})")
    return blocks, globs


def repo_files(repo: Path, globs: list[str]) -> dict[str, str]:
    """Path and text of the files both detectors look at."""
    p = subprocess.run(["git", "-C", str(repo), "ls-files", "-z", "--", *FOLDERS], capture_output=True)
    if p.returncode:
        raise Unchecked(f"git ls-files: {p.stderr.decode('utf-8', 'replace').strip()}")
    found = {}
    for name in sorted(filter(None, p.stdout.decode("utf-8", "replace").split("\0"))):
        *folders, file = name.split("/")
        if not file.endswith(EXTENSIONS) or not (repo / name).is_file():
            continue
        if {"third_party", "tests", "test"} & set(folders) or "tools/oracle/" in name:
            continue
        if not any(fnmatchcase(name, g) or name.startswith(g.rstrip("/") + "/") for g in globs):
            found[name] = read(repo / name)
    return found


def marked(files: dict[str, str], names: list[str]) -> list[tuple[str, int, str, str]]:
    """Detector 1: (path, line, block, what gave it away), one per file and block."""
    found = []
    for path, text in files.items():
        folders = path.split("/")
        long_file = folders[0] in NAME_RULE_FOLDERS and len(text.removesuffix("\n").split("\n")) > THIN_LINES
        bare = strip_comments(text)
        for name in names:
            _, marker, file_names, _ = BLOCKS[name]
            hit = marker.search(bare) if marker else None
            if hit:
                found.append((path, bare.count("\n", 0, hit.start()) + 1, name, hit.group(0)))
            elif long_file and folders[-1].lower() in file_names:
                found.append((path, 1, name, "file name"))
    return found


def find_anvil(repo: Path, given: str | None = None) -> Path | None:
    for place in [Path(given)] if given else [repo / p for p in ANVIL_PLACES]:
        if (place / "include" / "re").is_dir():
            return place
    return None


def anvil_files(anvil: Path) -> list[str]:
    return sorted(p.relative_to(anvil).as_posix() for top in ANVIL_TOPS for p in (anvil / top).rglob("*")
                  if p.suffix in EXTENSIONS and p.is_file())


def block_files(name: str, present: list[str]) -> list[str]:
    return [p for p in present if any(fnmatchcase(p, glob) for glob in BLOCKS[name][3])]


def copied(files: dict[str, str], anvil: Path, names: list[str]) -> list[tuple[str, int, str, str]]:
    """Detector 2: runs of lines that are the same as in anvil's files of these blocks."""
    present = anvil_files(anvil)
    owner: dict[str, str] = {}  # anvil file -> block; inflate keeps its files when crc32 is asked for as well
    for name in sorted(names, key=lambda n: n == "crc32"):
        for path in block_files(name, present):
            owner.setdefault(path, name)
    index: dict[int, str] = {}  # window -> first anvil file that has it
    for path in owner:
        for h, _, _ in fingerprints(read(anvil / path))[0]:
            index.setdefault(h, path)
    found = []
    for path, text in files.items():
        prints, in_file = fingerprints(text)
        covered: dict[str, dict[int, str]] = {}  # block -> line of code -> anvil file
        for h, first, last in prints:
            if h in index:
                lines = covered.setdefault(owner[index[h]], {})
                lines.update(dict.fromkeys(range(first, last + 1), index[h]))
        for name, lines in covered.items():
            run: list[int] = []
            for line in [*sorted(lines), 0]:
                if run and line != run[-1] + 1:
                    if len(run) >= RUN_LINES:
                        source = Counter(lines[n] for n in run).most_common(1)[0][0]
                        found.append((path, in_file[run[0] - 1], name, f"{len(run)} lines like anvil's {source}"))
                    run = []
                run.append(line)
    return found


def parse(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Finds code in a game that anvil offers.")
    parser.add_argument("--block", action="append", default=[], help="only this block (repeatable), see --list-blocks")
    parser.add_argument("--gate", action="store_true", help="exit 1 if there is a finding")
    parser.add_argument("--source-optional", action="store_true",
                        help="with --gate: without an anvil source judge the markers alone instead of exit 2")
    parser.add_argument("--markers-only", action="store_true", help="do not compare with the anvil source")
    parser.add_argument("--anvil", help=f"anvil source (default: the first of {', '.join(ANVIL_PLACES)})")
    parser.add_argument("--repo", default=".", help="the game repo (default: current folder)")
    parser.add_argument("--list-blocks", action="store_true", help="print the blocks and leave")
    return parser.parse_args(argv)


def list_blocks() -> int:
    for name, (_, marker, file_names, files) in BLOCKS.items():
        detector = "marker" if marker or file_names else "no marker"
        print(f"{name:<15} {detector:<9}  {' '.join(files)}")
    return 0


def without_marker(asked: list[str], markers_only: bool) -> list[str]:
    """Says which of the asked blocks have no marker; returns those for which nothing at all is checked."""
    bare = [name for name in asked if not BLOCKS[name][1] and not BLOCKS[name][2]]
    if markers_only:
        return [f"no marker for {name} and no comparison with anvil: nothing was checked" for name in bare]
    for name in bare:
        print(f"no marker for {name}, only copies of anvil's code are looked for")
    return []


def compare(args: argparse.Namespace, files: dict[str, str], names: list[str]) -> tuple[list, list[str]]:
    """Detector 2 and why it could not check everything that was asked for."""
    anvil = find_anvil(Path(args.repo), args.anvil)
    if not anvil:
        message = "no anvil source found, copies of anvil's code were not looked for (--anvil, --markers-only)"
        if args.gate and not args.source_optional:
            return [], [message]
        print(f"anvil_first: {message}" + (", markers only" if args.source_optional else ""))
        return [], []
    present = anvil_files(anvil)
    missing = [f"no anvil file of {name} in {anvil.as_posix()}: the pinned anvil is older than the block"
               for name in args.block if name in names and not block_files(name, present)]
    return copied(files, anvil, names), missing


def main(argv: list[str] | None = None) -> int:
    args = parse(argv)
    if args.list_blocks:
        return list_blocks()
    unknown = [name for name in args.block if name not in BLOCKS]
    if unknown:
        print(f"anvil_first: unknown block '{unknown[0]}'. Blocks: {' '.join(BLOCKS)}")
        return 2
    try:
        off_blocks, globs = exceptions(Path(args.repo))
        files = repo_files(Path(args.repo), globs)
    except Unchecked as problem:
        print(f"anvil_first: {problem}")
        return 2
    names = [name for name in (args.block or BLOCKS) if name not in off_blocks]

    unchecked = without_marker([name for name in args.block if name in names], args.markers_only)
    findings = marked(files, names)
    if not args.markers_only:
        copies, problems = compare(args, files, names)
        findings, unchecked = findings + copies, unchecked + problems

    for path, line, name, what in sorted(findings):
        print(f"{path}:{line}: {name}: use {BLOCKS[name][0]} ({what})")
    for message in unchecked:
        print(f"anvil_first: {message}")
    print(f"anvil_first: {len(findings)} findings")
    if unchecked:
        return 2
    return 1 if args.gate and findings else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())

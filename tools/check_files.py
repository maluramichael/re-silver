"""Refuses files that must never get into this public repository, also when a later commit removes them again.

    uv run --no-project python -I tools/check_files.py                  all files of HEAD
    uv run --no-project python -I tools/check_files.py <base>..<head>   every file version those commits bring
                                                                        (arguments of git rev-list)

Looks at type, size and first bytes, in source files for the names a decompiler gives and in Markdown for a block
something else generated, between a <word>:begin and a <word>:end line. It cannot recognise code that was copied and
renamed: a person has to read the change. Runs in .github/workflows/contribution.yml.

Template: re-playbook/templates/tools/check_files.py. In a game only the block "Project" changes.
"""
import re
import subprocess
import sys
from pathlib import PurePosixPath

BINARY = {".png", ".jpg", ".ico", ".icns"}  # the only binary files we keep
# Programs, disc images, archives, media, saves, dumps, Ghidra projects and build output.
FORBIDDEN = set(".exe .dll .iso .bin .cue .zip .7z .rar .wav .mp3 .avi .sav .dmp .gpr .rep .gar .pdb .obj .lib".split())
MAGIC = (b"MZ", b"PK\x03\x04", b"\x7fELF")
SOURCE = {".c", ".h", ".cpp", ".hpp", ".inl", ".inc", ".mm", ".asm"}
DECOMPILED = re.compile(rb"\b(?:FUN|DAT|LAB|PTR|SUB|sub|loc|dword|byte)_[0-9a-fA-F]{6,8}\b|\bundefined[1248]\b|\b__thiscall\b|\bin_(?:EAX|ECX|EDX)\b")
# A rebuild that runs inside the original exe names what it calls by address and needs __thiscall for it.
DECOMPILED_REBUILD = re.compile(rb"\bFUN_[0-9a-fA-F]{6,8}\b|\bundefined[1248]\b|\bin_(?:EAX|ECX|EDX)\b")
COMMENT = re.compile(rb"//[^\n]*|/\*.*?\*/", re.S)
MARKER = re.compile(rb"([\w-]+):(begin|end)\b")  # our own generated blocks use :start and :end

# Project. Only this block changes from game to game; it ends before the first def.
DATA = (".pak .spr .raw .chr .anm .an2 .sct .eng .pal .dat .smk .ogv .ogg .bmp")  # docs/formate.md
BINARY_ALSO = ""  # more binary files of our own, e.g. ".gif"
MAX_BYTES = 1_000_000
# A test video made for the decoder test and the ReClass notes of 2018.
ALLOWED: set[str] = {"tests/data/three_colors.ogv", "classes/silver.reclass"}
MAGIC_ALSO: tuple[bytes, ...] = ()  # first bytes of data files without an ending
CODE_ALSO = rb""  # regular expression: more that marks decompiled code, e.g. rb"__declspec\(naked\)"
COMMENTS_MAY_CITE = False  # True: a comment may name a place of the original by its decompiler name (FUN_00475b30)
UTF16 = True  # True: UTF-16 text with a byte order mark is not a binary file
REBUILD = ""  # folder of a rebuild inside the original exe, e.g. "src/": sub_ and __thiscall are allowed there


def generated_block(data: bytes) -> str | None:
    begun = {}
    for number, line in enumerate(data.split(b"\n"), 1):
        for word, kind in MARKER.findall(line):
            if kind == b"begin":
                begun.setdefault(word, number)
            elif begun.get(word, number) < number:
                return f"line {begun[word]}: generated block '{word.decode()}:begin' to line {number} does not belong here"
    return None


def problem(path: str, data: bytes) -> str | None:
    if path in ALLOWED:
        return None
    suffix = PurePosixPath(path).suffix.lower()
    if suffix in FORBIDDEN or suffix in DATA.split():
        return f"{suffix} files do not belong here"
    if len(data) > MAX_BYTES:
        return f"{len(data):,} bytes, the limit is {MAX_BYTES:,}"
    if data.startswith(MAGIC + MAGIC_ALSO):
        return "a program, an archive or game data"
    if suffix not in BINARY and suffix not in BINARY_ALSO.split() and b"\0" in data and not (UTF16 and data.startswith(b"\xff\xfe")):
        return "a binary file"
    if suffix in SOURCE:
        code = COMMENT.sub(b" ", data) if COMMENTS_MAY_CITE else data
        pattern = DECOMPILED_REBUILD if REBUILD and path.startswith(REBUILD) else DECOMPILED
        if found := pattern.search(code) or (CODE_ALSO and re.search(CODE_ALSO, code)):
            return f"'{found[0].decode()}' looks like decompiled code"
    if suffix == ".md":
        return generated_block(data)
    return None


def git(*args: str) -> bytes:
    return subprocess.run(["git", *args], capture_output=True, check=True).stdout


def files(commits: list[str]):
    if commits:
        lines = git("rev-list", "--objects", *commits).decode().splitlines()
        named = [line.split(" ", 1) for line in lines if " " in line]
        kinds = {sha for sha, _ in named if git("cat-file", "-t", sha).strip() == b"blob"}
        yield from ((path, sha) for sha, path in named if sha in kinds)
        return
    for entry in git("ls-tree", "-r", "-z", "HEAD").decode().split("\0"):
        if entry:
            meta, path = entry.split("\t", 1)
            if meta.split()[1] == "blob":
                yield path, meta.split()[2]


def main() -> int:
    bad = count = 0
    for path, sha in files(sys.argv[1:]):
        count += 1
        if reason := problem(path, git("cat-file", "blob", sha)):
            print(f"{path}: {reason}")
            bad += 1
    print(f"{count} files, {bad} refused")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

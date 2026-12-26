"""Refuses files that must never get into this public repository, also when a later commit removes them again.

    uv run --no-project python -I tools/check_files.py                  all files of HEAD
    uv run --no-project python -I tools/check_files.py <base>..<head>   every file version those commits bring

Looks at type, size and first bytes, and in source files for the names a decompiler gives. It cannot recognise code
that was copied and renamed: a person has to read the change. Runs in .github/workflows/contribution.yml.
"""
import re
import subprocess
import sys
from pathlib import PurePosixPath

MAX_BYTES = 1_000_000
BINARY = {".png", ".jpg", ".ico"}  # the only binary files we keep
# The data formats of Silver (docs/formate.md), its programs and discs, saves, dumps and Ghidra projects.
FORBIDDEN = {".exe", ".dll", ".iso", ".bin", ".cue", ".zip", ".7z", ".rar", ".pak", ".spr", ".raw", ".chr", ".anm",
             ".an2", ".sct", ".eng", ".pal", ".dat", ".smk", ".ogv", ".avi", ".wav", ".mp3", ".ogg", ".bmp", ".sav",
             ".dmp", ".gpr", ".rep", ".gar", ".pdb", ".obj", ".lib"}
# Own files that would be refused otherwise: a test video made for the decoder test, and the ReClass notes of 2018.
ALLOWED = {"tests/data/three_colors.ogv", "classes/silver.reclass"}
SOURCE = {".c", ".h", ".cpp", ".hpp", ".inl"}
DECOMPILED = re.compile(rb"\b(?:FUN|DAT|LAB|PTR|sub|loc|dword|byte)_[0-9a-fA-F]{6,8}\b|\bundefined[1248]\b|\b__thiscall\b|\bin_(?:EAX|ECX|EDX)\b")


def problem(path: str, data: bytes) -> str | None:
    if path in ALLOWED:
        return None
    suffix = PurePosixPath(path).suffix.lower()
    if suffix in FORBIDDEN:
        return f"{suffix} files do not belong here"
    if len(data) > MAX_BYTES:
        return f"{len(data):,} bytes, the limit is {MAX_BYTES:,}"
    if data[:2] == b"MZ" or data[:4] in (b"PK\x03\x04", b"\x7fELF"):
        return "a program or an archive"
    if suffix not in BINARY and data[:2] != b"\xff\xfe" and b"\0" in data:  # UTF-16 text has null bytes
        return "a binary file"
    if suffix in SOURCE and (found := DECOMPILED.search(data)):
        return f"'{found[0].decode()}' looks like decompiled code"
    return None


def git(*args: str) -> bytes:
    return subprocess.run(["git", *args], capture_output=True, check=True).stdout


def files(commits: str | None):
    if commits:
        lines = git("rev-list", "--objects", commits).decode().splitlines()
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
    for path, sha in files(sys.argv[1] if len(sys.argv) > 1 else None):
        count += 1
        if reason := problem(path, git("cat-file", "blob", sha)):
            print(f"{path}: {reason}")
            bad += 1
    print(f"{count} files, {bad} refused")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

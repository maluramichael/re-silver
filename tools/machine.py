"""Shared by the tools. "python -I" leaves the folder of the script out of the search path, so every user needs:

    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import machine

Machine settings (XP test machine, source of the game data, folder for pictures) are in .local/machine.json, which is
gitignored and only on the own computer. Template: tools/machine.example.json.
"""
from __future__ import annotations

import contextlib
import json
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
WINDOWS = sys.platform == "win32"
BUILD_WAIT_S = 1800
# All projects share these two names, keep them.
SLOTS = ("re-build-slot-1", "re-build-slot-2")

for stream in (sys.stdout, sys.stderr):
    if hasattr(stream, "reconfigure"):
        stream.reconfigure(encoding="utf-8", errors="replace", line_buffering=True)


def git(*args: str, repo: Path = REPO) -> str:
    """Output of git in the repo, empty when it fails."""
    done = subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=repo, capture_output=True, encoding="utf-8")
    return done.stdout.strip() if done.returncode == 0 else ""


def main_worktree(repo: Path = REPO) -> Path:
    """The folder with the common .git: a linked work tree has no .local of its own."""
    common = git("rev-parse", "--path-format=absolute", "--git-common-dir", repo=repo)
    return Path(common).parent if common else repo


def config(repo: Path = REPO, required: bool = True) -> dict:
    """.local/machine.json of this work tree, else of the main one. Without it: an error, or {} when not required."""
    for folder in (repo, main_worktree(repo)):
        file = folder / ".local/machine.json"
        if file.is_file():
            return json.loads(file.read_text(encoding="utf-8-sig"))
    if required:
        sys.exit("no machine settings: copy tools/machine.example.json to .local/machine.json and fill it in")
    return {}


def game_folder(mac: str, repo: Path = REPO) -> Path:
    """The game data: "game_dir" of machine.json, else .local/game of this work tree or of the main one, else on a Mac
    the folder `mac` ("~/Games/<game>", where the build script takes it)."""
    set_dir = config(repo, required=False).get("game_dir")
    if set_dir:
        return Path(set_dir).expanduser()
    main = main_worktree(repo) / ".local/game"
    for folder in (repo / ".local/game", main):
        if folder.exists():
            return folder
    return Path(os.path.expanduser(mac)) if sys.platform == "darwin" else main


def run(*command: str | Path, failure: str = "") -> None:
    """Runs a command in the repo and ends the tool when it fails."""
    code = subprocess.run([str(part) for part in command], cwd=REPO).returncode
    if code:
        sys.exit(f"{failure or Path(command[0]).name + ' failed'} (exit {code})")


@contextlib.contextmanager
def mutex(names: tuple[str, ...], seconds: float, busy: str):
    """Owns one of the named Windows mutexes while the block runs; ends the tool with `busy` after `seconds`.

    Mutexes, not a semaphore: a killed process gives its mutex back, Windows calls it abandoned (NFS-6203).
    """
    if not WINDOWS:
        yield
        return
    import ctypes
    from ctypes import wintypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.restype = wintypes.HANDLE
    kernel.CreateMutexW.argtypes = [wintypes.LPVOID, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.WaitForMultipleObjects.restype = wintypes.DWORD
    kernel.WaitForMultipleObjects.argtypes = [wintypes.DWORD, ctypes.POINTER(wintypes.HANDLE), wintypes.BOOL, wintypes.DWORD]
    kernel.ReleaseMutex.argtypes = kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    until = time.monotonic() + seconds
    handles = (wintypes.HANDLE * len(names))()
    try:
        for n, name in enumerate(names):
            while not (handle := kernel.CreateMutexW(None, False, name)):
                # An elevated process (a build from an SSH session) made it, a normal one may not open it: wait until
                # it is gone (re-sacredgold).
                if ctypes.get_last_error() != 5:  # ERROR_ACCESS_DENIED
                    raise ctypes.WinError(ctypes.get_last_error())
                if time.monotonic() > until:
                    sys.exit(busy)
                time.sleep(5)
            handles[n] = handle
        while True:  # at most one second each, so that Ctrl+C works
            left = max(0, min(1000, int((until - time.monotonic()) * 1000)))
            got = kernel.WaitForMultipleObjects(len(names), handles, False, left)
            if got != 0x102:  # WAIT_TIMEOUT
                break
            if time.monotonic() >= until:
                sys.exit(busy)
        index = got & ~0x80  # 0x80: abandoned, still ours
        if index >= len(names):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            yield
        finally:
            kernel.ReleaseMutex(handles[index])
    finally:
        for handle in handles:
            if handle:
                kernel.CloseHandle(handle)


def build_slot():
    """At most two heavy builds on a Windows machine, over all work trees and projects (handbook 1)."""
    return mutex(SLOTS, BUILD_WAIT_S, "two other builds are still running after 30 minutes, try again later")

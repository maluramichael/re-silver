"""The whole way of a player in one run: build the setup, install it into an empty folder, start the game
through the installed launcher, let the autopilot play the first section.

    uv run --no-project python -I tools/slice.py [--no-build] [--game <Silver folder>] [--to 01_verdante]

Nothing shows on screen and nothing makes a sound (tools/hidden.py, background mode), the whole process tree runs
under a memory limit. The per-user Uninstall entry and Start menu shortcut of a real installation are saved before
and put back after. Writes .local/slice/slice.log and two pictures. Needs Windows and an installed Silver.
"""

from __future__ import annotations

import argparse
import base64
import ctypes
import json
import os
import re
import shutil
import sys
import time
import winreg
from ctypes import wintypes
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script's folder out
import hidden  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / ".local" / "slice"
UNINSTALL = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\re-silver"
GIB = 1 << 30

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
user32 = ctypes.WinDLL("user32", use_last_error=True)
for function in (kernel32.CreateJobObjectW, kernel32.GetCurrentProcess, kernel32.OpenProcess,
                 kernel32.CreateToolhelp32Snapshot, user32.GetWindow):
    function.restype = wintypes.HANDLE


class Failed(Exception):
    """A step failed. Raised instead of sys.exit, so the restore below always runs."""


def say(text: str) -> None:
    print(text, flush=True)
    with open(OUT / "slice.log", "a", encoding="utf-8") as log:
        log.write(text + "\n")


def need(condition: object, what: str) -> None:
    if not condition:
        raise Failed(what)
    say(f"ok    {what}")


# --- memory limit: every child inherits the job, and whatever is left running dies with this script -----------------


class Limits(ctypes.Structure):
    _fields_ = [("process_time", ctypes.c_int64), ("job_time", ctypes.c_int64), ("flags", wintypes.DWORD),
                ("min_set", ctypes.c_size_t), ("max_set", ctypes.c_size_t), ("processes", wintypes.DWORD),
                ("affinity", ctypes.c_size_t), ("priority", wintypes.DWORD), ("scheduling", wintypes.DWORD),
                ("io", ctypes.c_uint64 * 6), ("process_memory", ctypes.c_size_t), ("job_memory", ctypes.c_size_t),
                ("peak_process", ctypes.c_size_t), ("peak_job", ctypes.c_size_t)]


def limit_memory(process_gib: int = 3, total_gib: int = 12):
    job = wintypes.HANDLE(kernel32.CreateJobObjectW(None, None))
    info = Limits(flags=0x100 | 0x200 | 0x2000,  # process memory, job memory, kill on close
                  process_memory=process_gib * GIB, job_memory=total_gib * GIB)
    if not (kernel32.SetInformationJobObject(job, 9, ctypes.byref(info), ctypes.sizeof(info))
            and kernel32.AssignProcessToJobObject(job, wintypes.HANDLE(kernel32.GetCurrentProcess()))):
        raise ctypes.WinError(ctypes.get_last_error())
    return job


# --- the player's own installation entry ----------------------------------------------------------------------------


def start_menu_link() -> Path:
    buffer = ctypes.create_unicode_buffer(260)
    ctypes.windll.shell32.SHGetFolderPathW(None, 2, None, 0, buffer)  # CSIDL_PROGRAMS
    return Path(buffer.value) / "re-silver" / "re-silver.lnk"


def read_entry() -> list | None:
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, UNINSTALL) as key:
            return [list(winreg.EnumValue(key, i)) for i in range(winreg.QueryInfoKey(key)[1])]
    except FileNotFoundError:
        return None


def save_user_state(backup: Path) -> None:
    link = start_menu_link()
    state = {"entry": read_entry(), "link": base64.b64encode(link.read_bytes()).decode() if link.exists() else None}
    backup.write_text(json.dumps(state), encoding="utf-8")


def restore_user_state(backup: Path) -> None:
    state = json.loads(backup.read_text(encoding="utf-8"))
    if read_entry() is not None:
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER, UNINSTALL)
    if state["entry"] is not None:
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, UNINSTALL) as key:
            for name, data, kind in state["entry"]:
                winreg.SetValueEx(key, name, 0, kind, data)
    link = start_menu_link()
    if state["link"] is None:
        link.unlink(missing_ok=True)
        if link.parent.is_dir() and not any(link.parent.iterdir()):
            link.parent.rmdir()
    else:
        link.parent.mkdir(parents=True, exist_ok=True)
        link.write_bytes(base64.b64decode(state["link"]))
    backup.unlink()


# --- the launcher, operated by its visible labels like a player -----------------------------------------------------


def text_of(window) -> str:
    buffer = ctypes.create_unicode_buffer(512)
    user32.GetWindowTextW(wintypes.HWND(window), buffer, 512)
    return buffer.value


def windows(parent=None) -> list:
    found = []
    proc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)(lambda w, _: found.append(w) or True)
    if parent:
        user32.EnumChildWindows(wintypes.HWND(parent), proc, 0)
    else:
        user32.EnumWindows(proc, 0)
    return found


def launcher_window(pid: int):
    """The launcher window, once it is filled: it has its Play button and runs its message loop."""
    for _ in range(300):
        for window in windows():
            owner = wintypes.DWORD()
            user32.GetWindowThreadProcessId(wintypes.HWND(window), ctypes.byref(owner))
            name = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(wintypes.HWND(window), name, 64)
            if owner.value == pid and name.value == "ReSilverLauncher" and "Play" in map(text_of, windows(window)):
                # WM_NULL is answered from the message loop, so launcher.ini is in the controls by then
                result = ctypes.c_size_t()
                user32.SendMessageTimeoutW(wintypes.HWND(window), 0, 0, None, 0, 30000, ctypes.byref(result))
                return window
        time.sleep(0.1)
    raise Failed("launcher window did not appear")


def control(window, wanted) -> int:
    for child in windows(window):
        if wanted(text_of(child)):
            return child
    raise Failed("control not found in the launcher")


def tick(window, switch: str) -> None:
    box = control(window, lambda t: t.endswith(f"({switch})"))
    user32.SendMessageW(wintypes.HWND(box), 0x00F1, 1, None)  # BM_SETCHECK


def fill(window, switch: str, value: str) -> None:
    label = control(window, lambda t: t.endswith(f"({switch})"))
    edit = user32.GetWindow(wintypes.HWND(label), 2)  # GW_HWNDNEXT: the field created after its label
    text = ctypes.create_unicode_buffer(value)
    user32.SendMessageW(wintypes.HWND(edit), 0x000C, 0, text)  # WM_SETTEXT


class Entry(ctypes.Structure):
    _fields_ = [("size", wintypes.DWORD), ("usage", wintypes.DWORD), ("pid", wintypes.DWORD),
                ("heap", ctypes.c_size_t), ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
                ("parent", wintypes.DWORD), ("priority", wintypes.LONG), ("flags", wintypes.DWORD),
                ("name", wintypes.WCHAR * 260)]


def child_of(pid: int) -> int:
    snapshot = wintypes.HANDLE(kernel32.CreateToolhelp32Snapshot(2, 0))  # TH32CS_SNAPPROCESS
    entry = Entry(size=ctypes.sizeof(Entry))
    found = 0
    more = kernel32.Process32FirstW(snapshot, ctypes.byref(entry))
    while more and not found:
        if entry.parent == pid and entry.name.lower() == "re-silver.exe":
            found = entry.pid
        more = kernel32.Process32NextW(snapshot, ctypes.byref(entry))
    kernel32.CloseHandle(snapshot)
    return found


def play(target: Path, set_up, timeout: int) -> str:
    """Starts the installed launcher, lets set_up fill its controls, presses Play, waits for the game, returns the
    game's log."""
    (target / "silver.log").unlink(missing_ok=True)
    launcher = hidden.popen([str(target / "re-silver-launcher.exe"), "-background"], cwd=target)
    try:
        window = launcher_window(launcher.pid)
        set_up(window)
        button = control(window, lambda t: t == "Play")
        command = user32.GetDlgCtrlID(wintypes.HWND(button))
        user32.PostMessageW(wintypes.HWND(window), 0x0111, command, wintypes.HWND(button))  # WM_COMMAND
        game = 0
        for _ in range(100):
            game = child_of(launcher.pid)
            if game:
                break
            time.sleep(0.1)
        need(game, "Play started re-silver.exe")
        process = wintypes.HANDLE(kernel32.OpenProcess(0x100000 | 0x1000 | 1, False, game))
        launcher.wait(30)
        finished = kernel32.WaitForSingleObject(process, timeout * 1000) == 0
        if not finished:
            kernel32.TerminateProcess(process, 1)
        code = wintypes.DWORD()
        kernel32.GetExitCodeProcess(process, ctypes.byref(code))
        kernel32.CloseHandle(process)
        log = (target / "silver.log").read_text(encoding="utf-8", errors="replace")
        for line in log.splitlines():
            say(f"      | {line}")
        need(finished and code.value == 0, f"game ended by itself with exit code {code.value}")
        return log
    finally:
        if launcher.poll() is None:
            launcher.kill()


def picture(path: Path) -> None:
    data = path.read_bytes() if path.exists() else b""
    samples = data[54::97]
    lit = sum(1 for value in samples if value > 24)
    need(data[:2] == b"BM" and lit > len(samples) // 20, f"picture {path.name} is not black")


# --- the steps ------------------------------------------------------------------------------------------------------


def main_worktree() -> Path:
    git = REPO / ".git"
    if git.is_dir():
        return REPO
    return Path(git.read_text(encoding="utf-8").split(":", 1)[1].strip()).parents[2]


def game_dir(argument: str | None) -> Path:
    if argument:
        return Path(argument)
    for root in (REPO, main_worktree()):
        config = root / ".local" / "machine.json"
        if config.exists():
            return Path(json.loads(config.read_text(encoding="utf-8"))["game_dir"])
    raise Failed("no Silver folder: pass --game or set game_dir in .local/machine.json")


def snapshot(folder: Path) -> dict:
    return {str(p): (p.stat().st_size, p.stat().st_mtime_ns) for p in folder.rglob("*") if p.is_file()}


def run(args) -> None:
    game = game_dir(args.game)
    if not args.no_build:
        build = hidden.popen(["pwsh", "-NoProfile", "-File", str(REPO / "tools" / "build-setup.ps1")])
        need(build.wait(1500) == 0, "setup built (tools/build-setup.ps1, tests without game data)")
    built = REPO / ".local" / "bin"
    setup = built / "re-silver-setup.exe"
    need(setup.exists(), f"setup exists: {setup}")

    target = OUT / "install"
    shutil.rmtree(target, ignore_errors=True)
    need(not target.exists(), "install folder is empty")
    before = snapshot(game)

    code = hidden.popen([str(setup), "/S", "/game", str(game), "/dir", str(target)]).wait(120)
    need(code == 0, f"silent setup ended with exit code {code}")
    installed = sorted(p.name for p in target.iterdir())
    need({"re-silver.exe", "re-silver-launcher.exe", "re-silver-setup.exe", "launcher.ini", "LICENSE.txt",
          "NOTICE.txt"} <= set(installed), f"installed: {', '.join(installed)}")
    for name, original in (("re-silver.exe", "silver.exe"), ("re-silver-launcher.exe", "re-silver-launcher.exe")):
        need((target / name).read_bytes() == (built / original).read_bytes(), f"installed {name} is the one just built")
    entry = {name: value for name, value, _ in read_entry() or []}
    need(entry.get("InstallLocation") == str(target), "Apps entry points at the install folder")
    link = start_menu_link()
    data = link.read_bytes() if link.exists() else b""
    # a .lnk splits the target path, the working folder is stored whole (UTF-16)
    need(b"re-silver-launcher.exe" in data and str(target).encode("utf-16-le") in data,
         "Start menu shortcut starts the launcher in the install folder")

    def menu(window):
        fill(window, "-shot", str(OUT / "menu.bmp"))
        fill(window, "-shot-at", "6")
        fill(window, "-quit", "7")

    (OUT / "menu.bmp").unlink(missing_ok=True)
    say("--- launcher, Play: the start a player gets")
    play(target, menu, 90)
    picture(OUT / "menu.bmp")

    def autopilot(window):
        tick(window, "-showcase")
        tick(window, "-mute")
        fill(window, "-showcase-speed", "1000")  # the same ticks, only without waiting for the clock
        fill(window, "-autopilot-to", args.to)
        fill(window, "-shot", str(OUT / "autopilot.bmp"))

    (OUT / "autopilot.bmp").unlink(missing_ok=True)
    say(f"--- launcher, Play: autopilot up to {args.to}")
    log = play(target, autopilot, 300)
    done = re.search(r"Schaufenster: fertig, Hilfen: (\d+)", log)  # counted heals are allowed (docs/durchspielen.md)
    need(done, f"autopilot reached the end of the section, {done.group(1) if done else '?'} counted heals")
    need((target / "playthrough" / f"{args.to}.sav").exists(), "section save lies inside the install folder")
    picture(OUT / "autopilot.bmp")

    need(snapshot(game) == before, f"the Silver folder is unchanged ({len(before)} files)")


def main() -> int:
    parser = argparse.ArgumentParser(description="setup, launcher and autopilot in one run")
    parser.add_argument("--no-build", action="store_true", help="use the setup that is already in .local/bin")
    parser.add_argument("--game", help="installed Silver (default: game_dir in .local/machine.json)")
    parser.add_argument("--to", default="01_verdante", help="last section the autopilot plays (tests/playthrough)")
    args = parser.parse_args()

    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "slice.log").unlink(missing_ok=True)
    job = limit_memory()  # keep the handle: closing it ends the tree
    os.environ["SILVER_TEST_MEM_MB"] = "2048"
    backup = OUT / "user-state.json"
    if backup.exists():  # an earlier run was killed before it could restore
        restore_user_state(backup)
    save_user_state(backup)
    started = time.time()
    try:
        run(args)
        say(f"PASS in {time.time() - started:.0f} s")
        return 0
    except Failed as failure:
        say(f"FAIL  {failure}")
        return 1
    finally:
        restore_user_state(backup)
        del job


if __name__ == "__main__":
    sys.exit(main())

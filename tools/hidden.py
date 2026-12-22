"""Einziger Weg für Skripte (und für Befehlszeilen von Hand), silver.exe, Launcher oder Setup unbeaufsichtigt zu
starten: SILVER_BACKGROUND=1, verborgenes Startfenster, keine Fehlerfenster von Windows, Zeitlimit.
tests/test_quiet.cpp lässt andere Starts in tools/ und tests/ nicht zu.

    uv run --no-project python -I tools/hidden.py [--timeout s] <exe> [argumente ...]
"""

from __future__ import annotations

import ctypes
import os
import subprocess
import sys

QUIET_ERRORS = 0x0001 | 0x0002 | 0x8000  # FAILCRITICALERRORS, NOGPFAULTERRORBOX, NOOPENFILEERRORBOX
SW_HIDE = 0
SW_SHOWMINNOACTIVE = 7  # für Prüfungen, die ein minimiertes Fenster ansprechen (menu-smoke.py)


def popen(args, env=None, show=SW_HIDE, **kw):
    env = {**os.environ, **(env or {}), "SILVER_BACKGROUND": "1"}
    if sys.platform != "win32":  # macOS: SILVER_BACKGROUND keeps the SDL window hidden (docs/macos.md)
        return subprocess.Popen(args, env=env, **kw)
    ctypes.windll.kernel32.SetErrorMode(QUIET_ERRORS)  # Kindprozesse erben das
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = show
    return subprocess.Popen(args, env=env, startupinfo=startup, **kw)


def main(argv: list[str]) -> int:
    timeout = 600.0
    if argv[:1] == ["--timeout"]:
        timeout, argv = float(argv[1]), argv[2:]
    if not argv:
        print(__doc__)
        return 2
    process = popen(argv)
    try:
        return process.wait(timeout)
    except subprocess.TimeoutExpired:
        process.kill()
        print(f"hidden.py: nach {timeout:.0f} s beendet", file=sys.stderr)
        return 124


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

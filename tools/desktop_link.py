"""Puts a link "re-silver (dev)" on the Windows desktop that starts the newest local build from .local/bin.

    uv run --no-project python -I tools/desktop_link.py [--dir <folder>]      default: the desktop

The target is the launcher: it takes no -data but remembers the game folder itself (launcher.ini beside the program).
tools/build.py overwrites the program with every build.

Template: re-playbook/templates/tools/desktop_link.py (handbook 19), without -data and with --dir.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO

# Project
PROJECT = "re-silver"  # repo name, appears as the name of the link
TARGETS = ("re-silver-launcher.exe",)  # the first one that exists in .local/bin wins

# Only the shell of Windows writes .lnk files; its COM object is one call away in the PowerShell that Windows brings.
# The values come as environment variables, so nothing needs quoting.
SCRIPT = """$ErrorActionPreference = 'Stop'
$dir = if ($env:LINK_DIR) { (Resolve-Path $env:LINK_DIR).Path } else { [Environment]::GetFolderPath('Desktop') }
$file = Join-Path $dir "$env:LINK_NAME.lnk"
$link = (New-Object -ComObject WScript.Shell).CreateShortcut($file)
$link.TargetPath = $env:LINK_TARGET; $link.WorkingDirectory = $env:LINK_FOLDER
$link.IconLocation = "$env:LINK_TARGET,0"; $link.Description = $env:LINK_TEXT; $link.Save()"""


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--dir", default="", metavar="FOLDER")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        sys.exit("only for Windows: a desktop link is a Windows .lnk file")
    folder = REPO / ".local/bin"
    target = next((folder / exe for exe in TARGETS if (folder / exe).is_file()), None)
    if not target:
        sys.exit(f"no program in {folder} ({', '.join(TARGETS)}): first tools/build.py")
    name = f"{PROJECT} (dev)"
    env = {**os.environ, "LINK_DIR": o.dir, "LINK_NAME": name, "LINK_TARGET": str(target), "LINK_FOLDER": str(folder),
           "LINK_TEXT": f"{PROJECT}: newest local build"}
    if subprocess.run(["powershell", "-NoProfile", "-Command", SCRIPT], env=env).returncode:
        sys.exit("link not written")
    print(f"link: {name} -> {target}")


if __name__ == "__main__":
    main()

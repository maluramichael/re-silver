"""Builds engine, launcher and setup with a version number and runs the tests that need no game data (Windows).

    uv run --no-project python -I tools/build_setup.py [--version 0.3.0] [--full]

The same steps as in .github/workflows/build.yml, so the setup is the same here and on GitHub. Without --version the
last one stays in the CMake cache (handy locally); the workflow always gives one (tag or "dev-<commit>"). --full runs
the tests with the game data (game_dir of .local/machine.json) too (only locally, GitHub has none). Without game data the test program
gets an empty folder: cases that need the data report themselves as skipped (handbook 13, need_game_data).

Needs tools/build.py of the project with --no-test and --version, which needs neither .local/machine.json nor game data.

Template: re-playbook/templates/tools/build_setup.py (handbook 13). In a project only the block "Project" changes.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, run

# Project
PROJECT = "re-silver"  # setup: .local/bin/re-SPIEL-setup.exe
TEST_EXE = "silver_test.exe"  # test program in .local/bin
BACKGROUND_ENV = "SILVER_BACKGROUND"  # background mode (handbook 18)


# File in the repo and its name in the zip.
PORTABLE = ((".local/bin/silver.exe", "re-silver.exe"), (".local/bin/re-silver-launcher.exe", "re-silver-launcher.exe"),
            ("LICENSE", "LICENSE.txt"), ("NOTICE", "NOTICE.txt"), ("setup/portable-readme.txt", "README.txt"))


def portable(version: str, repo: Path = REPO) -> Path:
    """The same programs as in the setup, as a zip to unpack (launcher, Steam Deck), no registry, no start menu."""
    tag = version if version[:1].isdigit() else "dev"
    archive = repo / f".local/bin/{PROJECT}-{tag}-portable.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as out:
        for source, name in PORTABLE:
            out.write(repo / source, f"{PROJECT}/{name}")
    return archive


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--version")
    p.add_argument("--full", action="store_true")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        sys.exit("the setup is for Windows and is built there")
    run(sys.executable, "-I", REPO / "tools/build.py", "--no-test", *(["--version", o.version] if o.version else []),
        failure="tools/build.py failed")
    setup = REPO / f".local/bin/{PROJECT}-setup.exe"
    if not setup.is_file():
        sys.exit(f"setup missing: {setup}")
    os.environ[BACKGROUND_ENV] = "1"  # no window in front, no sound, no message box
    empty = REPO / ".local/no-game"
    empty.mkdir(parents=True, exist_ok=True)
    test = REPO / ".local/bin" / TEST_EXE
    run(test, empty, failure=f"{TEST_EXE} without game data failed")
    if o.full:
        run(test, machine.config()["game_dir"], failure=f"{TEST_EXE} with game data failed")
    archive = portable(o.version or "")
    print(f"portable: {archive}")
    print(f"setup {o.version or '(version from the CMake cache)'}: {setup}")
    print(f"SHA256 {hashlib.sha256(setup.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()

"""Builds silver.exe, launcher, setup and silver_test.exe (Release, Win32, v141_xp) to .local/bin and runs the tests.

    uv run --no-project python -I tools/build.py [--no-test] [--version x.y.z] [--game <folder>] [--jobs n]

The tests run in several processes at once (tools/run_tests.py, --jobs, default 8 or fewer on fewer threads), the
results are those of a full run.
A case that depends on the state an earlier one leaves shows only when all run in one process (docs/building.md).

--version sets the number in the setup (release, docs/installer.md), without it the last one stays. Where re-silver is
installed by its setup, a tested build of master replaces re-silver.exe and the setup there.
Needs Visual Studio 2022 with "MSVC v141 x86/x64 (14.16)" and "C++ Windows XP Support for VS 2017 (v141)".
Game folder: --game, else "game_dir" of .local/machine.json (installed Silver with silver/ and fixed.pal).
macOS: sh tools/build-mac.sh.
"""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_names
import machine
import run_tests
from machine import REPO, git, run

BUILT = ("app/Release/silver.exe", "tests/Release/silver_test.exe", "setup/Release/re-silver-setup.exe",
         "launcher/Release/re-silver-launcher.exe")
# Program in .local/bin and its name in the installed folder.
INSTALLED = (("silver.exe", "re-silver.exe"), ("re-silver-setup.exe", "re-silver-setup.exe"),
             ("re-silver-launcher.exe", "re-silver-launcher.exe"))


def installed_folder() -> str:
    """Where the setup put re-silver (docs/installer.md), "" without it."""
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                            r"Software\Microsoft\Windows\CurrentVersion\Uninstall\re-silver") as key:
            return winreg.QueryValueEx(key, "InstallLocation")[0]
    except OSError:
        return ""


def install(bin_: Path, folder: str, repo: Path = REPO) -> None:
    """The desktop link always starts the newest state: only a build of master in the main work tree, not one of an
    agent's work tree or a branch."""
    if not folder or machine.main_worktree(repo).resolve() != repo.resolve():
        return
    if git("branch", "--show-current", repo=repo) != "master":
        return
    try:
        for source, name in INSTALLED:
            shutil.copy2(bin_ / source, Path(folder) / name)
        print(f"installed: {Path(folder) / 're-silver.exe'}")
    except OSError as error:
        print(f"warning: installed copy not replaced (is re-silver still running?): {error}")


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--no-test", action="store_true")
    p.add_argument("--version", help="for the setup; without it the last one stays")
    p.add_argument("--game", metavar="FOLDER")
    p.add_argument("--jobs", type=int, help="test processes at once, default as tools/run_tests.py")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        sys.exit("tools/build.py builds the Windows programs with Visual Studio; on macOS: sh tools/build-mac.sh -t")
    check_names.main()

    build, bin_ = REPO / ".local/build", REPO / ".local/bin"
    if not (build / "CMakeCache.txt").is_file():
        run("cmake", "-S", REPO, "-B", build, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
            failure="CMake configuration failed")
    if o.version:
        run("cmake", "-S", REPO, "-B", build, f"-DSILVER_VERSION={o.version}", failure="CMake configuration failed")
    with machine.build_slot():
        run("cmake", "--build", build, "--config", "Release", "--", "/nologo", "/v:minimal",
            "/p:XPDeprecationWarning=false", failure="build failed")

    bin_.mkdir(parents=True, exist_ok=True)
    for exe in BUILT:
        shutil.copy2(build / exe, bin_)
    print(f"built to {bin_}: {', '.join(Path(exe).name for exe in BUILT)}")
    if o.no_test:
        return
    # Test windows minimised, without focus and sound (platform/window.h): run_tests sets SILVER_BACKGROUND.
    options = [*(["--game", o.game] if o.game else []), *(["--jobs", str(o.jobs)] if o.jobs is not None else [])]
    if run_tests.main(options):
        sys.exit("silver_test failed")
    install(bin_, installed_folder())


if __name__ == "__main__":
    main()

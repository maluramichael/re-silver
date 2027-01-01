"""Checks our own C++ code: format, lint, tests with AddressSanitizer, leaks, Linux build in WSL (handbook 26).

    uv run --no-project python -I tools/check.py             format (all), lint (changed), tests with ASan without game
                                                             data, the cases with game data that the change can break
                                                             (tools/affected.py --run), linux
    uv run --no-project python -I tools/check.py --full      also leaks and the tests with game data, if there is any (CI)
    uv run --no-project python -I tools/check.py --fix       formats all files
    uv run --no-project python -I tools/check.py --only format,tidy [--all]    single steps; --all: lint over all files
    --base <ref>   what "changed" is compared with (default: origin/master, else the last pushed state of the branch)

On macOS and Linux it hands over to tools/check.sh (--fix, --all). Step linux builds the repo in WSL with clang, as
.github/workflows/platforms.yml does. All tools come from Visual Studio 2022 (clang-format, clang-tidy, Ninja, v143 with
ASan), none from the PATH, so the same versions run here and on GitHub. Check builds are in .local/build-check.

Template: re-playbook/templates/tools/check.py, plus the anvil tag check and without check_unused_parameters.py.
"""
from __future__ import annotations

import argparse
import contextlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, git, run

# Project. tools/check.sh and tools/sauber.py read lines of the form NAME = "value" from here, so keep these plain
# strings (no r or f prefix) on one line.
ARCH = "x86"  # x64 for projects without XP
FOLDERS = "engine|app|launcher|setup|tests"  # own code
EXTENSIONS = "c|cpp|h"  # e.g. "c|cpp|h|inc"
TEST_EXE = ".local/bin-{}/silver_test.exe"  # {} = asan or leak (ReCheck.cmake); a tuple for several test programs
DATA_DIR = machine.config(required=False).get("game_dir", ".local/game")  # used only with --full; GitHub has neither
TEST_ARGS = ["{data}"]  # {data} = game folder. A runner of its own reads the first argument as a name filter: then
#                         nothing runs and all is green. Use ["--data", "{data}"] or [] there.
BACKGROUND_ENV = "SILVER_BACKGROUND"  # handbook 18
CMAKE_ARGS: list[str] = []
DATA_ENV = ""  # runner of its own: the game folder as an environment variable (set only with --full)
BUILD_TARGET = ""  # build only this target (or a tuple of them), e.g. the test program; "" = all
TEST_ENV = {"SILVER_TEST_MEM_MB": "3072"}  # memory limit of the tests; ASan with game data needs more (--full)
BUILD_LOCK = ""  # mutex of tools/build.py, e.g. "Global\\SPIEL-build"
ASAN_OPTIONS = ""  # e.g. "quarantine_size_mb=32"; never continue_on_error=1 (ends with 0)
TIDY_SKIP = "/third_party/"  # no lint: foreign code (e.g. Lua); hook rebuilds e.g. "/third_party/|^src/.*/game/"

STEPS = ("format", "tidy", "asan", "affected", "leak", "linux")
JOBS = 4
DISTRO = "Ubuntu-24.04"

LINUX_BUILD = r"""
set -e
export PATH=/usr/local/bin:/usr/bin:/bin
root="$HOME/.cache/re-check/$1"
list="$PWD/$2"
mkdir -p "$root/src"
exec 9> "$root/lock"
flock -w 900 9 || { echo "another Linux check of $1 has been running for 15 minutes"; exit 1; }
# Mirror on the Linux file system, shared by all worktrees. --checksum without --times: a file gets a new time only when
# its content changed, so Ninja rebuilds exactly that, whichever worktree it comes from.
timeout 600 rsync --links --checksum --files-from="$list" --ignore-missing-args . "$root/src/"
(cd "$root/src" && find . \( -type f -o -type l \) -printf '%P\n' | LC_ALL=C sort | LC_ALL=C comm -23 - <(LC_ALL=C sort "$list") | xargs -r -d '\n' rm -f --)
hint="packages: apt-get install -y clang cmake ninja-build rsync libsdl2-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev"
timeout 600 cmake -S "$root/src" -B "$root/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ > "$root/build.log" 2>&1 || { tail -n 30 "$root/build.log"; echo "$hint"; exit 1; }
timeout 1800 cmake --build "$root/build" --parallel 4 -- -k 0 > "$root/build.log" 2>&1 || { grep -v '^\[[0-9]*/[0-9]*\]' "$root/build.log" | grep -B 3 -A 6 -E 'error|FAILED' | cut -c 1-400 | head -n 60; echo "full log in WSL: $root/build.log"; exit 1; }
"""


def several(value) -> tuple[str, ...]:
    """A setting that is one string or a list of them; "" means none."""
    return tuple(v for v in ([value] if isinstance(value, str) else value) if v)


def anvil_problem(cmake: str) -> str:
    found = re.search(r"FetchContent_Declare\(\s*anvil\b[^)]*?\bGIT_TAG\s+([^\s)]+)", cmake, re.I | re.S)
    if not found:
        return "CMakeLists.txt: FetchContent_Declare(anvil ... GIT_TAG ...) is missing"
    if not re.fullmatch(r"v\d+\.\d+\.\d+", found[1]):
        return (f"anvil has to be on a tag vX.Y.Z, not on '{found[1]}': uv run --no-project python -I "
                "tools/anvil_bump.py --to <tag> --cmd <build and tests>")
    return ""


def leak_problem(output: str) -> str:
    """What is wrong with the line of re::leaked_bytes (anvil include/re/leak_check.h). Without it nothing was measured."""
    found = re.findall(r"^leaks: (\d+) bytes in (\d+) measurements", output, re.M)
    if not found or int(found[-1][1]) == 0:
        return "the leak check measured nothing: the test program has to run every case through re::leaked_bytes"
    return f"leak check: {found[-1][0]} bytes left behind" if int(found[-1][0]) else ""


class Check:
    def __init__(self, o: argparse.Namespace):
        self.o = o
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        found = subprocess.run([vswhere, "-latest", "-products", "*", "-version", "[17.0,18.0)", "-property",
                                "installationPath"], capture_output=True, encoding="utf-8").stdout.strip()
        if not found:
            sys.exit("Visual Studio 2022 is missing")
        self.vs = Path(found)
        self.llvm = self.vs / "VC/Tools/Llvm/x64/bin"
        if not (self.llvm / "clang-tidy.exe").is_file():
            sys.exit("clang-format/clang-tidy are missing (Visual Studio component 'C++ Clang tools for Windows')")
        self.sources = [f for f in git("ls-files", "--cached", "--others", "--exclude-standard").splitlines()
                        if re.match(rf"({FOLDERS})/.*\.({EXTENSIONS})$", f, re.I) and (REPO / f).is_file()]
        if not self.sources:
            sys.exit(f"no source files under {FOLDERS}")
        self.cmake = ""

    def load_vc(self) -> None:
        bat = self.vs / "VC/Auxiliary/Build/vcvarsall.bat"
        done = subprocess.run(f'cmd.exe /c "call "{bat}" {ARCH} >nul 2>&1 && set"', capture_output=True, encoding="oem")
        if done.returncode:
            sys.exit(f"vcvarsall {ARCH} failed")
        os.environ.update(re.findall(r"^([^=\n]+)=(.*)$", done.stdout, re.M))

    def configure(self, mode: str) -> str:
        """Configures the check build and returns its folder."""
        if not self.cmake:
            self.load_vc()
            own = self.vs / "Common7/IDE/CommonExtensions/Microsoft/CMake"
            self.cmake = shutil.which("cmake") or str(own / "CMake/bin/cmake.exe")
            self.ninja = own / "Ninja/ninja.exe"
        folder = f".local/build-check/{mode}"
        # cl by name: with a MinGW in the PATH CMake would take g++ for Ninja.
        run(self.cmake, "-S", ".", "-B", folder, "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={self.ninja}",
            "-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl",
            f"-DCMAKE_BUILD_TYPE={'Debug' if mode == 'leak' else 'RelWithDebInfo'}", f"-DRE_CHECK={mode}", *CMAKE_ARGS,
            failure=f"cmake ({mode}) failed")
        return folder

    def format(self) -> None:
        tool = self.llvm / "clang-format.exe"
        run(tool, "--version")  # must be the same here and on GitHub
        bad = False
        # --fix twice: trailing comments behind broken one-liners only settle in the second pass.
        for options in (["-i"], ["-i"]) if self.o.fix else (["--dry-run", "--Werror"],):
            for i in range(0, len(self.sources), 50):
                bad |= subprocess.run([tool, *options, *self.sources[i:i + 50]], cwd=REPO).returncode != 0
        if bad:
            sys.exit("format differs: tools/check.py --fix")
        if self.o.fix:
            return
        # Shared code (handbook 27): anvil only on a fixed tag vX.Y.Z, never on master or a branch.
        if problem := anvil_problem((REPO / "CMakeLists.txt").read_text(encoding="utf-8")):
            sys.exit(problem)
        # Convention for public rebuilds (handbook 15): a valid .recomp.json.
        if (REPO / "tools/check_recomp.py").is_file():
            import check_recomp
            check_recomp.main([])
        # Committed hooks without a user path: "graphify hook install" writes one into them (handbook 32).
        if private := git("grep", "-nIE", r"[A-Za-z]:[\/]+Users[\/]", "--", ".githooks", ".claude/settings.json"):
            sys.exit(f"{private}\nuser path in a committed file: set _PINNED='' in the hooks")

    def changed(self) -> list[str]:
        # origin/master first: @{push} is the card's branch, after a rebase far behind.
        bases = (git("merge-base", "HEAD", ref) for ref in ([self.o.base] if self.o.base else ["origin/master", "@{push}"]))
        base = next(filter(None, bases), "")
        if not base:
            print("no base to compare with, checking all files")
            return self.sources
        # Pure format commits do not count, else every old finding would be due after the first one.
        ignore = REPO / ".git-blame-ignore-revs"
        skip = set(re.findall(r"^[0-9a-f]{40}", ignore.read_text(encoding="utf-8"), re.M)) if ignore.is_file() else set()
        files = set(git("diff", "--name-only", "--diff-filter=ACMR", "HEAD").splitlines())
        files.update(git("ls-files", "--others", "--exclude-standard").splitlines())
        for commit in git("rev-list", f"{base}..HEAD").splitlines():
            if commit not in skip:
                files.update(git("diff-tree", "--no-commit-id", "--name-only", "-r", "--diff-filter=ACMR", commit).splitlines())
        return [f for f in self.sources if f in files]

    def tidy(self) -> None:
        files = self.sources if self.o.all else self.changed()
        headers = [f for f in files if not f.endswith((".c", ".cpp"))]
        # ponytail: headers are only checked through a .cpp that is checked, --all finds the rest.
        files = [f for f in files if f.endswith((".c", ".cpp")) and not (TIDY_SKIP and re.search(TIDY_SKIP, f, re.I))]
        if not files:
            print("no changed .cpp")
            # sauber.py --gate checks changed headers through the .cpp that include them and reads this database.
            if headers:
                self.configure("asan")
            return
        folder = self.configure("asan")
        database = json.loads((REPO / folder / "compile_commands.json").read_text(encoding="utf-8"))
        known = {os.path.normcase(os.path.abspath(entry["file"])) for entry in database}
        files = [f for f in files if os.path.normcase(os.path.abspath(REPO / f)) in known]
        if not files:
            print("the changed files belong to no target")
            return
        print(f"{len(files)} files")

        def lint(file: str) -> str:
            done = subprocess.run([self.llvm / "clang-tidy.exe", "-p", folder, "--quiet",
                                   f"--extra-arg=-m{'32' if ARCH == 'x86' else '64'}", file], cwd=REPO,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
            return (done.stdout or f"{file}: exit {done.returncode}") if done.returncode else ""

        with ThreadPoolExecutor(JOBS) as pool:
            findings = list(filter(None, pool.map(lint, files)))
        if findings:
            print(*findings, sep="\n")
            sys.exit(f"clang-tidy has findings in {len(findings)} files")

    def tests(self, mode: str) -> None:
        folder = self.configure(mode)
        targets = several(BUILD_TARGET)
        lock = machine.mutex((BUILD_LOCK,), 300, f"build lock {BUILD_LOCK} still taken after 5 minutes, try again later"
                             ) if BUILD_LOCK else contextlib.nullcontext()
        with lock, machine.build_slot():
            # -k 0: all errors of a run, not only the first
            run(self.cmake, "--build", folder, "-j", str(JOBS), *(["--target", *targets] if targets else []), "--",
                "-k", "0", failure=f"build ({mode}) failed")
        os.environ[BACKGROUND_ENV] = "1"
        os.environ.update(TEST_ENV)
        # In a work tree the game data is in the main one.
        data_dir = DATA_DIR if (REPO / DATA_DIR).exists() else str(machine.main_worktree() / DATA_DIR)
        # Without --full an empty folder: the cases with data under ASan are too much for every push.
        data = data_dir
        if not self.o.full:
            data = ".local/build-check/no-game"
            (REPO / data).mkdir(parents=True, exist_ok=True)
        for exe in several(TEST_EXE):
            # Foreign options never: continue_on_error=1 lists findings and still ends with 0.
            os.environ.pop("ASAN_OPTIONS", None)
            if ASAN_OPTIONS:
                os.environ["ASAN_OPTIONS"] = ASAN_OPTIONS
            # Without --full the variable is missing: cases with data are skipped instead of failing on an empty folder.
            if DATA_ENV:
                os.environ.pop(DATA_ENV, None)
                if self.o.full and (REPO / data_dir).exists():
                    os.environ[DATA_ENV] = str((REPO / data_dir).resolve())
            begin = time.monotonic()
            output = []
            command = [REPO / exe.format(mode), *(arg.replace("{data}", data) for arg in TEST_ARGS)]
            with subprocess.Popen(command, cwd=REPO, stdout=subprocess.PIPE, encoding="utf-8", errors="replace") as test:
                for line in test.stdout:
                    print(line, end="")
                    output.append(line)
            print(f"tests ({mode}): {time.monotonic() - begin:.0f} s")
            if test.returncode:
                sys.exit(f"tests ({mode}) failed, exit {test.returncode}")
            if mode == "leak" and (problem := leak_problem("".join(output))):
                sys.exit(problem)

    def affected(self) -> None:
        """The cases with game data that the change can break, chosen by tools/affected.py. --full runs them all."""
        if self.o.full or not (REPO / "tools/affected.py").is_file():
            print("--full runs every case" if self.o.full else "no tools/affected.py")
            return
        run(sys.executable, "-I", REPO / "tools/affected.py", "--run", *(["--base", self.o.base] if self.o.base else []),
            failure="tests of the change failed (tools/affected.py)")

    def linux(self) -> None:
        """MSVC accepts things that clang on GitHub refuses. Without WSL it only says so."""
        if DISTRO not in distributions():
            print(f"no WSL distribution {DISTRO}, Linux build not checked: GitHub builds it after the push")
            return
        if wsl(120, "-d", DISTRO, "--exec", "true") != 0:
            print(f"WSL distribution {DISTRO} does not start (try wsl --shutdown), Linux build not checked: GitHub builds "
                  "it after the push")
            return
        files = ".local/build-check/linux-files.txt"
        (REPO / files).parent.mkdir(parents=True, exist_ok=True)
        (REPO / files).write_bytes((git("ls-files", "--cached", "--others", "--exclude-standard") + "\n").encode())
        begin = time.monotonic()
        with machine.build_slot():
            # One mirror per game for all its worktrees: the folder of the main work tree names it.
            code = wsl(2700, "-d", DISTRO, "--cd", str(REPO), "--exec", "bash", "-c", LINUX_BUILD, "check-linux",
                       machine.main_worktree().name, files)
        print(f"Linux build: {time.monotonic() - begin:.0f} s")
        if code is None:
            sys.exit("Linux build: WSL did not finish within 45 minutes (try wsl --shutdown)")
        if code:
            sys.exit("Linux build (clang in WSL) failed")


def distributions() -> set[str]:
    """From the registry, not from "wsl -l": it answers even when WSL hangs."""
    import winreg
    names = set()
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Lxss") as root:
            for i in range(winreg.QueryInfoKey(root)[0]):
                with winreg.OpenKey(root, winreg.EnumKey(root, i)) as key:
                    try:
                        names.add(winreg.QueryValueEx(key, "DistributionName")[0])
                    except FileNotFoundError:
                        pass
    except FileNotFoundError:
        pass
    return names


def wsl(seconds: int, *arguments: str) -> int | None:
    """Exit code, None after the time limit: a hung WSL must not hold a push for ever."""
    process = subprocess.Popen(["wsl.exe", *arguments])
    try:
        return process.wait(seconds)
    except subprocess.TimeoutExpired:
        subprocess.run(["taskkill", "/t", "/f", "/pid", str(process.pid)], capture_output=True)
        return None


def options(argv: list[str] | None = None) -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--only", default="", metavar="STEP,STEP", help=", ".join(STEPS))
    p.add_argument("--full", action="store_true")
    p.add_argument("--fix", action="store_true")
    p.add_argument("--all", action="store_true")
    p.add_argument("--base", default="", metavar="REF")
    o = p.parse_args(argv)
    if o.fix:
        o.steps = ["format"]
    elif o.only:
        o.steps = o.only.split(",")
    else:
        o.steps = [step for step in STEPS if o.full or step != "leak"]
    if unknown := set(o.steps) - set(STEPS):
        p.error(f"unknown step {', '.join(sorted(unknown))} ({', '.join(STEPS)})")
    return o


def main(argv: list[str] | None = None) -> None:
    o = options(argv)
    if not machine.WINDOWS:
        if o.only or o.full or o.base:
            sys.exit("only --fix and --all here, see tools/check.sh")
        run("sh", "tools/check.sh", *(["--fix"] if o.fix else ["--all"] if o.all else []))
        return
    import ctypes
    kernel = ctypes.windll.kernel32
    kernel.GetCurrentProcess.restype = ctypes.c_void_p
    kernel.SetPriorityClass(ctypes.c_void_p(kernel.GetCurrentProcess()), 0x4000)  # below normal, the machine is in use
    check = Check(o)
    for step in o.steps:
        print(f"== check: {step}")
        if step in ("asan", "leak"):
            check.tests(step)
        else:
            getattr(check, step)()
    print("check: all good")


if __name__ == "__main__":
    main()

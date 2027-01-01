"""Runs only the tests that a change can break. The same diff on the same commit always gives the same list, and every
chosen test comes with its reason. No test is left out without one.

    uv run --no-project python -I tools/affected.py                 what the change selects, one reason per test
    uv run --no-project python -I tools/affected.py --run           build what is needed and run it
    uv run --no-project python -I tools/affected.py --full          build and run everything
    uv run --no-project python -I tools/affected.py --record        --full, and write down what each case ran (nightly)
    uv run --no-project python -I tools/affected.py --released      exit 1 unless a full run passed for this commit
    uv run --no-project python -I tools/affected.py --explain TEST  why a test was chosen or not
    ... --base REF compares with another commit, --json prints the selection for machines,
    ... --budget S runs of the chosen cases the cheapest first, as many as fit into S seconds, and names the others,
    ... --pre-push reads the ref lines of git's pre-push hook from stdin and runs what the pushed commits select,
                   within PUSH_SECONDS of the project. A green --run of the same content counts, before the commit too.

The change is everything since the merge base with origin/master: commits, staged, unstaged and untracked files, both
names of a rename, the old state of a deleted file. The selection is the union of four layers:
  A  what each case ran. --record runs every case under a small debugger that stops once at each function of the test
     program and the programs it starts (linker map, Windows), and keeps per case the source files whose functions ran,
     in the git folder, shared by all work trees. A changed .cpp selects the cases that ran it; a changed header the
     cases that ran a file including it; a .cpp with global data also the cases that ran a file including its header.
     The changes since the record count too. Without a record, or for a file or case it does not know: the include
     graph, read with a regex, where a test reaches the code behind every header it reaches (that is nearly all).
  B  RULES of the project for what no compiler sees: data files, files a test reads as text, tools.
  C  SMOKE runs with every selection, and a changed test source runs all of its cases.
  D  everything: a path that neither knows, the build system, the test frame, the selector itself. Documentation
     selects nothing and says so. A code change that selects nothing is an error.
--run builds, runs all cases without game data in one process, then the chosen cases with game data, each in a process
of its own, JOBS at once, with a time limit; the test program limits its memory itself. A failed case runs once more
alone: it stays red, the second run only says flaky or real. A green state is remembered and never run twice.
Why the budget: a few cases take most of the time and run nearly all code, so nearly every change selects them. In
re-freelancer the cheapest 90 s of the selection noticed all 32 faults of its proof, the whole selection took 410 s.

Template: re-playbook/templates/tools/affected.py, copied unchanged; the project's table and settings are in
tools/affected_rules.py. Standard library only, for Windows, macOS and Linux (the record only on Windows).
"""
from __future__ import annotations

import argparse
import contextlib
import hashlib
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))  # python -I leaves the folder of the script out
import affected_rules as project  # noqa: E402

EVERYTHING = "*"  # in a rule: every test
JOBS = 4  # cases at once
KEEP = 8  # records in the git folder
PUSH_SECONDS = 90  # the budget of --pre-push, if the project sets none
UNKNOWN_SECONDS = 5.0  # what the budget counts for a case without a time in the record
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', re.S)
# A definition at the start of a line: the last name before "(" (a function) or before "=", "{" or "[" (a variable).
DEFINED = re.compile(r"^(?!(?:namespace|using|typedef|return|static_assert|if|for|while|switch|case|else|do|template)\b)"
                     r"[A-Za-z_][\w:<>,*&~ ]*?\b((?:\w+::)*~?\w+)\s*(?:\(|\[[^\]]*\]\s*=|=|\{)", re.M)


def git(*args: str, check: bool = True) -> str:
    done = subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=ROOT, capture_output=True, encoding="utf-8",
                          errors="replace")
    if check and done.returncode:
        raise RuntimeError(f"git {' '.join(args)}: {done.stderr.strip()}")
    return done.stdout


def setting(name: str, default=None):
    """A setting of the project; a dict keyed by "win32", "darwin" and "linux" is one per platform."""
    value = getattr(project, name, default)
    if isinstance(value, dict) and value and set(value) <= {"win32", "darwin", "linux"}:
        return value.get(sys.platform if sys.platform in value else "linux", default)
    return value


def git_folder() -> Path:
    return Path(git("rev-parse", "--path-format=absolute", "--git-common-dir").strip())


# --- The change --------------------------------------------------------------------------------------------------

def merge_base(base: str, head: str = "HEAD") -> str:
    for ref in [base] if base else ["origin/master", "@{push}"]:
        found = git("merge-base", head, ref, check=False).strip()
        if found:
            return found
    return ""


def changed(base: str, head: str | None = None) -> list[str]:
    """Paths changed from `base` to `head` (None: the work tree with untracked files). A rename gives both names."""
    files = []
    for line in git("diff", "--name-status", "-M", "--no-ext-diff", base, *([head] if head else [])).splitlines():
        files += line.split("\t")[1:]
    if head is None:
        files += git("ls-files", "--others", "--exclude-standard").splitlines()
    return sorted(set(files))


def pushed(ref_lines: list[str]) -> tuple[str, str] | None:
    """(base, head) of what a push sends, from the lines of pre-push; None when it sends no commit."""
    for line in ref_lines:
        fields = line.split()
        if len(fields) != 4 or set(fields[1]) == {"0"}:  # nothing, or a deleted branch
            continue
        remote = fields[3] if set(fields[3]) != {"0"} else ""
        base = (remote and git("merge-base", remote, fields[1], check=False).strip()) or merge_base("", fields[1])
        return base, fields[1]
    return None


# --- The include graph -------------------------------------------------------------------------------------------

def texts(commit: str | None) -> dict[str, str]:
    """Every source of the project, in a commit or (None) in the work tree."""
    pattern = re.compile(project.SOURCES)
    if commit is None:
        names = git("ls-files", "--cached", "--others", "--exclude-standard").splitlines()
        return {n: (ROOT / n).read_text(encoding="utf-8", errors="replace") for n in names
                if pattern.match(n) and (ROOT / n).is_file()}
    names = [n for n in git("ls-tree", "-r", "--name-only", commit).splitlines() if pattern.match(n)]
    batch = subprocess.run(["git", "cat-file", "--batch"], cwd=ROOT, input="".join(f"{commit}:{n}\n" for n in names).encode(),
                           capture_output=True, check=True).stdout
    found, at = {}, 0
    for name in names:
        end = batch.index(b"\n", at)
        size = int(batch[at:end].split()[2])
        found[name] = batch[end + 1:end + 1 + size].decode("utf-8", "replace")
        at = end + 2 + size
    return found


class Graph:
    """Who includes whom, which .cpp implements which header, and which cases each test source holds. Built over the
    sources of the work tree and of the base commit, so a deleted or renamed file keeps its old links."""

    def __init__(self, sources: list[dict[str, str]]):
        self.files: set[str] = set().union(*sources)
        self.includes: dict[str, set[str]] = {f: set() for f in self.files}
        self.owners: dict[str, set[str]] = {}  # .cpp -> headers whose code it holds
        for text_of in sources:
            for name, text in text_of.items():
                self.includes[name] |= self.read_includes(name, text)
                if not name.endswith(".h") and not re.match(project.TESTS, name):  # a test source implements nothing
                    self.owners.setdefault(name, set()).update(self.read_owners(name, text, text_of))
        self.uses = {f: set(v) for f, v in self.includes.items()}  # includes, and from a header to its .cpp
        for cpp, headers in self.owners.items():
            for header in headers:
                self.uses[header].add(cpp)
        self.cases: dict[str, list[str]] = {name: re.findall(project.CASE, text, re.M)
                                            for name, text in sources[0].items() if re.match(project.TESTS, name)}
        for pattern, entries in getattr(project, "STARTS", {}).items():  # a test that starts a program needs all of it
            for test_source in self.cases:
                if re.match(pattern, test_source):
                    self.uses[test_source] |= set(entries) & self.files
        self.reach = {t: self.closure(t, self.uses) for t in self.cases}
        self.header_closure: dict[str, dict[str, str]] = {}

    def read_includes(self, name: str, text: str) -> set[str]:
        found = set()
        folder = name.rpartition("/")[0]
        for include in INCLUDE.findall(text):
            for where in (folder, *project.INCLUDE_DIRS):
                candidate = os.path.normpath(f"{where}/{include}" if where else include).replace(os.sep, "/")
                if candidate in self.files:
                    found.add(candidate)
                    break
        return found

    def read_owners(self, name: str, text: str, text_of: dict[str, str]) -> set[str]:
        """The header of the same name, and every included header that names something this file defines
        (battle_weapons.cpp holds part of battle.h)."""
        found = {f"{name.rpartition('.')[0]}.h"} & self.files
        names = {part.lstrip("~") for qualified in DEFINED.findall(COMMENT.sub("", text)) for part in qualified.split("::")}
        names.discard("main")
        if names:
            mention = re.compile(r"\b(" + "|".join(sorted(map(re.escape, names))) + r")\b")
            for header in self.read_includes(name, text):
                if header.endswith(".h") and mention.search(COMMENT.sub("", text_of.get(header, ""))):
                    found.add(header)
        return found

    @staticmethod
    def closure(start: str, edges: dict[str, set[str]]) -> dict[str, str]:
        """Every file `start` reaches, each with the file it was reached from."""
        parent, todo = {start: ""}, [start]
        while todo:
            at = todo.pop()
            for nxt in sorted(edges.get(at, ())):
                if nxt not in parent:
                    parent[nxt] = at
                    todo.append(nxt)
        return parent

    def included_by(self, source: str) -> dict[str, str]:
        """The headers a source file reads when it is compiled."""
        if source not in self.header_closure:
            self.header_closure[source] = self.closure(source, self.includes)
        return self.header_closure[source]

    def chain(self, tree: dict[str, str], target: str) -> str:
        found, at = [], target
        while at:
            found.append(at)
            at = tree.get(at, "")
        return " -> ".join(found[::-1])


# --- The record: what each case ran (Windows) -------------------------------------------------------------------

def read_map(path: Path) -> tuple[dict[int, str], int | None, set[str]]:
    """From a linker map of MSVC: {relative address: object} of the functions that belong to their object, the address
    of main, and the objects with global data. Left out: inline functions (a header's, placed in any object that uses
    it) and the initialisers of globals (??__E, ??__F), which every process runs before main."""
    text = path.read_text(encoding="latin-1")
    base = int(re.search(r"Preferred load address is ([0-9a-fA-F]+)", text)[1], 16)
    publics = text.split(" Static symbols")[0]
    functions, main = {}, None
    for m in re.finditer(r"^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8,16}) f (i )?\s*(\S+)$", text, re.M):
        if m[1] in ("_main", "main", "_wmain", "wmain", "_WinMain@16", "WinMain", "_wWinMain@16", "wWinMain"):
            main = int(m[2], 16) - base
        if not m[3] and not m[1].startswith(("??__E", "??__F")):
            functions[int(m[2], 16) - base] = m[4]
    data = set(re.findall(r"^ 000[2-9]:[0-9a-f]{8}\s+\?[^?\s]\S*@@[23]\S*\s+[0-9a-f]{8,16}\s{5}(\S+)$", publics, re.M))
    return functions, main, data


def debug(command: list[str], maps: dict, seconds: float, **popen) -> tuple[int | None, dict[str, set[int]]]:
    """Runs `command` and the programs it starts under a debugger that sets a breakpoint on every function of `maps`
    ({exe name: (functions, main, data)}) once main starts and takes it away at the first stop. Gives the exit code
    (None after `seconds`) and the functions that ran, per exe. Costs a fraction of a second per process."""
    import ctypes
    import struct
    from ctypes import wintypes
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    memory = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
    k.ReadProcessMemory.argtypes = k.WriteProcessMemory.argtypes = memory
    k.WaitForDebugEvent.argtypes = [ctypes.c_void_p, wintypes.DWORD]
    k.ContinueDebugEvent.argtypes = [wintypes.DWORD, wintypes.DWORD, wintypes.DWORD]
    k.FlushInstructionCache.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t]
    k.OpenThread.restype = wintypes.HANDLE
    k.OpenThread.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    k.GetFinalPathNameByHandleW.argtypes = [wintypes.HANDLE, wintypes.LPWSTR, wintypes.DWORD, wintypes.DWORD]
    k.Wow64GetThreadContext.argtypes = k.Wow64SetThreadContext.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
    k.GetThreadContext.argtypes = k.SetThreadContext.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
    k.IsWow64Process.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.BOOL)]

    def arm(process, base: int, rvas, saved: dict) -> None:
        stop, old = ctypes.c_char(b"\xcc"), ctypes.c_char()
        for rva in rvas:
            if base + rva not in saved and k.ReadProcessMemory(process, base + rva, ctypes.byref(old), 1, None) and \
                    k.WriteProcessMemory(process, base + rva, ctypes.byref(stop), 1, None):
                saved[base + rva] = old.value
        k.FlushInstructionCache(process, None, 0)

    def resume_at(tid: int, address: int, wow: bool) -> None:
        thread = k.OpenThread(0x1A, False, tid)  # get and set context, suspend
        if wow:  # WOW64_CONTEXT: flags at 0, Eip at 184
            context = ctypes.create_string_buffer(716)
            struct.pack_into("<I", context, 0, 0x10001)
            k.Wow64GetThreadContext(thread, context)
            struct.pack_into("<I", context, 184, address)
            k.Wow64SetThreadContext(thread, context)
        else:  # CONTEXT of x64, 16 byte aligned: flags at 48, Rip at 248
            buffer = ctypes.create_string_buffer(1232 + 16)
            at = (ctypes.addressof(buffer) + 15) & ~15
            shift = at - ctypes.addressof(buffer)
            struct.pack_into("<I", buffer, shift + 48, 0x100001)
            k.GetThreadContext(thread, at)
            struct.pack_into("<Q", buffer, shift + 248, address)
            k.SetThreadContext(thread, at)
        k.CloseHandle(thread)

    process = subprocess.Popen(command, creationflags=0x1 | 0x4000,  # DEBUG_PROCESS, below normal priority
                               env={**popen.pop("env", os.environ), "_NO_DEBUG_HEAP": "1"}, **popen)
    event = ctypes.create_string_buffer(256)
    running, waiting, ran = {}, {}, {}  # pid -> (handle, base, saved bytes, functions ran, wow64); pid -> functions
    until, main_ended, code = time.monotonic() + seconds, False, None
    while not (main_ended and not running):
        if not k.WaitForDebugEvent(event, 1000):
            if time.monotonic() > until:
                subprocess.run(["taskkill", "/t", "/f", "/pid", str(process.pid)], capture_output=True)
                until, code = float("inf"), -1
            continue
        kind, pid, tid = struct.unpack_from("<III", event, 0)
        answer = 0x10002  # DBG_CONTINUE
        if kind == 3:  # a process starts
            file, handle, _, base = struct.unpack_from("<QQQQ", event, 16)
            path = ctypes.create_unicode_buffer(1024)
            length = k.GetFinalPathNameByHandleW(file, path, 1024, 0)
            name = os.path.basename(path.value[:length]).lower()
            k.CloseHandle(file)
            wow = wintypes.BOOL()
            k.IsWow64Process(handle, ctypes.byref(wow))
            functions, main, _ = maps.get(name, ({}, None, set()))
            running[pid] = (handle, base, {}, ran.setdefault(name, set()), bool(wow.value))
            waiting[pid] = functions if main is not None else None
            arm(handle, base, [main] if main is not None else functions, running[pid][2])
        elif kind == 1:  # an exception
            exception, = struct.unpack_from("<I", event, 16)
            address, = struct.unpack_from("<Q", event, 32)
            if exception in (0x80000003, 0x4000001F):  # a breakpoint, of x64 or of a 32 bit program
                if pid in running and address in running[pid][2]:
                    handle, base, saved, functions, wow = running[pid]
                    byte = saved[address]
                    if byte is not None:  # the first thread here; another one may wait at the same place
                        k.WriteProcessMemory(handle, address, ctypes.byref(ctypes.c_char(byte)), 1, None)
                        k.FlushInstructionCache(handle, address, 1)
                        saved[address] = None
                    resume_at(tid, address, wow)
                    functions.add(address - base)  # main too: a file with only main ran as well
                    if waiting.get(pid) is not None:
                        arm(handle, base, waiting.pop(pid), saved)
            else:
                answer = 0x80010001  # DBG_EXCEPTION_NOT_HANDLED: the program's own handlers take it
        elif kind == 6:  # a DLL loads: close its file
            k.CloseHandle(struct.unpack_from("<Q", event, 16)[0])
        elif kind == 5:  # a process ends
            running.pop(pid, None)
            main_ended |= pid == process.pid
        k.ContinueDebugEvent(pid, tid, answer)
    process.wait()
    return (process.returncode if code is None else None), ran


class Record:
    """What each case ran at one commit: {case: source files}, the sources linked into the programs, and the sources
    with global data. None of the sources: a case that failed while recorded."""

    def __init__(self, data: dict):
        self.commit = data["commit"]
        self.cases = {case: set(files) for case, files in data["cases"].items() if case not in data["failed"]}
        self.linked = set(data["linked"])
        self.data = set(data["data"])
        self.seconds: dict[str, float] = data.get("seconds", {})  # what each case took
        self.files = set(git("ls-tree", "-r", "--name-only", self.commit).splitlines())

    def built(self, path: str, graph: Graph) -> bool:
        """False for a source this platform does not build: it was there at the record, and neither it nor a file that
        includes it went into a program. A file that is new since the record may be built."""
        new = [f for f in graph.files if f not in self.files and not f.endswith(".h")]
        return path not in self.files or any(f == path or path in graph.included_by(f) for f in [*self.linked, *new])


def records() -> Path:
    return git_folder() / "affected"


def nearest_record(head: str = "HEAD") -> Record | None:
    """The record of the nearest commit that `head` contains."""
    best = None
    for file in records().glob("record-*.json"):
        commit = file.stem.removeprefix("record-")
        if subprocess.run(["git", "merge-base", "--is-ancestor", commit, head], cwd=ROOT).returncode == 0:
            distance = int(git("rev-list", "--count", f"{commit}..{head}").strip() or 0)
            if best is None or distance < best[0]:
                best = (distance, file)
    return Record(json.loads(best[1].read_text(encoding="utf-8"))) if best else None


def sources_of(objects: set[str], build: Path, graph: Graph) -> dict[str, set[str]]:
    """Object of a map ('freelancer_engine:battle.obj', 'test_x.obj') -> the sources of that name. Objects of foreign
    libraries (the runtime, fetched dependencies) have none. Two sources of one name both count."""
    own = {p.stem for p in build.rglob("*.lib") if "_deps" not in p.parts}
    by_stem: dict[str, set[str]] = {}
    for source in graph.files:
        if not source.endswith(".h"):
            by_stem.setdefault(source.rpartition("/")[2].rpartition(".")[0].lower(), set()).add(source)
    found = {}
    for obj in objects:
        library, _, name = obj.rpartition(":")
        if library and library not in own:
            continue
        stem = name.lower().removesuffix(".obj").removesuffix(".cpp").removesuffix(".mm")
        found[obj] = by_stem.get(stem, set())
    return found


def make_record(game: str, log: Path) -> bool:
    """Runs every case under the debugger and stores what each ran. Also a full run: False if a case failed."""
    build_dir, program = ROOT / project.RECORD_DIR, ROOT / project.RECORD_PROGRAM
    for command in project.RECORD_BUILD:
        if subprocess.run(command, cwd=ROOT, stdin=subprocess.DEVNULL).returncode:
            print("affected: build for the record failed", file=sys.stderr)
            return False
    commit = git("rev-parse", "HEAD").strip()
    clean = not git("status", "--porcelain", "--untracked-files=no").strip()
    maps = {p.with_suffix(".exe").name.lower(): read_map(p) for p in program.parent.glob("*.map")}
    graph = Graph([texts(None)])
    sources = sources_of({o for functions, _, data in maps.values() for o in [*functions.values(), *data]}, build_dir, graph)
    names = subprocess.run([str(program), "--list"], cwd=ROOT, capture_output=True, encoding="utf-8").stdout.split()
    env = {**os.environ, **setting("ENV", {})}
    seconds = setting("CASE_TIMEOUT_S", 3600)
    cases, failed, times = {}, [], {}

    def one(case: str):
        begin = time.monotonic()
        with open(log.parent / f"case-{case}.log", "wb") as out, lend() as (copy, folder):
            code, ran = debug([str(copy), game or str(empty_game()), f"={case}"], maps, seconds, cwd=folder, env=env,
                              stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
        files = set()
        for exe, rvas in ran.items():
            functions = maps.get(exe, ({},))[0]
            for obj in {functions[rva] for rva in rvas}:
                files |= sources.get(obj, set())
        return case, code, files, time.monotonic() - begin

    last = nearest_record()
    with copies(program, "record-slots") as lend, ThreadPoolExecutor(JOBS) as pool:
        for case, code, files, seconds_taken in pool.map(one, longest_first(names, last.seconds if last else {})):
            cases[case] = sorted(files)
            times[case] = round(seconds_taken, 1)
            if code != 0:
                failed.append(case)
                print(f"affected: FAIL {case} (exit {code})")
    with log.open("w", encoding="utf-8") as out:
        for case in names:
            part = log.parent / f"case-{case}.log"
            out.write(f"\n==== {case}\n" + part.read_text(encoding="utf-8", errors="replace"))
            part.unlink()
    if clean:
        records().mkdir(exist_ok=True)
        data = {"commit": commit, "cases": cases, "failed": failed, "seconds": times,
                "linked": sorted(set().union(*sources.values())),
                "data": sorted({s for functions, _, objs in maps.values() for o in objs for s in sources.get(o, ())})}
        (records() / f"record-{commit}.json").write_text(json.dumps(data, indent=0) + "\n", encoding="utf-8")
        for old in sorted(records().glob("record-*.json"), key=lambda p: p.stat().st_mtime)[:-KEEP]:
            old.unlink()
    print(f"affected: recorded {len(cases)} cases, {len(failed)} failed" + ("" if clean else
          ", not kept: the work tree has changes"))
    return not failed


def empty_game() -> Path:
    folder = ROOT / ".local/affected/no-game"
    folder.mkdir(parents=True, exist_ok=True)
    return folder


@contextlib.contextmanager
def copies(program: Path, name: str):
    """Gives a function that lends one program for one case. With the project setting COPIES each of the JOBS cases at
    once runs its own copy of `program` in a folder of its own, also its working folder: cases that write fixed names
    beside the program would else meet. Without it every case runs `program` itself in ROOT."""
    if not setting("COPIES", False):
        yield lambda: contextlib.nullcontext((program, ROOT))
        return
    folder = ROOT / ".local/affected" / name
    free: queue.Queue = queue.Queue()
    for i in range(JOBS):
        (folder / str(i)).mkdir(parents=True, exist_ok=True)
        free.put(Path(shutil.copy2(program, folder / str(i) / program.name)))

    @contextlib.contextmanager
    def lend():
        copy = free.get()
        try:
            yield copy, copy.parent
        finally:
            free.put(copy)

    try:
        yield lend
    finally:
        shutil.rmtree(folder, ignore_errors=True)


# --- Selection ---------------------------------------------------------------------------------------------------

class Selection:
    def __init__(self):
        self.everything: list[str] = []  # reasons to run everything
        self.cases: dict[str, str] = {}  # case -> reason
        self.lines: list[str] = []  # one per changed file
        self.error = ""


def rule_for(path: str):
    for pattern, tests, reason in project.RULES:
        match = re.match(pattern, path)
        if match:
            return (tests(ROOT, match) if callable(tests) else tests), reason
    return None


def by_record(path: str, graph: Graph, record: Record) -> dict[str, str]:
    """The cases the record says can see a change of `path`, each with its reason."""
    if path.endswith(".h"):
        users = {s: f"ran {s}, which reads {path}" for s in record.linked if path in graph.included_by(s)}
    else:
        users = {path: f"ran {path}"}
        if path in record.data:  # its global data is read where its header is read
            for header in graph.owners.get(path, ()):
                users.update({s: f"ran {s}, which reads {header}, the header of data in {path}"
                              for s in record.linked if header in graph.included_by(s) and s not in users})
    chosen = {}
    for case, ran in record.cases.items():
        hit = next((s for s in sorted(users) if s in ran), None)
        if hit:
            chosen[case] = users[hit]
    return chosen


def select(paths: list[str], graph: Graph | None, record: Record | None = None) -> Selection:
    s = Selection()
    silent = []
    test_of = {case: t for t, names in (graph.cases.items() if graph else ()) for case in names}
    for path in paths:
        rule = rule_for(path)
        chosen: dict[str, str] = {}
        if graph and path in graph.files and record and not rule and not record.built(path, graph):
            s.lines.append(f"{path}: nothing (not built on {sys.platform}, the record's programs hold none of it)")
            continue
        if graph and path in graph.files:
            known = record is not None and (path in record.linked or path.endswith(".h") and any(
                path in graph.included_by(f) for f in record.linked))
            if known:
                chosen = by_record(path, graph, record)
            for test_source, reached in graph.reach.items():  # cases the record does not know, or all without one
                if path in reached:
                    for case in graph.cases[test_source]:
                        if path == test_source:
                            chosen[case] = "its test source changed"
                        elif not known or case not in record.cases:
                            chosen.setdefault(case, f"{graph.chain(reached, path)}" + ("" if record else " (no record)"))
        if rule:
            tests, reason = rule
            if tests == EVERYTHING:
                s.everything.append(f"{path}: {reason}")
                s.lines.append(f"{path}: everything ({reason})")
                continue
            for pattern in tests:
                for case, test_source in test_of.items():
                    if pattern == test_source or re.search(pattern, case):
                        chosen.setdefault(case, f"{path}: {reason}")
            if not chosen:
                s.lines.append(f"{path}: nothing ({reason})")
                continue
        elif not (graph and path in graph.files):
            s.everything.append(f"{path}: no rule knows this path")
            s.lines.append(f"{path}: everything (no rule knows this path)")
            continue
        if not chosen:
            silent.append(path)
        for case, why in chosen.items():
            s.cases.setdefault(case, why)
        s.lines.append(f"{path}: {len(chosen)} cases")
    if graph is None and paths and not s.everything:
        s.everything.append("the include graph could not be read")
    for pattern in getattr(project, "SMOKE", ()):
        for case in test_of:
            if re.search(pattern, case):
                s.cases.setdefault(case, "smoke test, runs always")
    if silent:
        s.error = f"a code change that selects no test: {', '.join(silent)} (add a rule to tools/affected_rules.py)"
    return s


def selection_for(base: str, head: str | None) -> tuple[Selection, Graph | None, list[str]]:
    """The selection for the change from `base` to `head` (None: the work tree), and the changes it looked at: with a
    record also those since the commit of the record, which it cannot know."""
    paths = changed(base, head)
    record = nearest_record(head or "HEAD")
    if record:
        paths = sorted(set(paths) | set(changed(record.commit, head)))
    try:
        graph = Graph([texts(head), texts(base)])
    except (OSError, RuntimeError, subprocess.CalledProcessError, ValueError) as error:
        print(f"affected: include graph not readable ({error}), everything", file=sys.stderr)
        graph = None
    return select(paths, graph, record), graph, paths


# --- Running -----------------------------------------------------------------------------------------------------

def game_folder() -> str:
    """The game data, in this work tree or in the main one (read only, never linked)."""
    for folder in (ROOT, git_folder().parent):
        if (folder / project.GAME / project.GAME_FILE).is_file():
            return str(folder / project.GAME)
    return ""


def content() -> str:
    """The tree git would commit if every changed and untracked file were added: the same before and after the commit.
    Works on a copy of the index, the real one stays as it is."""
    index = Path(git("rev-parse", "--path-format=absolute", "--git-path", "index").strip())
    with tempfile.TemporaryDirectory() as folder:
        copy = Path(folder) / "index"
        if index.is_file():
            shutil.copyfile(index, copy)
        env = {**os.environ, "GIT_INDEX_FILE": str(copy)}
        subprocess.run(["git", "add", "-A"], cwd=ROOT, env=env, capture_output=True, check=True)
        return subprocess.run(["git", "write-tree"], cwd=ROOT, env=env, capture_output=True, check=True,
                              encoding="utf-8").stdout.strip()


def state_key(selection: list[str]) -> str:
    """The content a run tests, the chosen cases, the settings and the compiler. An equal key gives an equal result, so
    a green key never runs again."""
    parts = [content()]
    cache = ROOT / setting("CACHE", "")
    if cache.is_file():
        parts += re.findall(r"^CMAKE_\w*(?:COMPILER|FLAGS)\w*:\w+=.*$", cache.read_text(encoding="utf-8", errors="replace"),
                            re.M)
    parts += [*sorted(selection), game_folder()]
    return hashlib.sha256("\n".join(parts).encode()).hexdigest()


def remembered(key: str, write: bool = False, file: str = "green.txt") -> bool:
    memory = ROOT / ".local/affected" / file
    known = memory.read_text(encoding="utf-8").split() if memory.is_file() else []
    if write and key not in known:
        memory.parent.mkdir(parents=True, exist_ok=True)
        memory.write_text("\n".join((known + [key])[-50:]) + "\n", encoding="utf-8")
    return key in known


def run_program(args: list[str], seconds: float, program: Path | None = None, cwd: Path = ROOT
                ) -> tuple[int | None, str]:
    """Runs the test program (or a copy of it) and gives exit code and output; at the time limit it ends with everything
    it started and the exit code is None."""
    env = {**os.environ, **setting("ENV", {})}
    process = subprocess.Popen([str(program or ROOT / setting("PROGRAM")), *args], cwd=cwd, stdin=subprocess.DEVNULL,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env,
                               creationflags=0x4000 if sys.platform == "win32" else 0)  # below normal priority
    try:
        output = process.communicate(timeout=seconds)[0]
        return process.returncode, output.decode("utf-8", "replace")
    except subprocess.TimeoutExpired:
        if sys.platform == "win32":
            subprocess.run(["taskkill", "/t", "/f", "/pid", str(process.pid)], capture_output=True)
        else:
            process.kill()
        return None, process.communicate()[0].decode("utf-8", "replace")


def longest_first(cases: list[str], seconds: dict[str, float]) -> list[str]:
    """The slowest case starts first, else it would start late and alone decide the end. Unknown ones before it."""
    return sorted(cases, key=lambda c: -seconds.get(c, 1e9))


def within(cases: list[str], seconds: dict[str, float], budget: float) -> tuple[list[str], list[str]]:
    """(the cheapest cases that JOBS processes finish in `budget` seconds by the times of the record, the others)."""
    left, chosen = budget * JOBS, []
    order = sorted(cases, key=lambda c: (seconds.get(c, UNKNOWN_SECONDS), c))
    for case in order:
        left -= seconds.get(case, UNKNOWN_SECONDS)
        if left < 0:
            break
        chosen.append(case)
    return chosen, order[len(chosen):]


def run(cases: list[str] | None, log: Path, budget: float = 0) -> tuple[bool, list[str]]:
    """Builds, runs every case without game data in one process (seconds), then the chosen cases with game data (None:
    all), each in a process of its own, JOBS at once. A failed case runs once more alone, to say flaky or real.
    Gives whether all were green and the chosen cases that did not run, over the budget or without game data."""
    begin = time.monotonic()
    for command in setting("BUILD"):
        if subprocess.run(command, cwd=ROOT, stdin=subprocess.DEVNULL).returncode:
            print("affected: build failed", file=sys.stderr)
            return False, []
    built = time.monotonic()
    seconds = setting("CASE_TIMEOUT_S", 3600)
    code, output = run_program([str(empty_game())], seconds)
    log.write_text(output, encoding="utf-8")
    need_data = re.findall(r"^== (\w+) \(", output, re.M)  # the cases it skipped without game data
    red = {m[1] for m in re.finditer(r"^== (\w+)\n(?:(?!== ).*\n)*?FAIL", output, re.M)}
    if code != 0 and not red:
        red = {"(the run without game data, exit %s)" % code}
    game = game_folder()
    chosen = [c for c in need_data if cases is None or c in cases]
    left: list[str] = []
    record = nearest_record()
    seconds_of = record.seconds if record else {}
    if chosen and not game:
        print(f"affected: no game data in {project.GAME}: {len(chosen)} chosen cases with game data did not run")
        chosen, left = [], chosen
    elif budget:
        chosen, left = within(chosen, seconds_of, budget)
    if chosen and left:
        print(f"affected: {len(left)} chosen cases do not fit into {budget:.0f} s and did not run, names in the log "
              "(--run runs them)")
    if left:
        with log.open("a", encoding="utf-8") as out:
            out.write("\n==== chosen, but not run\n" + "\n".join(left) + "\n")

    def one(case: str) -> tuple[str, int | None, str]:
        with lend() as (copy, folder):
            return (case, *run_program([game if case in need_data else str(empty_game()), f"={case}"], seconds, copy,
                                       folder))

    with copies(ROOT / setting("PROGRAM"), "slots") as lend:
        with ThreadPoolExecutor(JOBS) as pool:
            for case, code, text in pool.map(one, longest_first(chosen, seconds_of)):
                with log.open("a", encoding="utf-8") as out:
                    out.write(f"\n==== {case}: exit {code}\n{text}")
                if code != 0:
                    print("\n".join(line for line in text.splitlines() if line.startswith("FAIL"))[-2000:])
                    red.add(case)
        for case in sorted(red):
            again = case.startswith("(") or one(case)[1] != 0
            print(f"affected: FAIL {case}" + ("" if again else ", passed when repeated: flaky, still red"))
    print(f"affected: {len(chosen)} of {len(need_data)} cases with game data and all without, "
          f"build {built - begin:.0f} s, tests {time.monotonic() - built:.0f} s")
    return not red, left


# --- Command -----------------------------------------------------------------------------------------------------

def show(s: Selection, total: int, as_json: bool) -> None:
    if as_json:
        print(json.dumps({"everything": s.everything, "cases": s.cases, "total": total, "error": s.error}, indent=1))
        return
    for line in s.lines:
        print(f"affected: {line}")
    if s.everything:
        print(f"affected: everything, {total} cases, because {s.everything[0]}")
    else:
        width = max(map(len, s.cases), default=0)
        for case, why in sorted(s.cases.items()):
            print(f"  {case:<{width}}  {why}")
        print(f"affected: {len(s.cases)} of {total} cases")
    if s.error:
        print(f"affected: error, {s.error}", file=sys.stderr)


def explain(test: str, s: Selection, graph: Graph | None, paths: list[str]) -> None:
    if s.everything:
        print(f"{test}: chosen, everything runs: {'; '.join(s.everything)}")
    elif test in s.cases:
        print(f"{test}: chosen, {s.cases[test]}")
    else:
        print(f"{test}: not chosen")
    record = nearest_record()
    if record and test in record.cases:
        print(f"  the record of {record.commit[:10]} says it ran {len(record.cases[test])} files; of the changed: "
              f"{', '.join(p for p in paths if p in record.cases[test]) or 'none'}")
    for test_source, names in (graph.cases.items() if graph else ()):
        if test in names:
            print(f"  in {test_source}, which reaches {len(graph.reach[test_source])} files through the include graph")
    print(f"  changed: {', '.join(paths)}")


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = p.add_mutually_exclusive_group()
    for name in ("--run", "--full", "--record", "--released", "--pre-push"):
        mode.add_argument(name, action="store_true")
    mode.add_argument("--explain", metavar="TEST")
    p.add_argument("--base", default="", metavar="REF", help="compare with this commit instead of origin/master")
    p.add_argument("--budget", type=float, default=0, metavar="S", help="seconds for the chosen cases with game data")
    p.add_argument("--json", action="store_true")
    o = p.parse_args(argv)
    clean = not git("status", "--porcelain").strip()
    full_key = git("rev-parse", "HEAD").strip()
    if o.released:
        if remembered(full_key, file="full.txt") and clean:
            return 0
        print("affected: this commit has no passed full run: tools/affected.py --full", file=sys.stderr)
        return 1
    log = ROOT / ".local/affected/last.log"
    log.parent.mkdir(parents=True, exist_ok=True)
    if o.full or o.record:
        if o.record and sys.platform != "win32":
            sys.exit("affected: the record needs Windows (linker map and debugger)")
        ok, left = (make_record(game_folder(), log), []) if o.record else run(None, log)
        if ok and clean and not left:
            remembered(full_key, write=True, file="full.txt")
        print(f"affected: full run {'green' if ok else 'red'}, log {log}")
        return 0 if ok else 1
    head = None
    budget = o.budget or (setting("PUSH_SECONDS", PUSH_SECONDS) if o.pre_push else 0)
    if o.pre_push:
        found = pushed(sys.stdin.read().splitlines())
        if found is None:
            return 0
        base, head = found
    else:
        base = merge_base(o.base)
    if not base:
        print("affected: no commit to compare with, everything")
        return (0 if run(None, log, budget)[0] else 1) if o.run or o.pre_push else 0
    s, graph, paths = selection_for(base, head)
    total = sum(map(len, graph.cases.values())) if graph else 0
    if o.explain:
        explain(o.explain, s, graph, paths)
        return 0
    if not (o.run or o.pre_push) or s.error or s.everything:
        show(s, total, o.json)
    else:
        print(f"affected: {len(s.cases)} of {total} cases" + "".join(f"\naffected: {line}" for line in s.lines))
    if s.error:
        return 2
    if not (o.run or o.pre_push) or not (s.everything or s.cases):
        return 0
    cases = None if s.everything else sorted(s.cases)
    whole = state_key(cases or [EVERYTHING])
    part = state_key([*(cases or [EVERYTHING]), f"budget {budget}"])
    if remembered(whole) or budget and remembered(part):
        print("affected: this state already passed with this selection")
        return 0
    ok, left = run(cases, log, budget)
    if ok and (not left or budget and game_folder()):
        remembered(part if left else whole, write=True)
    print(f"affected: {'green' if ok else 'red'}, log {log}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

"""Memory and time limit for whatever starts the game or the original: one worker once took 219 GB.

limit() holds for the current process and its children. A process over its memory limit gets a MemoryError or dies, and
when the first process ends, whatever it left running ends with it.
run() starts a command under such a limit and a time limit of its own and returns its exit code. When the time is over
the command and everything it started is ended, one line says so and the exit code is 124.

Windows: a job, the system itself refuses the memory.
macOS and Linux: a second process looks at the process tree every few milliseconds and ends what is over the limit. macOS
refuses every memory limit of setrlimit. Linux has one that works for a single process, it is set as well. A process
that detaches itself and loses its parent between two looks is not found.

uv run tools/guard.py [--seconds N] <program> ...

tools/check.py calls limit() itself. Template: re-playbook/templates/tools/guard.py, copied unchanged.
"""

import ctypes
import os
import signal
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

GB = 1 << 30
PROCESS_MEMORY, JOB_MEMORY, KILL_ON_CLOSE = 0x100, 0x200, 0x2000
TIMED_OUT = 124
LOOK_EVERY = 0.02  # seconds
_job = None  # the job or the watching process, stays until this process ends


class Limits(ctypes.Structure):
    _fields_ = [
        ("process_time", ctypes.c_int64), ("job_time", ctypes.c_int64), ("flags", wintypes.DWORD),
        ("min_set", ctypes.c_size_t), ("max_set", ctypes.c_size_t), ("processes", wintypes.DWORD),
        ("affinity", ctypes.c_size_t), ("priority", wintypes.DWORD), ("scheduling", wintypes.DWORD),
        ("io", ctypes.c_uint64 * 6), ("process_memory", ctypes.c_size_t), ("job_memory", ctypes.c_size_t),
        ("peak_process", ctypes.c_size_t), ("peak_job", ctypes.c_size_t),
    ]


def limit(process_gb=1.5, total_gb=16):
    global _job
    if not _job:
        start = _windows_job if sys.platform == "win32" else _watched
        _job = start(int(process_gb * GB), int(total_gb * GB))


def _windows_job(process_bytes, total_bytes):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.restype = kernel.GetCurrentProcess.restype = wintypes.HANDLE
    kernel.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
    kernel.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    kernel.SetPriorityClass.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel.SetPriorityClass(kernel.GetCurrentProcess(), 0x40)  # idle: whoever uses the machine comes first; children inherit it
    info = Limits(flags=PROCESS_MEMORY | JOB_MEMORY | KILL_ON_CLOSE,
                  process_memory=process_bytes, job_memory=total_bytes)
    job = kernel.CreateJobObjectW(None, None)
    if not (job and kernel.SetInformationJobObject(job, 9, ctypes.byref(info), ctypes.sizeof(info))
            and kernel.AssignProcessToJobObject(job, kernel.GetCurrentProcess())):
        raise ctypes.WinError(ctypes.get_last_error())
    return job


def _watched(process_bytes, total_bytes):
    # A session of its own, else Ctrl+C in the terminal ends the watcher before the processes it watches.
    watcher = subprocess.Popen(
        [sys.executable, "-I", str(Path(__file__).resolve()), "--watch", str(os.getpid()), str(process_bytes), str(total_bytes)],
        stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, start_new_session=True)
    with watcher.stdout:
        if watcher.stdout.readline() != b"watching\n":
            raise OSError("the memory watcher did not start")
    if sys.platform == "linux":
        import resource
        resource.setrlimit(resource.RLIMIT_DATA, (process_bytes, process_bytes))
    os.nice(19)  # whoever uses the machine comes first; children inherit it
    return watcher


class Usage(ctypes.Structure):
    """rusage_info_v0 of <sys/resource.h> on macOS."""
    _fields_ = [
        ("uuid", ctypes.c_uint8 * 16), ("user_time", ctypes.c_uint64), ("system_time", ctypes.c_uint64),
        ("idle_wakeups", ctypes.c_uint64), ("interrupt_wakeups", ctypes.c_uint64), ("pageins", ctypes.c_uint64),
        ("wired", ctypes.c_uint64), ("resident", ctypes.c_uint64), ("footprint", ctypes.c_uint64),
        ("started", ctypes.c_uint64), ("ended", ctypes.c_uint64),
    ]


class MacProcesses:
    def __init__(self):
        self.system = ctypes.CDLL("/usr/lib/libSystem.B.dylib")

    def look(self, pid):
        """(start time, bytes in use) or None when the process is gone. The footprint counts compressed memory too."""
        usage = Usage()
        if self.system.proc_pid_rusage(pid, 0, ctypes.byref(usage)) != 0:
            return None
        return usage.started, usage.footprint

    def children(self, parents):
        found = set()
        for parent in parents:
            pids = (ctypes.c_int * 4096)()
            count = self.system.proc_listchildpids(parent, pids, ctypes.sizeof(pids))
            found.update(pids[:max(count, 0)])
        return found


class LinuxProcesses:
    @staticmethod
    def _stat(pid):
        """The fields after the program name, which may hold spaces and brackets itself."""
        return Path(f"/proc/{pid}/stat").read_text(errors="replace").rpartition(")")[2].split()

    def look(self, pid):
        try:
            stat = self._stat(pid)
            if stat[0] == "Z":  # ended, its parent has not asked yet
                return None
            lines = Path(f"/proc/{pid}/status").read_text(errors="replace").splitlines()
        except OSError:
            return None
        return int(stat[19]), sum(int(line.split()[1]) << 10 for line in lines if line.startswith(("RssAnon:", "VmSwap:")))

    def children(self, parents):
        found = set()
        for entry in os.listdir("/proc"):
            if entry.isdigit():
                try:
                    if int(self._stat(entry)[1]) in parents:
                        found.add(int(entry))
                except OSError:
                    pass  # ended meanwhile
        return found


def watch(first, process_bytes, total_bytes):
    """Runs in the watching process, a child of the first process, until that one ends."""
    processes = MacProcesses() if sys.platform == "darwin" else LinuxProcesses()
    known = {}  # pid -> start time. A child stays known when its parent ends; the time tells a reused number apart.

    def end(pid):
        now = processes.look(pid)
        if now and now[0] == known[pid]:
            try:
                os.kill(pid, signal.SIGKILL)
            except ProcessLookupError:
                pass

    def look_around():
        """Bytes in use per process of the tree."""
        used, new = {}, {first} | set(known)
        while new:
            for pid in list(new):
                now = processes.look(pid)
                if now is None or known.setdefault(pid, now[0]) != now[0]:
                    known.pop(pid, None)
                    new.discard(pid)
                else:
                    used[pid] = now[1]
            new = processes.children(new) - set(used) - {os.getpid()} if new else set()
        return used

    look_around()
    print("watching", flush=True)
    while os.getppid() == first:
        used = look_around()
        over = [pid for pid, size in used.items() if size > process_bytes]
        if not over and sum(used.values()) > total_bytes:
            over = [max(used, key=used.get)]
        for pid in over:
            print(f"guard: process {pid} ended, it held {used[pid] / GB:.2f} GB, allowed are {process_bytes / GB:.2f} GB "
                  f"and {total_bytes / GB:.2f} GB for all", file=sys.stderr, flush=True)
            end(pid)
            # A large process takes a moment to go. Counted once more, it would cost another one its life.
            deadline = time.monotonic() + 1
            while processes.look(pid) and time.monotonic() < deadline:
                time.sleep(LOOK_EVERY / 10)
        time.sleep(LOOK_EVERY)
    known.pop(first, None)
    while known:  # again until nothing is left: a process may have started another one meanwhile
        for pid in list(known):
            end(pid)
        time.sleep(LOOK_EVERY)
        for pid in processes.children(set(known)) - set(known) - {os.getpid()}:
            now = processes.look(pid)
            if now:
                known[pid] = now[0]
        for pid in list(known):
            now = processes.look(pid)
            if now is None or now[0] != known[pid]:
                del known[pid]


def run(command, seconds=None, process_gb=1.5, total_gb=16, **options):
    """Exit code of the command; TIMED_OUT when it took longer than seconds. options go to subprocess.run.

    A process of its own does the guarding, so the caller survives the end of the tree."""
    helper = [sys.executable, "-I", str(Path(__file__).resolve()), "--run", str(seconds or 0), str(process_gb), str(total_gb)]
    return subprocess.run(helper + [str(part) for part in command], **options).returncode


def guarded(command, seconds, process_gb, total_gb):
    """The helper process of run()."""
    limit(process_gb, total_gb)
    windows = sys.platform == "win32"
    # The handles are passed explicitly, else a windowed program loses its messages. A group of its own takes the whole
    # tree along outside Windows.
    child = subprocess.Popen(command, stdout=sys.stdout, stderr=sys.stderr, start_new_session=not windows)
    try:
        code = child.wait(seconds or None)
    except subprocess.TimeoutExpired:
        print(f"guard: time limit of {seconds:g} s passed, process tree ended", file=sys.stderr, flush=True)
        code = TIMED_OUT
    finally:
        if not windows:  # on Windows the job ends what is left, when this process ends
            try:
                os.killpg(child.pid, signal.SIGKILL)
            except (ProcessLookupError, PermissionError):
                pass  # nothing left in the group
    return 128 - code if code < 0 else code


def main(args):
    if args[:1] == ["--watch"]:
        watch(*map(int, args[1:4]))
    elif args[:1] == ["--run"]:
        seconds, process_gb, total_gb = map(float, args[1:4])
        return guarded(args[4:], seconds, process_gb, total_gb)
    else:
        seconds = None
        if args[:1] == ["--seconds"]:
            seconds, args = float(args[1]), args[2:]
        if not args:
            raise SystemExit("usage: guard.py [--seconds N] <program> ...")
        return run(args, seconds)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

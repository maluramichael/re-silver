"""Exercise the launcher interface with real pipes on Windows and POSIX."""
import argparse
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
hidden_start = runpy.run_path(str(ROOT / "tools" / "hidden.py"))["popen"]


def run_engine(engine, *args, code=0):
    with hidden_start([str(engine), *map(str, args)], stdin=subprocess.DEVNULL,
                      stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                      env={"SDL_AUDIODRIVER": "dummy"}) as process:
        try:
            stdout, stderr = process.communicate(timeout=30)
        except subprocess.TimeoutExpired:
            process.kill()
            process.communicate()
            raise
        assert process.returncode == code, (args, process.returncode, stdout, stderr)
        return stdout.decode("utf-8").splitlines()


def beside(engine):
    return {entry.name: (entry.stat().st_size, entry.stat().st_mtime_ns)
            for entry in engine.parent.iterdir()}


def check_interface(engine, game, work):
    before = beside(engine)
    (version,) = run_engine(engine, "-version")
    assert version.startswith("re-silver ") and version.split(maxsplit=1)[1]
    run_engine(engine, "-version", "-log", work / "ignored.log", code=2)
    assert not (work / "ignored.log").exists()

    empty = work / "Spieldatensätze"
    empty.mkdir()
    (missing,) = run_engine(engine, "-check", "-data", empty, code=3)
    assert "missing fixed.pal" in missing, missing
    for name in ("fixed.pal", "silver/levels/menu.raw", "silver/levels/global/global/global.eng"):
        file = empty / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(b"\0")
    (partial,) = run_engine(engine, "-check", "-data", empty, code=3)
    assert partial.startswith("incomplete:"), partial

    for args in (("-not-an-option",), ("-menu", "-not-an-option"),
                 ("-log", "-mute"), ("-check", "-data")):
        run_engine(engine, *args, code=2)
    run_engine(engine, "-data", work / "Missing", "-log", work / "Missing game.log", code=3)
    (work / "blocked").touch()
    run_engine(engine, "-log", work / "blocked" / "log.txt", code=1)

    if game:
        (edition,) = run_engine(engine, "-check", "-data", game)
        assert edition and not edition.startswith(("incomplete:", "no game data"))
        if not edition.startswith("unknown") and engine.suffix.lower() != ".exe":
            # Only the edition hash inputs change. The engine can start from the linked data without the old executable.
            unknown = work / "Unbekannte Ausgabe"
            unknown.mkdir()
            for name in ("fixed.pal", "silver"):
                (unknown / name).symlink_to(game / name, target_is_directory=(name == "silver"))
            (actual,) = run_engine(engine, "-check", "-data", unknown)
            assert actual.startswith("unknown "), actual

        mods = work / "Änderungen"
        (mods / "demo").mkdir(parents=True)
        (mods / "demo" / "mod.ini").write_text("name=Launcher path probe\n", encoding="utf-8")
        (mods / "load_order.txt").write_text("demo\n", encoding="utf-8")
        log = work / "Berichte" / "Spiel.log"
        run_engine(engine, "-data", game, "-ini", work / "Eigene Einstellungen.ini",
                   "-saves", work / "Spielstände", "-mods", mods, "-log", log,
                   "-skipintro", "-headless", "-quit-tick", 60)
        assert "Launcher path probe" in log.read_text(encoding="utf-8", errors="replace")
    assert beside(engine) == before, "the engine changed files beside its executable"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("--data", type=Path)
    parser.add_argument("--work-dir", type=Path, default=ROOT / ".local")
    args = parser.parse_args()
    args.work_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="test-cli-", dir=args.work_dir) as work:
        check_interface(args.engine.resolve(), args.data.resolve() if args.data else None,
                        Path(work).resolve())
    print("Launcher interface passed" if args.data else "Launcher interface passed (2 game-data checks skipped)")


if __name__ == "__main__":
    main()

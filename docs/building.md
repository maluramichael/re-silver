# Building

How to build re-silver, an unofficial fan-made engine for Silver, from source.

Not needed to play. How the code is put together: [architecture.md](architecture.md).

## Windows

Build on Windows 10 or 11 (not on XP itself) with Visual Studio 2022, the v141 toolset and "C++ Windows XP Support for VS 2017 (v141)".

```
uv run --no-project python -I tools/build.py --game "<path to installed Silver>"
```

This builds `silver.exe`, the launcher, the setup and `silver_test.exe` into `.local/bin` and runs the tests against the game data. Without `--game` it takes `game_dir` from `.local/machine.json` (copy `tools/machine.example.json`). No game files are part of this repository.

The tests run through `tools/run_tests.py`: one process per case, eight at a time (fewer on a machine with fewer threads, `--jobs`), the longest first, and `playthrough_seeds` split over seven processes. It writes the same `.local/bin/test-results.json` as a run of `silver_test.exe` without a filter. After a small change, build with `--no-test` and run only the cases it touches: `uv run --no-project python -I tools/run_tests.py items_` (all cases whose name contains `items_`) or `=items_inventory_columns` (exactly that case).

The price: every case starts in a fresh process, so `build.py` no longer notices a case that depends on what an earlier one left behind, or that spoils it for a later one (a cache of the game database, a log or environment variable not restored, a leak across cases). All cases in one process still run in CI (without game data), in `tools/build_setup.py --full` and by hand with `SILVER_BACKGROUND=1 .local/bin/silver_test.exe "<path to installed Silver>"`; do that after a change to shared state.

```
uv run --no-project python -I tools/slice.py --game "<path to installed Silver>"
```

This checks the whole way of a player, hidden and without sound: it builds the setup, installs it into an empty folder under `.local/slice`, starts the game through the installed launcher and lets the autopilot play the first section.

## macOS

```
brew install cmake sdl2
sh tools/build-mac.sh -t
```

See [macos.md](macos.md) (German).

## Linux

```
sh tools/build-linux.sh -t
```

Packages and how to start it: [linux.md](linux.md).

## Checks

| Command | What it does |
|---|---|
| `uv run --no-project python -I tools/check.py` | format, lint of changed files, tests with AddressSanitizer (`sh tools/check.sh` on macOS and Linux) |
| `uv run --no-project python -I tools/sauber.py --gate` | no file gets worse than the code rules allow |
| `uv run --no-project python -I tools/progress.py --run` | full test run, then progress chart and the status block of the README |
| `uv run --no-project --with pillow python -I tools/shots.py` | takes the gallery pictures of the README again (needs a build with tests) |
| `uv run --no-project python -I tools/check_files.py` | no game files or programs in the repository |

GitHub runs the tests without game data on Linux as well, built with clang and `-fsanitize=address,undefined,float-divide-by-zero` (job `sanitizers` in `.github/workflows/platforms.yml`, exceptions for leaks of foreign libraries in `tests/lsan.supp`). `tests/test_broken_files.cpp` damages files with a fixed seed: every reader must end with a message, never with a crash or an allocation of a size it has not checked. With game data it takes the original files too, `SILVER_TEST_BROKEN_ROUNDS=5000 silver_test <game dir> broken_` tries more damage. A new reader belongs in its list `readers()`.

Git hooks run part of this before a push: `git config core.hooksPath "<checkout>/.githooks"`.

## Command line

Never start a built program directly from a script: `tools/hidden.py` starts it without window, focus or sound and with a time limit.

```
uv run --no-project python -I tools/hidden.py --timeout 60 .local/bin/silver.exe -data "<game folder>" -room gno/boilarea -shot E:\room.bmp -shot-at 2 -quit 4
```

To play a build by hand: `uv run --no-project python -I tools/try.py`.

### Interface for launchers

The engine supports the following stable options. Future versions may add to this interface.

| Command or option | Result |
|---|---|
| `-version` | Prints one line, `re-silver <version>`, to stdout and exits. |
| `-check -data <folder>` | Checks the edition and reads the data needed to start. Prints one line with the known edition, `unknown (...)` for usable data from an unrecognised edition, or the first missing or unreadable requirement. |
| `-mods <folder>` | Reads the game's mods and their `load_order.txt` from this folder. The default is the `mods` folder beside the executable. |
| `-log <file>` | Writes the startup and runtime log here and creates missing parent folders. The default is `silver.log` in the [program or user folder](launcher.md#where-it-writes). |

`-version` and `-check` are standalone commands. Both use UTF-8 output and run without a window, dialogs or file writes. On Windows, capture stdout with a pipe or redirect it to a file because the engine uses the Windows GUI subsystem.

Exit codes are **0** for success, **1** for a runtime failure, **2** for an invalid command or option, and **3** for missing game data. For `-check`, a folder with incomplete data also returns **3**. An unknown edition that passes the data check returns **0**.

Pass `-data`, `-ini`, `-saves`, `-mods` and `-log` together to keep player files outside a signed or read-only program folder. Quote paths containing spaces.

Run the interface test with `uv run --no-project python -I tests/test_command_line.py <engine> --data "<game folder>"`. The two checks that need installed game data are skipped when `--data` is omitted.

### Developer views

`-room` shows the decoded room data: Page Up and Down step through all rooms, arrow keys scroll, `-overlay` draws the geometry (Tab cycles it). Other views: `-model chars/david/david.chr -anim chars/anims/run.anm`, `-raw levels/menu.raw`, `-sprite sprites/mouse.spr`. Options: `-scale 2`, `-shot out.bmp -shot-at 1 -quit 2`.

## Folders

| Folder | What is in it |
|---|---|
| `engine/`, `app/` | the engine library and `silver.exe` |
| `launcher/`, `setup/` | launcher and installer |
| `tests/` | all tests, one program |
| `tools/` | scripts |
| `docs/` | documentation, mostly German ([index](README.md)) |
| `progress/` | feature list and recorded results |
| `classes/` | Cheat Engine table and ReClass project with player data found in the memory of the original game |
| `patches/window_mode` | a d3d9 proxy DLL source from 2018 to run the original game in a window |

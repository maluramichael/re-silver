# For coding agents

re-silver is an engine of its own in C++ for Silver (1999). It runs down to Windows XP, reads the data files of the player's own copy and rebuilds the game: no code from the original executable, no hooks, no original DLLs. The long goal is an open Silver engine, as KeeperFX is for Dungeon Keeper. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

## Hard limits

- Everything checked in is public, also the whole history. Never credentials, tokens, machine names, local paths or internal addresses. What is not public goes below `.local/` (gitignored), machine settings into `.local/machine.json` (template `tools/machine.example.json`).
- Never add game files, original programs, DLLs, memory dumps, Ghidra project folders or decompiler output, also not renamed or translated line by line. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write new code in the structure of this engine and name program and address as the source, for example `silver.exe 0x45E400`. Check `git status` before every commit; `tools/check_files.py` checks the types.
- Other people's code is for reading only, copy nothing (silvie is GPL-3.0, silver-sct has no license). Rebuild format knowledge cleanly and name its origin in the code comment or in `docs/`. Run nothing from a clone of someone else's repository (silver-sct contains executables).
- Never download the game or ask for a download. Game data is read only and is not copied; its folder is `game_dir` in `.local/machine.json`.
- Keep proven and guessed apart: proven means checked against real files and written into a test. Say what is a guess, in the comment and in the docs.
- Never start `silver.exe`, the launcher or the setup directly, not even to try something in a terminal: always through `tools/hidden.py`. New windows, messages and dialogs only through `engine/platform/quiet.h` (test `quiet_windows_and_starts`).
- Do not claim a test or a screenshot you did not run. Do not open issues or pull requests your user has not read.

## Build and test

| System | Command |
|---|---|
| Windows | `pwsh -File tools/build.ps1` (CMake, Visual Studio 2022, `-A Win32 -T v141_xp`) builds into `.local/bin/`, then runs the tests against `game_dir` |
| macOS (native, SDL2) | `sh tools/build-mac.sh -t` (clang, `brew install cmake sdl2`) builds into `.local/bin-mac/`, see [docs/macos.md](docs/macos.md) |
| Checks | Windows `pwsh -File tools/check.ps1`, macOS and Linux `sh tools/check.sh`; everywhere `uv run --no-project python -I tools/check_files.py` |
| Setup, as the release builds it | `pwsh -File tools/build-setup.ps1 [-Full]` |

Tests that need game data are skipped without it: report the number of skipped cases. On macOS `fixed.pal` and `silver.exe` of the game have to lie beside its `silver/` folder. More in [docs/building.md](docs/building.md).

See a change without opening a window (needs game data):

```
uv run --no-project python -I tools/hidden.py --timeout 60 .local/bin/silver.exe -data "<game_dir>" -room gno/boilarea -shot picture.bmp -shot-at 2 -quit 4
```

To play a build by hand: `tools/try.ps1`.

## Where things are

| Folder | |
|---|---|
| `engine/` | the library: `core`, `assets`, `gfx`, `platform` and the game |
| `app/`, `launcher/`, `setup/` | `silver.exe`, launcher, installer |
| `tests/` | `silver_test.exe` |
| `docs/` | one line per file in [docs/README.md](docs/README.md); one topic per file, under about 300 lines |
| `classes/`, `patches/window_mode` | older findings on the original: Cheat Engine table, ReClass project, a d3d9 proxy of 2018 |

[docs/architecture.md](docs/architecture.md) has the map of the modules, [docs/xp-build.md](docs/xp-build.md) plan and sources, [docs/formate.md](docs/formate.md) the file formats. What works and what is missing: [docs/progress.md](docs/progress.md).

## Conventions the compiler does not tell you

- Paths are `std::string` in the code page of the process (UTF-8 from Windows 10 1903, `app/utf8.manifest`): never widen them character by character into `std::wstring`, and write `launcher.ini` only after `setup::make_unicode_ini`. Tests `unicode_path_*`, evidence [docs/launcher.md](docs/launcher.md).
- Visible texts of the engine itself only through `engine/ui/own_text.cpp` (German and English, language from `silver/language`). Tests `own_text_*`, evidence [docs/module-oberflaeche.md](docs/module-oberflaeche.md).
- Python only as `uv run --no-project python -I <tool>`.
- Platform code for macOS and Linux only in `*_sdl` and `*_posix` files (thin adapters on `anvil::sdl`). `engine/platform/os.h` passes `windows.h` through on Windows, so the Windows path stays as it is: build on Windows before a change reaches `master`.
- Shared code (log, test framework, scaling, SDL layer) is [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag `vX.Y.Z` in `CMakeLists.txt`, never on its master. Raise it with `uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "pwsh -File tools/build.ps1"` (macOS: `--cmd "sh tools/build-mac.sh -t"`; without `--cmd` only ctest runs and the game has none). Work against a local checkout with `-DFETCHCONTENT_SOURCE_DIR_ANVIL=<path>` (macOS: `ANVIL_DIR=<path>`). Do not change anvil from here, changes belong there.
- Player and contributor documents are English; the module notes in `docs/` are German (real umlauts, no em dashes). Every statement there names its evidence. README, LICENSE, NOTICE and THIRD_PARTY.md are English.
- `docs/progress.*` and the status block of the README are generated by `tools/progress.py`, the gallery by `tools/shots.py`: do not edit them by hand.
- One topic per pull request, no unrelated clean-up. Fill in the template, with screenshots when something can be seen.

## graphify

If `graphify-out/graph.json` exists, answer code questions with `graphify query "<question>"` (`graphify path "<A>" "<B>"`, `graphify explain "<concept>"`) before reading raw files; `graphify-out/GRAPH_REPORT.md` only for a broad review. After changing code run `graphify update .`.

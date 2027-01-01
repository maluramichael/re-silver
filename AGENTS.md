# For coding agents

re-silver is an unofficial fan-made engine for Silver (1999), written from scratch in C++. It runs down to Windows XP, reads the data files of the player's own copy and runs the game mechanics with its own code: no code from the original executable, no hooks, no original DLLs. The long goal is an open Silver engine, as KeeperFX is for Dungeon Keeper. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

## Hard limits

- Never add game files, original programs or decompiler output, also not renamed or translated line by line. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write down in words what it does, and write new code from that, in the structure of this engine. Name program and address as the source, for example `silver.exe 0x45E400`.
- Never download the game or ask for a download. Without game data, work with the tests that need none.
- Do not invent how the original behaves. Look in `docs/`, measure, or ask your user. Mark what is a guess as a guess, in the code comment and in the pull request.
- Do not claim a test, a level or a screenshot you did not run. Say what is untested.
- Do not open issues or pull requests without your user having read them.

## More limits of this project

- Everything checked in is public, also the whole history. Never credentials, tokens, machine names, local paths or internal addresses. What is not public goes below `.local/` (gitignored), machine settings into `.local/machine.json` (template `tools/machine.example.json`).
- Game files also means DLLs, memory dumps and Ghidra project folders. Check `git status` before every commit; `tools/check_files.py` checks the types.
- Other people's code is for reading only, copy nothing (silvie is GPL-3.0, silver-sct has no license). Write format knowledge down cleanly in our own code and name its origin in the code comment or in `docs/`. Run nothing from a clone of someone else's repository (silver-sct contains executables).
- Game data is read only and is not copied; its folder is `game_dir` in `.local/machine.json`.
- Keep proven and guessed apart: proven means checked against real files and written into a test.
- Never start `silver.exe`, the launcher or the setup directly, not even to try something in a terminal: always through `tools/hidden.py`. New windows, messages and dialogs only through `engine/platform/quiet.h` (test `quiet_windows_and_starts`).

## Build and test

| System | Command |
|---|---|
| Windows | `uv run --no-project python -I tools/build.py` (CMake, Visual Studio 2022, `-A Win32 -T v141_xp`) builds into `.local/bin/`, then runs the tests against `game_dir` |
| macOS (native, SDL2) | `sh tools/build-mac.sh -t` (clang, `brew install cmake sdl2`) builds into `.local/bin-mac/`, see [docs/macos.md](docs/macos.md) |
| Linux (native, SDL2) | `sh tools/build-linux.sh -t` (clang or gcc, cmake, `libsdl2-dev`) builds into `.local/bin-linux/`, see [docs/linux.md](docs/linux.md) |
| Checks | Windows `uv run --no-project python -I tools/check.py`, macOS and Linux `sh tools/check.sh`; everywhere `uv run --no-project python -I tools/check_files.py`; after a change in `tools/`: `uv run --no-project --with pillow python -I tools/test_tools.py` |
| Setup, as the release builds it | `uv run --no-project python -I tools/build_setup.py [--full]` |

Tests that need game data are skipped without it: report the number of skipped cases. On macOS and Linux `fixed.pal` and `silver.exe` of the game have to lie beside its `silver/` folder. More in [docs/building.md](docs/building.md).

`uv run --no-project python -I tools/affected.py` lists the cases your change can break, each with its reason, `--run` builds and runs them, the push hook the cheapest 90 s of them (`--explain <case>`, `--full`; how it chooses: the head of [tools/affected.py](tools/affected.py)).

See a change without opening a window (needs game data):

```
uv run --no-project python -I tools/hidden.py --timeout 60 .local/bin/silver.exe -data "<game_dir>" -room gno/boilarea -shot picture.bmp -shot-at 2 -quit 4
```

To play a build by hand: `tools/try.py`.

## Where things are

| Folder | |
|---|---|
| `engine/` | the library: `core`, `assets`, `gfx`, `platform` and the game |
| `app/`, `launcher/`, `setup/` | `silver.exe`, launcher, installer |
| `tests/` | `silver_test.exe` |
| `docs/` | one line per file in [docs/README.md](docs/README.md); one topic per file, under about 300 lines |
| `classes/`, `patches/window_mode` | older findings on the original: Cheat Engine table, ReClass project, a d3d9 proxy of 2018 |

[docs/architecture.md](docs/architecture.md) has the map of the modules, [docs/xp-build.md](docs/xp-build.md) plan and sources, [docs/formate.md](docs/formate.md) the file formats. What works and what is missing: [docs/progress.md](docs/progress.md).

## Code quality

Write simple, direct code that reads from top to bottom, and leave every place you work in a little cleaner than you found it. Read these two before larger work, they hold for all our game engines: [50 C++ mistakes and how to avoid them](https://github.com/maluramichael/anvil/blob/master/docs/cpp-rules.md) and [clean code](https://github.com/maluramichael/anvil/blob/master/docs/clean-code.md) (structure, managers, ECS, call chains, comments). What this file says about this project goes first.

- Search before you write: use or extend the helper that exists. The same logic or value in two places becomes one, when both change for the same reason.
- Do not let huge files and functions grow. Put new code into a file of its own and move out the part you work on, by topic.
- Every resource has one owner that frees it. No `new`, `delete` or `malloc`, a raw pointer never owns, every member has a value where it is declared.
- Game files, saves and network data are untrusted: check sizes, counts, offsets and nesting before you allocate, index or loop. Broken data throws an exception that names the file, it never crashes.
- No chains like `a->b()->c()->d()`: pass in what is needed. Name a class after what it does, not `Manager`, `Helper` or `Util`.
- A variable earns its line when it names something new, is used more than once or is expensive. No leftovers in the diff.
- A comment says only what the code cannot: a trap, a reason, the source of a fact, an oddity of the original. Never what the next line does. Comments get old, so read the code itself, and change or delete the comment together with the code.
- A clean-up changes no behaviour and gets its own commit. Anything larger or elsewhere: tell your user and suggest a pull request of its own.
- Changed a lot? Run the tests of the modules you changed and of those that use them, and compare with the state before. A test that passed before and fails now is yours to fix, not to adapt or skip.
- Everything others see is in English: code, names, comments, commits, branches, issues, pull requests, reviews, messages to other developers and their agents. What you talk about with your own user is up to you.

## Conventions the compiler does not tell you

- Try `uv run --no-project python -I tools/sauber.py` after larger work: it lists long files, duplicates and wrong layers. It is a hint, old findings elsewhere can stay.
- Paths are UTF-8 `std::string` on every Windows, XP too (file functions: `engine/core/file.h` on anvil `re/file.h`): never widen them character by character into `std::wstring` or pass them to an ANSI function or `fopen`, and read and write ini files with `re::IniFile` (anvil `re/ini.h`), not the Windows profile functions. Tests `unicode_path_*`, evidence [docs/launcher.md](docs/launcher.md).
- Visible texts of the engine itself only through `engine/ui/own_text.cpp` (German and English, language from `silver/language`). Tests `own_text_*`, evidence [docs/module-oberflaeche.md](docs/module-oberflaeche.md).
- Python only as `uv run --no-project python -I <tool>`.
- Platform code for macOS and Linux only in `*_sdl` and `*_posix` files (thin adapters on `anvil::sdl`). `engine/platform/os.h` (anvil `re/os.h`) passes `windows.h` through on Windows, so the Windows path stays as it is: build on Windows before a change reaches `master`.
- Shared code (log, test framework, scaling, SDL layer) is [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag `vX.Y.Z` in `CMakeLists.txt`, never on its master. Raise it with `uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "uv run --no-project python -I tools/build.py"` (macOS: `--cmd "sh tools/build-mac.sh -t"`; without `--cmd` only ctest runs and the game has none). Work against a local checkout with `-DFETCHCONTENT_SOURCE_DIR_ANVIL=<path>` (macOS: `ANVIL_DIR=<path>`). Do not change anvil from here, changes belong there.
- Player and contributor documents are English; the module notes in `docs/` are German (real umlauts, no em dashes). Every statement there names its evidence. README, LICENSE, NOTICE and THIRD_PARTY.md are English.
- `docs/progress.*` and the status block of the README are generated by `tools/progress.py`, the gallery by `tools/shots.py`: do not edit them by hand.
- One topic per pull request. Clean-up of the code you touch belongs to it as its own commit, other clean-up does not ([Code quality](#code-quality)). Fill in the template, with screenshots when something can be seen.

## graphify

If `graphify-out/graph.json` exists, answer code questions with `graphify query "<question>"` (`graphify path "<A>" "<B>"`, `graphify explain "<concept>"`) before reading raw files; `graphify-out/GRAPH_REPORT.md` only for a broad review. After changing code run `graphify update .`.

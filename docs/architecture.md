# Architecture

re-silver is an unofficial fan-made engine for Silver (1999). It reads the data files of an installed copy and runs the game with its own code. This page is a map of the source tree. Details and evidence for each subsystem are in the German `docs/module-*.md` files and in the header comments, which are also German. [README.md](README.md) in this folder indexes all docs.

Build constraints (`CMakeLists.txt`): 32-bit, toolset `v141_xp`, C++17, static runtime, `/W4 /WX`, Windows XP as the minimum. `/Zc:threadSafeInit-` is set, so do not rely on thread-safe initialization of local statics.

## Targets

| Directory | Output | Links | Purpose |
|---|---|---|---|
| `engine/` | `silver_engine` (static lib) | `anvil::core`, `anvil::video`, `anvil::lua` (private), gdi32, user32, `anvil::win32` (macOS and Linux: `anvil::sdl`) | Everything reusable |
| `app/` | `silver.exe` | engine | Window loops, drawing the game, developer viewers |
| `launcher/` | `re-silver-launcher.exe` | `anvil::launcher_ui`, engine, `silver_setup_check` (static lib `silver_launcher`) | What the launcher of anvil shows and starts for Silver |
| `setup/` | `re-silver-setup.exe` | `silver_setup_check` only | Per-user installer; embeds `silver.exe` and the launcher, no game files |
| `tests/` | `silver_test.exe` | engine, both helper libs | All tests in one program |
| `tools/` | scripts | | Build, code check, release, progress chart, video conversion, XP test run, speed-mode probe |
| anvil (not in this repo) | `anvil::core`, `anvil::sdl` (macOS, Linux) | | Code shared with our other engines, fetched by CMake (`FetchContent`) from [anvil](https://github.com/maluramichael/anvil) on a fixed tag: log, background mode, `re::Timeline`, screen scaling, test framework with memory limit and leak check, on macOS and Linux the SDL2 window, audio output and key map. Raise the tag with `uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "uv run --no-project python -I tools/build.py"` (macOS: `--cmd "sh tools/build-mac.sh -t"`; the game has no ctest, so `--cmd` is what gates the bump) |

`classes/` and `patches/` are notes and a patch for the original executable. They are not part of the build.

## Layers

```
7  mods       coop
6  game
5  video
4  audio      scene      net
3  platform   gamedata   ui
2  gfx        script     world
1  assets
0  core
```

A module includes only modules in lower rows, and today only these:

| Module | Includes | Responsible for | Start reading at |
|---|---|---|---|
| `core` | nothing | Byte views (`re/bytes.h` of anvil), file I/O, memory mapping, log (forwards to anvil), RNC unpacking, `Vec3` | `bytes.h`, `file.h` |
| `assets` | core | Parsers for the original formats, game directory lookup | `game_data.h`, `room_pak.h`, `script.h` |
| `script` | assets | Interpreter for `.sct` scripts, game variables, the `GameApi` interface | `vm.h`, `game_api.h`, `game_vars.h` |
| `gfx` | core, assets | 32-bit software surface, rasterizer, model drawing, window fitting math | `surface.h`, `model_draw.h`, `viewport.h` |
| `world` | core, assets | Walk mesh, path finding, exits, level table | `navigation.h`, `exits.h` |
| `gamedata` | core, assets, script | Characters, items, spells, animation tables read from data scripts; game formulas | `game_database.h`, `rules.h` |
| `platform` | gfx | Window, input state, Anvil picture output (GDI, Direct3D 9, SDL), background mode | `window.h`, `window_present_win32.cpp` |
| `ui` | core, assets, gfx | Fonts, widgets, HUD, menus, canvas adapter for the internal menu (`menu_canvas.h`), inventory, dialog box, world map, credits screen (its text is read from the installed `silver.exe` at run time) | `ui_assets.h`, `ui_input.h`, `ui_state.h` |
| `audio` | core, assets, platform | Sound files, music and speech, sound categories, sound table; WAV reader, mixer (`re::Mixer`) and output (`re::AudioOutput`) come from anvil | `audio_device.h`, `sound_category.h` |
| `scene` | core, assets, gfx, gamedata, ui | Pre-rendered room plus 3D figures, occlusion, shadows, effects | `room_scene.h` |
| `video` | core, assets, audio | AVI, Theora and Motion JPEG decoding, movie audio and clock; Smacker decoding comes from anvil (`re::SmackerDecoder`) | `smacker_frame.h`, `converted_video.h` |
| `mods` | core, assets, game, script | Mods (`docs/modding.md`): mod folders, `load_order.txt`, `mod.ini` and the file overlay (`mod_set.h`), one Lua machine per mod with the Lua API and events (`mod_scripts.h`, `mod_api.h`), and the glue to a running session (`session_mods.h`). Only here is Lua linked (`anvil::lua`: Lua 5.4 and the manifest reader) | `mod_set.h`, `session_mods.h` |
| `net` | core, platform | TCP messages, UDP, finding games in the local network (Winsock 2 or POSIX sockets) | `tcp.h`, `lan.h` |
| `coop` | core, game, net | Co-op (`docs/coop.md`): messages, host, guest | `host.h`, `guest.h`, `protocol.h` |
| `game` | core, assets, script, world, gamedata, ui, audio, scene, video, gfx, platform (the last two see below) | Game state and simulation, script API, savegames, settings, the internal in-game menu (F10: table in `settings_menu.h`, keys and state in `internal_menu.h`), game sound, input scripts, autopilot, playthrough route driver | `game_session.h`, `command.h`, `sinks.h` |

`mods` sits above `game` because Lua mods read and change the session through its interfaces (`apply_heal`, `apply_damage`, `ItemSystem::give`); `game` never includes it and never calls Lua. The application hooks the two together: `GameView::use_mods` (`app/game_view.cpp`) calls `mods::SessionMods::after_tick` after each logic tick and draws the mods' text overlay. The file overlay itself is a plain map inside `GameData` (`assets`), filled from `mods::ModSet::overlay()` before the first read, so `assets` knows nothing about mods.

The layering is a convention. All of `engine/` is one library with `engine/` as its include root, so the compiler accepts any include. Check new includes against the table. `game` does not include `gfx` or `platform` directly, with two exceptions: `internal_menu.cpp` includes `gfx/surface.h` to pass a `Surface` to `engine/ui`, and `window_input.cpp` includes `platform` as the one place that turns window state into an `InputFrame`. It should stay that way. Its edges to `ui`, `audio`, `scene` and `video` are narrow; do not widen them.

Type names in engine headers must be unique within their namespace. `tools/check_names.py` fails on duplicates; it is the first step of `tools/build.py`, a plain CMake build skips it.

## Program entry and main loops

`WinMain` in `app/main.cpp` picks one mode from the command line:

| Mode | Selected by | Code |
|---|---|---|
| Game with logo, menus, saves | default: any command line without an option of a viewer (`engine/platform/start_mode.h`), or `-shell` | `run_game` in `app/game_shell.cpp` |
| Game directly in a room or savegame (development) | `-game [area/room]`, `-load file.sav` | same `run_game` |
| Watch the automatic playthrough | `-showcase` | `run_showcase` in `app/showcase.cpp` |
| Viewers | `-menu`, `-ui-demo`, `-dialog`, `-font`, `-map`, `-gamedata`, `-room`, `-model`, `-video`, ... | `app/ui_views.cpp`, `app/gamedata_view.cpp`, `app/main.cpp` |

The showcase has its own short loop: the route driver (`engine/game/playthrough.h`, the same one the playthrough test uses) makes the ticks through a `GameView` session and calls back after each one to draw, pace and pump the window. The route files from `tests/playthrough/` are embedded in `silver.exe` as resources.

There is one game loop for playing. The shell is a state machine without a window (`engine/game/shell_flow.h`); `app/game_shell.cpp` feeds it events and executes its requests (play movie, new game, load, quit). While playing it drives a `GameView` (`app/game_view.h`), which owns the `GameSession`, the renderer, HUD, input scheme and game sound. `-game` differs only in starting inside the game without menus or `silver.ini`.

The internal menu (`re/menu.h` from anvil, opened with F10, Esc stays the original game menu) lives next to the loop: while it is open it owns the input, `GameView::update` and the state machine stand still and the tick counter keeps running. It never opens in background mode, with `-autopilot`, `-combat-bot`, `-input` or `-headless`; the one exception is the test-only environment variable `SILVER_MENU_TEST=1`, which lifts the background-mode lock so F10 can be checked in a hidden window (`tests/test_menu_window.cpp`, `tools/menu-smoke.py`). The mouse works on the menu: hit areas come from `Menu::layout` and `re::menu::hit` of the shared menu, the same numbers `draw` paints with. Window input is turned into an `InputFrame` in one place (`engine/game/window_input.h`) so the loop and the window test take the same path. See `docs/module-ablauf.md`.

One iteration of the loop: pump window messages; for each step build an `InputFrame` (window or input script), handle the current state (in `Playing`: `GameView::update(input, ticks)`), execute requests, take captures and snapshots; then draw, apply brightness and present.

### Time

The simulation runs at a fixed `kTicksPerSecond = 30` (`engine/game/game_session.h`). One tick is also one frame of character animation.

* There is one time base: `re::Timeline` in the loop counts ticks at 30 Hz. The wall clock only decides how many ticks are due (at most 10 per frame). UI animation time, double clicks, movie time, input scripts and `-shot-tick` all derive from the counter. It keeps counting while the game logic is paused (menu, movie, world map), so it is not the same number as `GameSession::ticks()`.
* Jumps go through one place, `Timeline::jump`: new game, load, room change, end or skip of a movie. Accumulated time is dropped.
* Animations take their frame from this time. None of them remembers when it was first drawn (`ui::MouseCursor` is covered by `timeline_mouse_cursor`).
* Sound is started by the logic and has no clock of its own. `game::GameAudio` holds effects and speech while the logic is paused and mutes above speed 1.
* State that lives in the renderer (room animations written into the background) is advanced after every tick, whether or not a frame is drawn.

Do not read the system clock in the engine or in `GameView`. The developer viewers are the exception.

### Speed mode

With an input script or any of `-speed`, `-headless`, `-shot-tick`, `-quit-tick`, `-snapshot-tick` the loop uses fixed steps: exactly one tick per step, so the same input gives the same picture at the same tick. `-speed n` runs n steps per drawn frame. `-headless` does not wait, opens no sound and draws only for captures. `tools/probe_speed.py` checks that normal, `-speed 8` and `-headless` runs produce identical bitmaps. A normal start is not affected. Details: `docs/module-ablauf.md`.

### What a tick does

`GameSession::tick` in `engine/game/game_session.cpp`, in order:

1. Return at once without a room, or while a script movie or the end of the game is pending.
2. Apply queued commands.
3. Combat, character command lists, enemy generators, actor movement and animation, magic, dialog.
4. Advance the script time variables and run script 1 of the room.
5. Update room animation flags and the camera, count the tick, tick the item system.
6. Change rooms if a script or an exit asked for it.

Entering a room runs script 2 of the old room, loads the new one (`engine/game/room.h`), creates a fresh `ScriptVm` and runs script 0. Actors that are not heroes are discarded.

## Data flow

### Original files to state to pixels and sound

```
<game>/silver/...  ->  assets (parsers)  ->  gamedata, world, game::Room  ->  GameSession
GameSession  --read by-->  app renderer  ->  scene/ui on a Surface  ->  platform Window
GameSession  --AudioSink-->  game::GameAudio  ->  audio::SoundOutput (AudioDevice, re::Mixer)  ->  DirectSound
```

* `GameData` (`engine/assets/game_data.h`) resolves paths inside the game directory. The game files are only read.
* A room is a `.pak` (RNC packed: background, palette, occlusion, geometry, camera, color cube) plus an `.sct` script. `game::load_room` loads it for the logic. The renderer in `app/game_view.cpp` loads its own copy of the `.pak`, because room animations (Smacker) are written into the background.
* Tables such as weapons or character stats are data scripts. `DataScript` (`engine/gamedata/data_script.h`) runs them in a `ScriptVm` with `NullApi` and reads the tables the script points to.
* `GameSession` has no window and no clock. It reports outward through the interfaces in `engine/game/sinks.h`: `AudioSink`, `MovieSink`, `DialogSink`, plus `CombatSink` and `ItemSink`. The last two take part in the simulation: the session creates a `CombatSystem` if none is passed, and the app passes in the `ItemSystem`.
* The renderer reads the session (actors, scroll position, room animations, magic effects) and draws. The HUD gets a plain `ui::PartyView`.
* The audio device mixes on its own thread. Without a sound card it keeps running silently.

### Input to simulation

```
Window or InputPlayer -> InputFrame -> dialog view, item windows, HUD, MagicInput, InputScheme
                       -> game::Command -> GameSession::submit -> applied in the next tick
```

* `InputScheme` (`engine/game/input.h`) has two implementations, `ClassicInput` (mouse, as in the manual) and `ModernInput` (`engine/game/modern_input.h`, W, A, S, D and the mouse buttons).
* Commands carry targets in room coordinates, not screen pixels (`engine/game/command.h`).
* Not everything is a command yet. Inventory, trading, unlocking, world map travel and click zones call the game systems directly from `app/game_items_ui.cpp` and `app/game_story.cpp`.
* Input scripts have one parser and one time base (`engine/game/input_script.h`). `engine/game/autopilot.h` clicks through dialogs and movies; the story tests and `-autopilot` use the same code.
* `GameSession::state_hash` is used by tests to compare runs.

### Scripts to game systems

```
ScriptVm  ->  call_game_function  ->  GameApi virtual method
                                        GameApiImpl : NullApi : GameApi
```

`GameApi` has one virtual method per script function (0 to 312). `GameApiImpl` (`engine/game/game_api_impl.cpp`, with parts in `story_api.cpp` and `magic_api.cpp`) overrides the implemented ones and acts on the session, `DialogRunner`, `Story`, `MagicSystem`, `Generators` or the `ItemSink`. Calls without an override reach `GameApiImpl::unhandled`, which handles the character command lists (263, 277), then offers the call to `CombatSink::script_call`, then falls back to `NullApi`. `NullApi` counts the call and returns a default. `-game` logs these counters when it ends. The catalogue of functions is `docs/funktionen.tsv`.

## Mods

Details for authors are in `docs/modding.md`. Flow: `run_game` (`app/game_shell.cpp`) loads `mods::ModSet` from `<exe>/mods/load_order.txt` (nothing in original mode), puts `ModSet::overlay()` into `GameData::set_overlay` before any file is read, and gives every new `GameView` the set (`use_mods`). A `GameView` creates a `SessionMods` only if an active mod has a script. Without active mods nothing in the session, the tick loop or the drawing changes, so a run gives the same ticks as before (`playthrough`, seed 1). `-showcase` runs without mods and logs the active ones. The launcher (the Mods page of anvil, `launcher/silver_launcher.cpp`) reads and writes `load_order.txt` with the same `mod_set.h` functions.

## Savegames and settings

Code: `engine/game/savegame.h` and `.cpp`. The format is the project's own, not the original one.

* File: magic `RSAV`, container version (`kSaveVersion`), sections `INFO`, `PREV` (thumbnail), `SESS`, `ITEM`, then a CRC-32. Unknown sections are skipped.
* `SESS` holds the session and has its own version, `kSessionStateVersion`. This is the number to raise when state is added. Item state is inside `SESS` (`ItemSink::save_state`); the `ITEM` section is reserved and empty.
* `SaveAccess` reads private state as a friend. Combat, magic, story, items and generators serialize themselves. The same state goes to the guests of a co-op game (`mirror.h`), so what is not saved is not seen there.
* Loading parses and validates everything and loads the room before it changes the session. A failed load leaves the session as it was.
* `can_save` refuses during a dialog, a script movie, a pending room change or a waiting script.
* `SaveStore`: 20 slots, `<exe>/saves/saveNN.sav`, written to a temporary file first.
* Snapshots (`engine/game/snapshots.h`) are ordinary savegame files written at any tick or at every room change.

Settings are in `<exe>/silver.ini` (`engine/game/settings.h`), shared by the shell and the launcher (`-game` does not read it). The launcher keeps its start options in `<exe>/launcher.ini`, except one-shot switches (capture, input, snapshots, speed, hidden run), which it never stores. Background runs (`-shot`, `-quit`, `-quit-tick`, `-headless`, `-input`, `-background`) leave the ini alone unless `-ini` is given. The log is `<exe>/silver.log`.

## Where do I put X

New `.cpp` and `.h` files are picked up by a glob anywhere under `engine/`, and directly in `app/` and `tests/` (no subfolders). `launcher/` and `setup/` list their files in their `CMakeLists.txt`.

| You want to add | Put it in | Also |
|---|---|---|
| A parser for a game file | `engine/assets` (take a `ByteView`) | State in the header what is proven and what is assumed |
| A value from a data script | `engine/gamedata` | A formula that combines values goes to `rules.h` |
| A script function | Override in `GameApiImpl`; signature is in `script/game_api.h` | Call `handled(n)` |
| A player action | `Command::Kind`, `describe`, `GameSession::apply`, an input scheme | Do not read keys inside the simulation. May a guest of a co-op game do it (`guest_may`)? Then raise `kProtocolVersion` |
| Game state or behaviour | The owning system in `engine/game` | Save and load it, raise `kSessionStateVersion`, gate the read on it; consider `state_hash` |
| A widget or window | `engine/ui`: takes `UiInput`, returns an action, draws on a `Surface` | Connect it to the session in `app/game_*.cpp` |
| Drawing in the room | `engine/scene`; reading it from the session in `app/` | |
| A Win32 call | `engine/core` (files, log), `engine/platform` (window, input), `engine/audio` (sound); not `engine/game` | It must exist on XP SP3 |
| A setting | `engine/game/settings.*` | A control with the ini key as its id in `Launcher::declare` (`launcher/silver_launcher.cpp`) in the same commit |
| A start option | The `parse_options` of the mode in `app/` | Unknown options are errors. Game options need `-shell`, `-game` or `-load` to reach the game parser. Add a row to `kDevSwitches` (`launcher/silver_launcher.cpp`) or an exemption; `launcher_covers_engine` fails otherwise. Mark a one-shot switch with `once` and add it to `launcher_one_shot_switches` |
| A Lua event or function for mods | `kModEvents` (`mods/mod_scripts.h`) and the emit in `mod_scripts.cpp`, or `api_functions()` in `mods/mod_api.cpp`; a row in `docs/modding.md` in the same commit (`mods_interface_*` fails otherwise). Only add, never rename; a break needs a new `kLuaApiVersion` |
| A test | `tests/test_*.cpp`, `SILVER_TEST` or `SILVER_TEST_DATA` | Name the case in `progress/features.txt` if it proves a feature. Cases must be repeatable (the leak build runs each twice) |
| Code our other engines need too | Not here: it belongs in anvil | Add it to anvil, tag it, then `tools/anvil_bump.py` |

## Build and test

`uv run --no-project python -I tools/build.py` builds to `.local/bin` and runs `silver_test.exe` against `game_dir` from `.local/machine.json` (template: `tools/machine.example.json`). `silver_test.exe <game dir> [filter]` runs a subset. Cases that need game data are skipped when `fixed.pal` is missing, which is how the GitHub build runs them. `tools/build_setup.py` builds the installer the same way as `.github/workflows/build.yml`.

### Code check

`uv run --no-project python -I tools/check.py` needs the Clang tools of Visual Studio 2022 and never takes a tool from the PATH. The check builds use Ninja and v143 (`cmake/ReCheck.cmake`, `.local/build-check`), not the XP toolset.

| Step | What |
|---|---|
| `format` | `clang-format` (`.clang-format`) over all own code without changing it, plus the repo gates: `tools/check_family.py`, `tools/anvil_first.py`, unused parameters, and `FetchContent_Declare(anvil ...)` pinning a tag `vX.Y.Z` (never master) |
| `xp` | release build with the XP toolset; skipped while `tools/build.py` has no `compile_release()` |
| `tidy` | `clang-tidy` (`.clang-tidy`) over the `.cpp` files changed against `origin/master`, `--all` for everything |
| `asan` | AddressSanitizer build and the tests; game data only with `--full` |
| `leak` | Debug build, every test case runs twice, memory kept by the second run fails it. Only with `--full` or `--only leak` |

`--only asan` picks single steps. For ASan with game data set `SILVER_TEST_MEM_MB=3072` and add `--full`. `.githooks/pre-push` runs the check after the progress and gallery checks. Until the one-time format commit is listed in `.git-blame-ignore-revs` it skips `format` (every file would fail) and only runs `tidy`, `asan` and the anvil tag check. The GitHub workflow runs `tools/check.py --full`. After the check the hook runs `tools/sauber.py --gate` (clean-code findings per file; `.sauber-basis.json` is the baseline and may only shrink, new files start at zero; `uv run --no-project python -I tools/sauber.py` lists what to fix, `--update` lowers the baseline). A tree that passed is remembered in `.local/check-passed.txt`, so the second push address does not run everything again. anvil (with its Lua) is not in the repo and not linted.

Never commit game files, executables from the original game or memory dumps.

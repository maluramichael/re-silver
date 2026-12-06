# Architecture

re-silver reads the data files of an installed copy of Silver (1999) and runs the game with its own code. This page is a map of the source tree. Details and evidence for each subsystem are in the German `docs/module-*.md` files and in the header comments, which are also German.

Build constraints (`CMakeLists.txt`): 32-bit, toolset `v141_xp`, C++17, static runtime, `/W4 /WX`, Windows XP as the minimum. `/Zc:threadSafeInit-` is set, so do not rely on thread-safe initialization of local statics.

## Targets

| Directory | Output | Links | Purpose |
|---|---|---|---|
| `engine/` | `silver_engine` (static lib) | gdi32, user32, dsound | Everything reusable |
| `app/` | `silver.exe` | engine | Window loops, drawing the game, developer viewers |
| `launcher/` | `re-silver-launcher.exe` | engine, `silver_setup_check`, `silver_launcher_logic` | Settings and start options |
| `setup/` | `re-silver-setup.exe` | `silver_setup_check` only | Per-user installer; embeds `silver.exe` and the launcher, no game files |
| `tests/` | `silver_test.exe` | engine, both helper libs | All tests in one program |
| `tools/` | scripts | | Build, release, progress chart, video conversion, XP test run |

`classes/` and `patches/` are notes and a patch for the original executable. They are not part of the build.

## Layers

```
6  game
5  video
4  audio      scene
3  platform   gamedata   ui
2  gfx        script     world
1  assets
0  core
```

A module includes only modules in lower rows, and today only these:

| Module | Includes | Responsible for | Start reading at |
|---|---|---|---|
| `core` | nothing | Byte views, file I/O, memory mapping, log, RNC unpacking, `Vec3` | `bytes.h`, `file.h` |
| `assets` | core | Parsers for the original formats, game directory lookup | `game_data.h`, `room_pak.h`, `script.h` |
| `script` | assets | Interpreter for `.sct` scripts, game variables, the `GameApi` interface | `vm.h`, `game_api.h`, `game_vars.h` |
| `gfx` | core, assets | 32-bit software surface, rasterizer, model drawing, window fitting math | `surface.h`, `model_draw.h`, `viewport.h` |
| `world` | core, assets | Walk mesh, path finding, exits, level table | `navigation.h`, `exits.h` |
| `gamedata` | core, assets, script | Characters, items, spells, animation tables read from data scripts; game formulas | `game_database.h`, `rules.h` |
| `platform` | gfx | Win32 window, input state, GDI presentation, background mode | `window.h` |
| `ui` | core, assets, gfx | Fonts, widgets, HUD, menus, inventory, dialog box, world map | `ui_assets.h`, `ui_input.h`, `ui_state.h` |
| `audio` | core, assets, platform | WAV decoding, software mixer, DirectSound device, sound table | `audio_device.h`, `mixer.h` |
| `scene` | core, assets, gfx, gamedata, ui | Pre-rendered room plus 3D figures, occlusion, shadows, effects | `room_scene.h` |
| `video` | core, assets, audio | Smacker, AVI and Motion JPEG decoding, movie audio and clock | `smacker.h`, `converted_video.h` |
| `game` | core, assets, script, world, gamedata, ui, audio, scene, video | Game state and simulation, script API, savegames, settings | `game_session.h`, `command.h`, `sinks.h` |

The layering is a convention. All of `engine/` is one library with `engine/` as its include root, so the compiler accepts any include. Check new includes against the table. `game` does not include `gfx` or `platform` directly and should stay that way. Its edges to `ui`, `audio`, `scene` and `video` are narrow; do not widen them.

Type names in engine headers must be unique within their namespace. `tools/check-names.ps1` fails on duplicates; it is the first step of `tools/build.ps1`, a plain CMake build skips it.

## Program entry and main loops

`WinMain` in `app/main.cpp` picks one mode from the command line:

| Mode | Selected by | Code |
|---|---|---|
| Game with logo, menus, saves | no arguments, or only `-data`, `-skipintro`, `-playintro`; or `-shell` | `run_game_shell` in `app/game_shell.cpp` |
| Game directly in a room (development) | `-game [area/room]` | `run_game_app` in `app/game_app.cpp` |
| Viewers | `-menu`, `-ui-demo`, `-dialog`, `-font`, `-map`, `-gamedata`, `-room`, `-model`, `-video`, ... | `app/ui_views.cpp`, `app/gamedata_view.cpp`, `app/main.cpp` |

The shell is a state machine without a window (`engine/game/shell_flow.h`). `app/game_shell.cpp` feeds it events and executes its requests (play movie, new game, load, quit). While playing it drives a `GameView` (`app/game_app.h`), which owns the `GameSession`, the renderer, HUD, input scheme and audio adapter.

One frame of the shell: pump window messages, build an `InputFrame`, handle the current state (in `Playing`: `GameView::update(input, ticks)`), execute requests, draw, apply brightness, present. `-game` has its own loop for the same job, without menus, saves or the brightness setting.

### Tick rate

The simulation runs at a fixed `kTicksPerSecond = 30` (`engine/game/game_session.h`). One tick is also one frame of character animation. The loops derive the number of due ticks from wall time and run at most 10 per rendered frame.

With an input script (`-input`) the running game does exactly one tick per rendered frame, so runs are repeatable. `-game` paces such frames at 30 per second, the shell at 20 per second (`kScriptFps`).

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
GameSession  --AudioSink-->  app DeviceAudio  ->  AudioDevice, Mixer  ->  DirectSound
```

* `GameData` (`engine/assets/game_data.h`) resolves paths inside the game directory. The game files are only read.
* A room is a `.pak` (RNC packed: background, palette, occlusion, geometry, camera, color cube) plus an `.sct` script. `game::load_room` loads it for the logic. The renderer in `app/game_app.cpp` loads its own copy of the `.pak`, because room animations (Smacker) are written into the background.
* Tables such as weapons or character stats are data scripts. `DataScript` (`engine/gamedata/data_script.h`) runs them in a `ScriptVm` with `NullApi` and reads the tables the script points to.
* `GameSession` has no window and no clock. It reports outward through the interfaces in `engine/game/sinks.h`: `AudioSink`, `MovieSink`, `DialogSink`, plus `CombatSink` and `ItemSink`. The last two take part in the simulation: the session creates a `CombatSystem` if none is passed, and the app passes in the `ItemSystem`.
* The renderer reads the session (actors, scroll position, room animations, magic effects) and draws. The HUD gets a plain `ui::PartyView`.
* The audio device mixes on its own thread. Without a sound card it keeps running silently.

### Input to simulation

```
Window or input script -> InputFrame -> dialog view, item windows, HUD, MagicInput, InputScheme
                       -> game::Command -> GameSession::submit -> applied in the next tick
```

* `InputScheme` (`engine/game/input.h`) has two implementations, `ClassicInput` (mouse, as in the manual) and `ModernInput` (keyboard).
* Commands carry targets in room coordinates, not screen pixels (`engine/game/command.h`).
* Not everything is a command yet. Inventory, trading, unlocking, world map travel and click zones call the game systems directly from `app/game_items_ui.cpp` and `app/game_story.cpp`.
* `GameSession::state_hash` is used by tests to compare runs.

### Scripts to game systems

```
ScriptVm  ->  call_game_function  ->  GameApi virtual method
                                        GameApiImpl : NullApi : GameApi
```

`GameApi` has one virtual method per script function (0 to 312). `GameApiImpl` (`engine/game/game_api_impl.cpp`, with parts in `story_api.cpp` and `magic_api.cpp`) overrides the implemented ones and acts on the session, `DialogRunner`, `Story`, `MagicSystem`, `Generators` or the `ItemSink`. Calls without an override reach `GameApiImpl::unhandled`, which handles the character command lists (263, 277), then offers the call to `CombatSink::script_call`, then falls back to `NullApi`. `NullApi` counts the call and returns a default. `-game` logs these counters when it ends. The catalogue of functions is `docs/funktionen.tsv`.

## Savegames and settings

Code: `engine/game/savegame.h` and `.cpp`. The format is the project's own, not the original one.

* File: magic `RSAV`, container version (`kSaveVersion`), sections `INFO`, `PREV` (thumbnail), `SESS`, `ITEM`, then a CRC-32. Unknown sections are skipped.
* `SESS` holds the session and has its own version, `kSessionStateVersion`. This is the number to raise when state is added. Item state is inside `SESS` (`ItemSink::save_state`); the `ITEM` section is reserved and empty.
* `SaveAccess` reads private state as a friend. Combat, magic, story, items and generators serialize themselves.
* Loading parses and validates everything and loads the room before it changes the session. A failed load leaves the session as it was.
* `can_save` refuses during a dialog, a script movie, a pending room change or a waiting script.
* `SaveStore`: 20 slots, `<exe>/saves/saveNN.sav`, written to a temporary file first.

Settings are in `<exe>/silver.ini` (`engine/game/settings.h`), shared by the shell and the launcher (`-game` does not read it). Background runs (`-shot`, `-quit`, `-input`, `-background`) leave the ini alone unless `-ini` is given. The log is `<exe>/silver.log`.

## Where do I put X

New `.cpp` and `.h` files are picked up by a glob anywhere under `engine/`, and directly in `app/` and `tests/` (no subfolders). `launcher/` and `setup/` list their files in their `CMakeLists.txt`.

| You want to add | Put it in | Also |
|---|---|---|
| A parser for a game file | `engine/assets` (take a `ByteView`) | State in the header what is proven and what is assumed |
| A value from a data script | `engine/gamedata` | A formula that combines values goes to `rules.h` |
| A script function | Override in `GameApiImpl`; signature is in `script/game_api.h` | Call `handled(n)` |
| A player action | `Command::Kind`, `describe`, `GameSession::apply`, an input scheme | Do not read keys inside the simulation |
| Game state or behaviour | The owning system in `engine/game` | Save and load it, raise `kSessionStateVersion`, gate the read on it; consider `state_hash` |
| A widget or window | `engine/ui`: takes `UiInput`, returns an action, draws on a `Surface` | Connect it to the session in `app/game_*.cpp` |
| Drawing in the room | `engine/scene`; reading it from the session in `app/` | |
| A Win32 call | `engine/core` (files, log), `engine/platform` (window, input), `engine/audio` (sound); not `engine/game` | It must exist on XP SP3 |
| A setting | `engine/game/settings.*` | A control in `launcher/launcher.cpp` in the same commit |
| A start option | The `parse_options` of the mode in `app/` | Unknown options are errors. Without `-shell`, a new option also has to be known to `shell_requested`, or the viewer parser gets it. `launcher/launcher_logic.cpp` if the launcher offers it |
| A test | `tests/test_*.cpp`, `SILVER_TEST` or `SILVER_TEST_DATA` | Name the case in `progress/features.txt` if it proves a feature |

## Build and test

`pwsh -File tools/build.ps1` builds to `.local/bin` and runs `silver_test.exe` against `game_dir` from `.local/machine.json` (template: `tools/machine.example.json`). `silver_test.exe <game dir> [filter]` runs a subset. Cases that need game data are skipped when `fixed.pal` is missing, which is how the GitHub build runs them. `tools/build-setup.ps1` builds the installer the same way as `.github/workflows/build.yml`.

Never commit game files, executables from the original game or memory dumps.

# Modding re-silver

Engine version: 0.8
Lua API version: 1

This page is the contract between re-silver and mod authors: what a mod may rely on. The test `mods_interface_*` (`tests/test_mods_interface.cpp`) checks the names on this page against the source: events, Lua functions, `mod.ini` keys, the `load_order.txt` syntax and the two version numbers above. Things only get added. A change that breaks a mod needs a new Lua API version, a transition period and a note in the release notes.

A mod can do two things: replace game files (data mods) and run Lua code that reacts to the game (logic mods). Both come in one folder, and the launcher manages them on its **Mods** page. Mods never change anything in the folder of the original game: the engine only reads the Silver folder, and a mod's files are looked up before the game's files.

## Where mods live

```
<install folder>/
  re-silver.exe
  re-silver-launcher.exe
  mods/
    load_order.txt
    my-mod/
      mod.ini
      main.lua
      silver/levels/...       files that replace game files
      fixed.pal               replaces fixed.pal of the game folder
```

`mods/` sits next to `re-silver.exe`, not inside the Silver folder. The setup never creates or deletes anything in it, and uninstalling leaves it alone (`docs/installer.md`).

## load_order.txt

`mods/load_order.txt` lists the mods to load, one folder name per line:

```
# re-silver load order (comment lines like this are ignored)
bigger-hearts
# old-experiment
room-hint
```

- The **top line wins**: if two mods supply the same file, the mod higher up is used.
- `# <folder>` is a mod that is switched off. The launcher writes it that way.
- Only folder names directly under `mods/` count (no paths, no `..`). Blank lines, repeated lines and names of folders that do not exist are ignored.
- No file, no active line, a missing `mods/` folder: the game runs without mods. A new folder in `mods/` does nothing until it is ticked in the launcher or added to the file.
- **Original mode** (`original_mode=ja` in `silver.ini`, the launcher's *Original mode* tick) loads nothing: no files and no Lua. The choice is made when the game starts.

## mod.ini

Every mod folder may have a `mod.ini` that describes it:

```ini
[mod]
name = Room hint
version = 1.0
author = re-silver
description = One sentence for the list in the launcher
min_engine = 0.8
script = main.lua
api = 1
```

Keys are not case sensitive; sections and comment lines (`;` or `#`) are skipped, the first line of a key counts, unknown keys are ignored. Without `name` the folder name is shown.

| Key | Meaning |
|---|---|
| `name` | Shown in the launcher and in `silver.log` |
| `version` | Free text for the mod's own version |
| `author` | Free text |
| `description` | One sentence for the launcher |
| `min_engine` | Smallest engine version the mod works with (compared as numbers with dots: `0.8` is lower than `0.10`). A newer value than this engine's: the whole mod is skipped |
| `script` | Lua file in the mod folder (`main.lua`), a relative path without `..`. Without it the mod is a pure data mod |
| `api` | Lua API version the script was written for, required with `script`. Newer than this engine's: the whole mod is skipped. Older loads, because the API only grows |

The launcher shows skipped mods in red with the reason (for example `needs Lua API 2 (this is 1)`). A `script` without `api`, with an unsafe path or whose file is missing does not stop the data files, only the script, and the log says why.

## Data mods: replacing game files

A file in the mod folder under the same relative path as in the game folder replaces that file. The game folder looks like this (GOG version 1.23):

```
<Silver folder>/fixed.pal
<Silver folder>/options.pal
<Silver folder>/silver/levels/gno/boilarea/boilarea.pak
<Silver folder>/silver/chars/...  sprites/...  sound/...  intro/...
```

So `my-mod/silver/levels/gno/boilarea/boilarea.pak` replaces that room archive and `my-mod/fixed.pal` replaces the palette. Everything the engine reads through its game data lookup can be replaced: texts, tables, scripts, sprites, models, sounds and room archives. Rules:

- **Same path, same format.** The engine does not convert. A replacement must be in the format of the original file.
- Only files under `silver/` and the two palettes at the top of the mod folder count; `mod.ini`, `main.lua`, readmes and other files are ignored by the overlay.
- Names are not case sensitive (`Silver/Levels/...` works). Use forward slashes in documents; the engine reads both.
- A file the game does not have is added (the engine finds it when it asks for that path). Listings of directories (`find` by extension, the list of rooms) come from the game folder only, so a mod cannot add new rooms to those lists, it replaces files of existing ones.
- Two active mods supplying the same file are a **conflict**. The upper mod wins; `silver.log` lists each conflict (`Mod conflict: <file>: "A" wins over "B"`) and the launcher shows them before you start.
- The overlay is read-only: the engine and mods never write into the Silver folder.

## Lua mods

A mod with `script` and `api` gets its own Lua 5.4 machine. The script runs once when the mod is loaded (it registers its handlers) and then only when an event arrives.

```lua
engine.register_handler("on_room_enter", function(room)
  engine.log("entered " .. room)
end)
```

**What a script can use.** The Lua standard libraries base (without `dofile`, `loadfile`, `warn`), `coroutine`, `table`, `string` (without `dump`), `math` (without `random` and `randomseed`) and `utf8`. There is no `io`, `os` (so no clock), `debug`, `package` or `require`. `load` takes text only. `setmetatable` refuses `__gc`. The script is one file; it cannot read other files.

**Limits.** Each call (loading the script, each event) may run 2 million Lua instructions and the machine may use 48 MB. Exceeding a limit, or any uncaught error, stops that mod: `silver.log` gets one line (`Mod script: <name> stopped (...)`), the other mods and the game keep running. A handler that catches its own errors with `pcall` is still stopped if it broke a limit. Pattern matching and `table.sort` run in C without the instruction counter.

**Deterministic.** Events come after a logic tick (30 per second), never from the wall clock, so a run with the same input gives the same events. `engine.random` is a per-mod sequence seeded from the session seed and does not touch the game's own random numbers. Do not let behaviour depend on the order of `pairs()` over tables or functions used as keys, or on `tostring(table)`; those follow memory addresses.

**Order.** Mods run in reverse load order for every event: the bottom mod first, the top mod last, so the mod that wins for files also has the last word in events.

**State is not saved.** A mod's Lua variables live only while the game runs. After loading a savegame or starting a new game the mod starts fresh (`on_game_start`). The global script variables (`game.var`, `game.set_var`) are stored in savegames, but the game's own room scripts use them too (docs/module-script.md lists what is known), so a mod that writes to them changes the game's behaviour on purpose or by accident.

**Original mode.** No script runs in original mode.

## Events

Register with `engine.register_handler(name, function)`. Other names are an error that stops the mod (so typos show up). Up to 64 handlers per event and mod.

| Event | Arguments | When |
|---|---|---|
| `on_game_start` | none | A session begins: new game, loaded savegame, start in a room. Followed by `on_room_enter` for the room you are in |
| `on_room_enter` | `room` (`"gno/boilarea"`) | The party arrived in a room (every arrival, also back into the same room) |
| `on_tick` | `tick` | After every logic tick, 30 per second. `tick` counts ticks of the session |
| `on_enemy_killed` | `id` (the enemy's id, for example `"fsgrunt"`) | An enemy died |
| `on_hero_hit` | `id`, `damage` | A hero lost hit points to a hit (`damage` is what was taken off) |
| `on_hero_died` | `id` | A hero went down: killed, or knocked unconscious by a lethal hit (with no enemy in the room a hero just keeps 1 hit point and this does not fire) |
| `on_key` | `name` (`"F4"`) | A key the game does not use was pressed, see Keys |

Events are sent after a tick, never in the middle of a fight or a script, so a handler may change the game state without disturbing the tick that just ran. Hits and kills are reported for the tick they happened in; damage a mod causes itself arrives as an event on the next tick.

## Lua API

Only simple values cross the border (numbers, strings, booleans, `nil`), never addresses. Hero numbers count from 1 in party order. Everything that changes the game goes through the game's own systems (healing and damage through the combat system, gold through the item system), not around the savegame.

| Function | Result |
|---|---|
| `game.tick()` | Ticks since the session began |
| `game.room()` | Name of the current room, `"gno/boilarea"` |
| `game.var(n)` | Global script variable `n` (0 to 101), 0 outside |
| `game.set_var(n, value)` | Sets a global script variable and returns `true`; `false` for variables the engine manages itself (0, 1, 18, 31, 32, 37, 68, 81, 91) or numbers outside 0 to 101 |
| `game.gold()` | Gold of the party |
| `game.add_gold(n)` | Adds (or, negative, removes) gold, never below 0, returns the new amount |
| `hero.count()` | Number of heroes in the party |
| `hero.id(i)` | Id of hero `i` (`"hdavid"`) or `nil` |
| `hero.hp(i)` | Hit points of hero `i` or `nil` |
| `hero.max_hp(i)` | Maximum hit points of hero `i` or `nil` |
| `hero.heal(i, n)` | Heals hero `i` by up to `n`, returns the points healed (0 for a hero that is down) |
| `hero.hurt(i, n)` | Damages hero `i` by `n` like a script trap, returns the points taken off. May kill the hero |
| `ui.text(x, y, text)` | Shows `text` at `x`, `y` (a 640 x 480 picture, top left corner of the text) |

A wrong argument (a string where a number is needed) is an error and stops the mod.

### The text overlay

`ui.text` collects texts that the game draws with its own font over the scene and the heads-up display (the portraits sit in the top left corner), below the inventory, menus and dialog windows. The texts last **until the next tick** and are cleared before that tick's events run, so a text that should stay is drawn again on every `on_tick`. Up to 32 texts of 200 bytes each; the text is UTF-8 and converted to the game's font (Windows-1252: Latin-1 letters work, other characters show as `?`).

## Keys

`on_key` is sent for keys the game itself does not use: `F4`, `F9`, `F11`, `F12`, `Insert`, `Home`, `End`, `Pause`. The key chosen for the internal menu (`menu_key` in `silver.ini`, default `F10`) never goes to mods. The event comes before the first tick of the frame the key was pressed in.

## Host functions (always there)

| Function | Meaning |
|---|---|
| `engine.register_handler(name, fn)` | Register a handler for an event |
| `engine.random([m [, n]])` | Like `math.random`, but the mod's own deterministic sequence |
| `engine.log(...)` | Like `print`: one line in `silver.log` (`Mod <name>: ...`), at most 100 lines per call |
| `engine.api` | The Lua API version of this engine, a string |

## Managing mods

- **Launcher, Mods page:** lists every folder in `mods/` with a tick box. The arrows change the order (top wins), the text shows version, author, description, conflicts and skipped reasons. *Save* or *Play* writes `mods/load_order.txt`. In original mode the list is grey.
- By hand: put the folder name into `mods/load_order.txt`.
- `silver.log` names the mods a run used (`Mods: 2 mods: 14 files, 1 conflict` and one line per mod), also for recordings (`-input`). The showcase (`-showcase`) always runs the game without mods and logs which ones would be active.

## Example

`docs/examples/room-hint/` is a complete Lua mod: it shows the name of a room for three seconds after you enter it, heals the party a little after each victory and has F4 switch the hint off and on. The test `mods_interface_example_mod_runs` loads and drives it, so it stays working. Copy the folder into `mods/` and tick it in the launcher.

![The room hint example mod in gno/boilarea](images/mods-room-hint.png)

```lua
engine.register_handler("on_room_enter", function(room)
  hint = "Entering " .. room
  hint_until = game.tick() + 90
end)

engine.register_handler("on_tick", function(tick)
  if tick < hint_until then ui.text(70, 10, hint) end
end)

engine.register_handler("on_enemy_killed", function(id)
  for i = 1, hero.count() do hero.heal(i, 5) end
end)
```

## What is checked and what is not

Checked by tests (`silver_test.exe <game folder> mods_`): the overlay and its order, `#` as off, conflicts, original mode, `mod.ini` handling, the sandbox, errors that stop only one mod, the instruction limit, the order of events, random numbers, the text overlay, keys, the events from a running session (kills, hits, deaths, room changes, healing, gold), that a mod that only reads leaves a 300-tick run identical to one without mods, and this page against the source.

Not checked: running on Windows XP (no XP machine was available), and mods that replace large files in formats the engine has not documented (`docs/formate.md`).

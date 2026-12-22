# RE-SILVER

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-silver)
[![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-silver)
[![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-silver)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
<!-- links:end -->

A from-scratch engine for Silver, the action RPG by Spiral House (Infogrames, 1999), written in C++ for Windows XP. It reads the original game data and reimplements the game. It contains no code from the original executable, uses no hooks and loads none of the original DLLs.

This started in 2018 as a reverse engineering notebook with the goal of an open Silver engine, [like Tomasz Lis did with Dungeon Keeper](http://keeper.lubiki.pl/html/dk_keeperfx.php). The engine is that goal.

## Status

<!-- status:start -->
**Features: 96 of 96 (100 %).** Formats 13/13, Scripts 8/8, Rooms 9/9, Figures 6/6, Combat 15/15, Magic 9/9, Items 7/7, Dialogue 6/6, Interface 6/6, Flow 8/8, Audio 1/1, Video 1/1, Display 4/4, Extras 3/3. As of 2026-12-09 23:40, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

All file formats of the game are read, the room scripts run, and the game is playable from the company logo through the prologue into the story: rooms, party, dialogs, items, magic, combat, saving and loading, movies and the ending. An automated test run plays the main story with the German GOG release 1.23 from a new game to the end of the game, using only player commands at engine level: no room jumps, no flags set, no items handed out, and clicks only on what is on screen. Melee damage follows the original executable, and from the library of Gno on the run needs one aid, as is fair in an RPG: when a hero, or the grandfather fighting beside David, drops below a third of their health with nothing to eat, it heals them and counts it. All of the random seeds 1 to 60 (`-autopilot-seed`, default 1) reach the credits, using 20 to 65 such heals each (30 on average). Silver has no experience points, so there is no grinding either: the run dodges swings it can see and eats what it finds ([docs/durchspielen.md](docs/durchspielen.md), German). Nobody has played it through by hand yet, and combat and some script functions still differ from the original. The numbers above are measured from the test suite, not estimated; the list of game features is `progress/features.txt`. Plan and milestones: [docs/xp-build.md](docs/xp-build.md) (German). File formats with what is verified and what is still a guess: [docs/formate.md](docs/formate.md) (German). How the code is organised: [docs/architecture.md](docs/architecture.md). Index of all docs: [docs/README.md](docs/README.md) (German).

## Screenshots

All images are rendered by this engine from the original game files.

| | |
|---|---|
| ![Silver's throne room](docs/images/play-throne-silver.png) | ![Winter palace](docs/images/play-winter-palace.png) |
| From the automated playthrough: Silver's throne room | The winter palace above the clouds |
| ![Atro](docs/images/play-atro.png) | ![Deadgate](docs/images/play-deadgate.png) |
| Atro, where the orb of light waits | Deadgate, after picking up a story item |
| ![Prologue](docs/images/prologue-docks.png) | ![Combat](docs/images/combat-grunts.png) |
| A new game opens with the prologue at the docks, run by the room script | Melee combat with health bars over the fighters |
| ![Combat in the swamp](docs/images/combat-swamp.png) | ![Choosing companions](docs/images/story-companions.png) |
| A fight in the swamp with the modern control scheme | Choosing companions in a camp, a dialog from the story scripts |
| ![New game](docs/images/game-new-game.png) | ![Party](docs/images/game-party.png) |
| After the prologue the game continues at David's house, click to walk | The party follows David; companions selectable with 1 to 3 |
| ![Villager](docs/images/game-npc.png) | ![Intro movie](docs/images/intro-movie.png) |
| The mayor, placed by the room script | The intro movie: converted once from Indeo 3 with the user's own ffmpeg, played by the engine's own JPEG decoder |
| ![All items](docs/images/items-table.png) | ![Save menu](docs/images/save-menu.png) |
| All 122 items with icons and German names, read from the game's own data scripts | Save page with 20 slots and preview images; loading restores the game state exactly |
| ![Dialog in the game](docs/images/game-dialog-janitor.png) | ![Yes/no question](docs/images/game-dialog-question.png) |
| The janitor dialog, started by the room script, with the spoken line from the game files | A yes/no question in a dialog; the answer goes back to the room script |
| ![Fire ring](docs/images/magic-fire-ring.png) | ![Inventory](docs/images/inventory.png) |
| Area spell of the fire orb, flames occluded by the pillars | Inventory with real items, hero values from the character scripts |
| ![Rain and lightning](docs/images/rain-and-lightning.png) | ![Broadsword](docs/images/broadsword.png) |
| Rain and a lightning flash started by the room script | An equipped broadsword in David's hand |
| ![Title screen](docs/images/title-screen.png) | ![Room in the Gnome caves](docs/images/room-gno-boilarea.png) |
| Title screen (`levels/menu.raw`) | Pre-rendered room background, decoded from its RNC-packed room archive |
| ![Room in the chains area](docs/images/room-chains-wozroom.png) | ![Room geometry overlay](docs/images/room-data-overlay-gno-boilarea.png) |
| A larger room, scrolled | Room geometry (yellow), floors (green) and occlusion layers projected with the room's camera |
| ![Overlay with rolled camera](docs/images/room-data-overlay-deadgate-telecave.png) | ![David running](docs/images/david-running.png) |
| Same overlay in a room shot from straight above | David, textured on his skeleton, mid-run (`chars/anims/run.anm`) |
| ![Demon walking](docs/images/demon-walking.png) | ![Spell effect sprites](docs/images/sprites-spell-effects.png) |
| A demon with its walk animation | Spell effect sprite sheet (`sprites/direct.spr`) |
| ![Main menu](docs/images/main-menu.png) | ![Dialog](docs/images/dialog.png) |
| Main menu with the original font and German texts from `global.eng` | Dialog line in a room, speaker colour and umlauts from the dialog file |
| ![David in a room](docs/images/david-in-room.png) | ![David in the throne room](docs/images/david-throne-room.png) |
| David placed in a room through the room's own camera, with shadow and sword | Same in the palace throne room |
| ![Occlusion](docs/images/occlusion.png) | ![Pie menu](docs/images/pie-menu.png) |
| Occlusion from the room data: behind a table and behind flowers | The pie menu (inventory, spells, ranged combat) and party portraits |
| ![World map](docs/images/world-map.png) | ![Cutscene](docs/images/cutscene-boat.png) |
| World map with the places from `map.sct` | Smacker cutscene, own decoder |
| ![Outro](docs/images/cutscene-outro.png) | ![Walk path](docs/images/navigation-path.png) |
| Frame from the outro cutscene | Walkable floors (green), exits (purple) and a planned path (yellow) |
| ![Path over stairs](docs/images/navigation-stairs.png) | ![Internal menu](docs/images/internal-menu.png) |
| Path finding across stairs between floor levels | The internal menu on F10 (key configurable, keyboard or mouse), with the settings of the game in the game's own font; Esc stays the original game menu |

## Install and play

1. Install your own copy of Silver. The German GOG release 1.23 is the one that is tested. The automated test run also finishes the English and Russian GOG releases (one seed each, 2026-12-20); nobody has played them by hand, and texts that re-silver adds itself (the key bindings page, extra option rows, save and load messages) follow the language of your release: German for the German one, English for all others.
2. Download `re-silver-setup.exe` from the [releases](https://github.com/maluramichael/re-silver/releases) and run it. It finds a GOG installation on its own, checks the version, installs for your user only (no admin rights) and adds a Start menu entry and, unless you untick it, a desktop shortcut. Silver itself is not changed.
   The install folder can be changed in the setup (or with `/S /game <folder> /dir <folder>` for a silent install).
3. Start re-silver from the Start menu. The launcher opens: press Play, and the game starts at its main menu.

No installer wanted (launchers, Steam Deck, a USB stick)? Download `re-silver-<version>-portable.zip` from the releases instead, extract it anywhere you can write to and start `re-silver-launcher.exe`. It needs the same installed copy of Silver, writes nothing outside its folder and leaves the registry and Start menu alone.

Details in [docs/installer.md](docs/installer.md) and [docs/launcher.md](docs/launcher.md) (German).

Bugs, questions, ideas: come to the [Discord](https://malura.de/go/discord?ref=re-silver).

## What re-silver adds

- A launcher with every setting: window mode, scaling, borders, modern or classic controls, sound, skipping the intro movies, developer switches.
- Alt+Enter, integer or smooth scaling and black borders at any resolution.
- A free output resolution: pick a screen mode or type your own (window size and exclusive fullscreen mode).
- Widescreen (16:9 or 16:10, launcher Graphics tab): wide rooms show more of the scene instead of scrolling. Original mode stays 4:3.
- Sharp figures (off, automatic, 2x to 4x): characters, shadows and selection rings are drawn at the output resolution instead of being enlarged, up to 4K.
- A blue ring marks the spot you clicked while your hero walks there.
- 20 save slots with preview images.
- Mods: replace game files and run Lua scripts that react to the game, managed in the launcher's Mods tab. Off in original mode. See [docs/modding.md](docs/modding.md).

| | |
|---|---|
| ![Launcher](docs/images/launcher-spiel.png) | ![Launcher graphics](docs/images/launcher-grafik.png) |
| Launcher, game settings | Launcher, graphics settings |
| ![Widescreen camp](docs/images/widescreen-camp.png) | ![Walk target ring](docs/images/walk-target-ring.png) |
| 16:9: the camp shows more of the scene | The blue ring at the click target |
| ![Launcher mods](docs/images/launcher-mods.png) | ![Sharp figures](docs/images/sharp-figures.png) |
| Launcher, Mods tab: tick boxes, order, conflicts, a mod that needs a newer Lua API in red | Sharp figures: enlarged 1x (left) against drawn at 3x (right) |
| ![A Lua mod in the game](docs/images/mods-room-hint.png) | |
| The example mod `docs/examples/room-hint`: its text on top of the game, drawn with the game's font | |

<img src="docs/images/icon.png" width="64" align="left" alt="re-silver icon">

re-silver has its own icon with a red "re" badge, on the exe, the window, the taskbar and the shortcuts, so it is not mistaken for the original game. It is drawn by [tools/make-icon.ps1](tools/make-icon.ps1) and uses nothing from Silver.
<br clear="left">

| | |
|---|---|
| ![Setup](docs/images/setup.png) | ![Setup with an unknown version](docs/images/setup-unknown-version.png) |
| The setup found a GOG installation of Silver | An unknown version: the setup shows the hashes to report and asks before installing |

## Requirements to play

- Windows XP SP3 (32-bit) or newer.
- Your own installed copy of Silver (tested with the German GOG release 1.23).

## Movies

Silver's four AVI movies (`silver\intro\intro.avi`, `info.avi`, `out2.avi`, `outcomp.avi`) use Intel Indeo Video 3.2, which re-silver does not decode. Without conversion they play as sound with a progress bar. To get the picture, convert them once with your own [ffmpeg](https://ffmpeg.org). Run this in the `silver\intro` folder of the game (Command Prompt); your original files stay untouched:

```
mkdir re-silver
for %f in (intro info out2 outcomp) do ffmpeg -i %f.avi -map 0:v:0 -map 0:a:0 -c:v mjpeg -pix_fmt yuvj420p -q:v 3 -c:a copy -fps_mode cfr -f avi re-silver\%f.avi
```

From a source checkout, `pwsh -File tools/convert-videos.ps1 -Game "<your Silver folder>"` does the same and checks every result. The other cutscenes (`.smk`) need no conversion.

With the Russian release ffmpeg prints two lines while converting `intro.avi` (`Mode 0: RLE code F9 is not allowed at the current line` and `Error submitting packet to decoder`). That is expected: one picture of the original file is broken, the copy shows the picture before it instead and is complete.

No compiler is needed: use the setup from the releases page. Every build checks the setup for x86, subsystem and OS version 5.1 and imports that exist on Windows XP SP3 ([tools/xp_check.py](tools/xp_check.py)). That is a static check, the current build has not been run on XP hardware yet.

## Building

Building is done on Windows 10 or 11, it does not work on Windows XP itself. Requires Visual Studio 2022 with the v141 toolset and "C++ Windows XP Support for VS 2017 (v141)".

```
pwsh -File tools/build.ps1 -Game "<path to installed Silver>"
```

This builds `silver.exe` and `silver_test.exe` into `.local/bin` and runs the tests against the game data. You need your own copy of Silver (the GOG release works); no game files are part of this repository.

```
uv run --no-project python -I tools/slice.py --game "<path to installed Silver>"
```

This checks the whole way of a player, hidden and without sound: it builds the setup, installs it into an empty folder under `.local/slice`, starts the game through the installed launcher and lets the autopilot play the first section.

```
silver.exe -data "<path to Silver>" -room gno/boilarea
```

Page Up/Down steps through all rooms, arrow keys scroll, `-overlay` shows the decoded room data (Tab cycles it). Other views: `-model chars/david/david.chr -anim chars/anims/run.anm`, `-raw levels/menu.raw`, `-sprite sprites/mouse.spr`. Options: `-scale 2`, `-shot out.bmp -shot-at 1 -quit 2`.

## Older material

- `classes/`: Cheat Engine table and ReClass project with player data found in memory of the original game.
- `patches/window_mode`: a d3d9 proxy DLL from 2018 to run the original game in a window.

## Sources

Format knowledge comes from the projects listed in [THIRD_PARTY.md](THIRD_PARTY.md). They were read, not copied.

## License

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Please credit Michael Malura ([malura.de](https://malura.de)) when you use this code. Silver is a trademark of its owners; this project is not affiliated with them.

## More reverse engineering projects

| Project | Game | What it is |
|---|---|---|
| [re-evermore](https://github.com/maluramichael/re-evermore) | Secret of Evermore (SNES, 1995) | A new C++ engine that converts your own ROM once and then runs on its own data. |
| [secret-of-evermore-re](https://github.com/maluramichael/secret-of-evermore-re) | Secret of Evermore (SNES, 1995) | Reverse-engineering notes, labels and ROM extraction tools. |
| [re-sacredgold](https://github.com/maluramichael/re-sacredgold) | Sacred Gold (2004) | A from-scratch C++ engine that reads the original game data. |
| [re-gruntz](https://github.com/maluramichael/re-gruntz) | Gruntz (1999) | A from-scratch C++ engine that reads the original game data. |
| [re-nfsu](https://github.com/maluramichael/re-nfsu) | Need for Speed Underground (2003) | A from-scratch C++ engine that reads the original game data. |
| [re-stta](https://github.com/maluramichael/re-stta) | Starship Troopers: Terran Ascendancy (2000) | The game rebuilt function by function into a native executable. |
| [stta-community-patch](https://github.com/maluramichael/stta-community-patch) | Starship Troopers: Terran Ascendancy (2000) | Unofficial patch that restores missing menu texts and fixes the mouse and the startup crash. |
| [azeroth-survivors-re](https://github.com/maluramichael/azeroth-survivors-re) | World of Warcraft 1.12.1 | A survivors roguelite running on a from-scratch WoW 1.12.1 client engine (Rust + Bevy). |
| [dll-proxy-generator](https://github.com/maluramichael/dll-proxy-generator) | Any Windows game | A tool that creates a proxy DLL sitting between a game and the original DLL. |

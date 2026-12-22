# RE-SILVER

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-silver)
[![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-silver)
[![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-silver)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
<!-- links:end -->

A from-scratch engine for Silver, the action RPG by Spiral House (Infogrames, 1999), written in C++. It reads the data of your own copy and runs on Windows XP SP3 and newer. It contains no code from the original executable, uses no hooks and loads none of the original DLLs.

**[Download the latest release](https://github.com/maluramichael/re-silver/releases/latest)** (setup or portable ZIP), or read on.

## What you get

- **The whole game, from the company logo to the credits.** Rooms, party, dialogue, ring menu, magic, combat, merchants, saving and loading, movies and the ending. An automated run finishes the main story with the German, English and Russian GOG releases 1.23.
- **A sharp picture on a modern screen.** Widescreen (16:9 or 16:10) shows more of wide rooms, figures and shadows are drawn at up to 4x the original resolution, integer or smooth scaling, any window or screen size, Alt+Enter, optional Direct3D 9 output.
- **Comfort the original does not have.** 20 save slots with preview pictures, a marker where you clicked, modern or classic controls, a settings menu on F10, intro movies skipped by default.
- **A launcher and a setup without admin rights.** The setup finds a GOG installation on its own. Silver itself is only read, never changed. There is a portable ZIP as well.
- **Mods.** Replace game files and run Lua scripts that react to the game, managed in the launcher. See [docs/modding.md](docs/modding.md).

## Screenshots

Every picture is taken with [tools/shots.ps1](tools/shots.ps1) from the current `master`; the game pictures are rendered by this engine from the original game files. That is a bit ahead of release 0.13.3: the rebuilt ring menu, melee damage and knockouts as in the original, food dropped by enemies and the optional unlimited party are not in a release yet.

<!-- gallery:start -->
| | |
|---|---|
| ![The ring menu, rebuilt after the original: inventory, magic and weapons](docs/images/ring-menu.jpg)<br>The ring menu, rebuilt after the original: inventory, magic and weapons | ![The prologue: voiced dialogue with portrait and subtitles](docs/images/dialogue.jpg)<br>The prologue: voiced dialogue with portrait and subtitles |
| ![Area spell of the fire orb in Silver's throne room](docs/images/fire-ring.jpg)<br>Area spell of the fire orb in Silver's throne room | ![Three heroes fighting in the rebel camp](docs/images/camp-fight.jpg)<br>Three heroes fighting in the rebel camp |
| ![A tomb in the winter palace](docs/images/winter-tomb.jpg)<br>A tomb in the winter palace | ![The great hall in the chains area](docs/images/chains.jpg)<br>The great hall in the chains area |
| ![Atro, where the orb of light waits](docs/images/atro.jpg)<br>Atro, where the orb of light waits | ![Deadgate](docs/images/deadgate.jpg)<br>Deadgate |
| ![The world map](docs/images/world-map.jpg)<br>The world map | ![The launcher, graphics settings](docs/images/launcher.jpg)<br>The launcher, graphics settings |
<!-- gallery:end -->

## Install and play

1. Install your own copy of Silver. The German GOG release 1.23 is the one that is tested most. The English and Russian GOG releases finish the automated run too (one seed each, 2026-12-20), but nobody has played them by hand. Texts that re-silver adds itself are German for the German release and English for all others.
2. Download `re-silver-setup.exe` from the [releases](https://github.com/maluramichael/re-silver/releases) and run it. It finds a GOG installation, checks the version, installs for your user only and adds a Start menu entry and, unless you untick it, a desktop shortcut. The install folder can be changed (silent install: `/S /game <folder> /dir <folder>`).
3. Start re-silver from the Start menu and press Play in the launcher: the game starts at its main menu.

No installer wanted? Download `re-silver-<version>-portable.zip`, extract it anywhere you can write to and start `re-silver-launcher.exe`. It needs the same installed copy of Silver, writes nothing outside its folder and leaves the registry and Start menu alone.

Details in [docs/installer.md](docs/installer.md) and [docs/launcher.md](docs/launcher.md) (German). Bugs, questions, ideas: come to the [Discord](https://malura.de/go/discord?ref=re-silver).

## Status

<!-- status:start -->
**Features: 96 of 96 (100 %).** Formats 13/13, Scripts 8/8, Rooms 9/9, Figures 6/6, Combat 15/15, Magic 9/9, Items 7/7, Dialogue 6/6, Interface 6/6, Flow 8/8, Audio 1/1, Video 1/1, Display 4/4, Extras 3/3. As of 2026-12-22 20:30, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

The numbers count test cases, not how close the game feels to the original. What is known to work and what is not:

- **Automated playthrough:** plays from a new game to the credits with player commands at engine level only: no room jumps, no flags set, no items handed out, clicks only on what is on screen. All seeds 1 to 60 finish. Since melee damage follows the original it needs one aid: a hero below a third of their health with nothing to eat gets healed, 20 to 65 times per run ([docs/durchspielen.md](docs/durchspielen.md), German).
- **Not done:** nobody has played it through by hand yet. Combat and some script functions still differ from the original.
- **Not tested on XP hardware:** every build is checked statically for x86, OS version 5.1 and imports that exist on XP SP3 ([tools/xp_check.py](tools/xp_check.py)).
- **Widescreen:** the interface stays in the 4:3 area in the middle.
- **Movies:** the four AVI movies need a one-time conversion, see below.
- No multiplayer.

The list of game features is [progress/features.txt](progress/features.txt). More in [docs/architecture.md](docs/architecture.md), [docs/formate.md](docs/formate.md) (file formats, German) and [docs/README.md](docs/README.md) (all docs, German).

This started in 2018 as a reverse engineering notebook with the goal of an open Silver engine, [like Tomasz Lis did with Dungeon Keeper](http://keeper.lubiki.pl/html/dk_keeperfx.php). The engine is that goal.

## Movies

Silver's four AVI movies (`silver\intro\intro.avi`, `info.avi`, `out2.avi`, `outcomp.avi`) use Intel Indeo Video 3.2, which re-silver does not decode. Without conversion they play as sound with a progress bar. To get the picture, convert them once with your own [ffmpeg](https://ffmpeg.org). Run this in the `silver\intro` folder of the game (Command Prompt); your original files stay untouched:

```
mkdir re-silver
for %f in (intro info out2 outcomp) do ffmpeg -i %f.avi -map 0:v:0 -map 0:a:0 -c:v mjpeg -pix_fmt yuvj420p -q:v 3 -c:a copy -fps_mode cfr -f avi re-silver\%f.avi
```

From a source checkout, `pwsh -File tools/convert-videos.ps1 -Game "<your Silver folder>"` does the same and checks every result. The other cutscenes (`.smk`) need no conversion.

With the Russian release ffmpeg prints two lines while converting `intro.avi` (`Mode 0: RLE code F9 is not allowed at the current line` and `Error submitting packet to decoder`). That is expected: one picture of the original file is broken, the copy shows the picture before it instead and is complete.

## Building

Not needed to play. Building is done on Windows 10 or 11, it does not work on Windows XP itself. Requires Visual Studio 2022 with the v141 toolset and "C++ Windows XP Support for VS 2017 (v141)".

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

On macOS the engine builds natively with SDL2 (`brew install cmake sdl2`, then `sh tools/build-mac.sh -t`, see [docs/macos.md](docs/macos.md), German).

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

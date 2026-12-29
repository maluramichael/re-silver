<div align="center">

<img src="docs/images/banner.jpg" alt="Silver, open-source engine written in C++" width="100%">

# re-silver

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-silver) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-silver) [![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-silver)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**An open-source engine for Silver (1999), written from scratch in C++.**

The sorcerer Silver rules the Eight Islands of Jarrah, and David takes up the sword.<br>
Bring your own copy of the game, the engine does the rest.

**[Download](https://github.com/maluramichael/re-silver/releases/latest)** · [Manual](docs/manual.md) · [Help test](docs/testing.md) · [Build it](docs/building.md) · [Progress](docs/progress.md)

</div>

> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably from a new game to the credits. An automated run gets there (with a little healing help), but nobody has played it through by hand yet.
>
> **We need testers and helpers.** [Play a bit and tell us what breaks](docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-silver).

## Testers wanted

Do you remember how Silver played? Play a region next to the original and tell us what is off: the sword fighting, speeds, health and damage, enemies, magic, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](docs/testing.md)

## What you get

- **The whole game, from the company logo to the credits**: rooms, party, dialogue, ring menu, magic, combat, merchants, saving and loading, movies and the ending.
- **Modern screens**: widescreen shows more of wide rooms, figures and shadows are drawn at up to 4x the original resolution, any window or screen size, Alt+Enter.
- **Comfort**: 20 save slots with preview pictures, a marker where you clicked, classic or modern controls, a settings menu on F10, intro movies skipped by default.
- **A launcher and a setup without admin rights.** Silver itself is only read, never changed. There is a portable zip as well.
- **Mods**: replace game files and run Lua scripts that react to the game.

## Status

<!-- status:start -->
**Features: 97 of 97 (100 %).** Formats 13/13, Scripts 8/8, Rooms 9/9, Figures 6/6, Combat 15/15, Magic 9/9, Items 7/7, Dialogue 6/6, Interface 6/6, Flow 8/8, Audio 1/1, Video 2/2, Display 4/4, Extras 3/3. As of 2026-12-22 21:34, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

The numbers count features with a passing test, not how close the game feels to the original.

- The automated run uses player commands only: no room jumps, no items handed out. Since melee damage follows the original it needs one aid: a hero below a third of their health with nothing to eat gets healed ([details](docs/durchspielen.md), German).
- Combat and some script functions still differ from the original.
- Not tried on XP hardware: every build is only checked statically for XP.
- On wide screens the interface stays in the 4:3 area in the middle.

## Screenshots

<!-- gallery:start -->
<table>
<tr>
<td width="50%"><img src="docs/images/ring-menu.jpg" alt="The ring menu, rebuilt after the original: inventory, magic and weapons"><br>The ring menu, rebuilt after the original: inventory, magic and weapons</td>
<td width="50%"><img src="docs/images/dialogue.jpg" alt="The prologue: voiced dialogue with portrait and subtitles"><br>The prologue: voiced dialogue with portrait and subtitles</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/fire-ring.jpg" alt="Area spell of the fire orb in Silver&#x27;s throne room"><br>Area spell of the fire orb in Silver&#x27;s throne room</td>
<td width="50%"><img src="docs/images/camp-fight.jpg" alt="Three heroes fighting in the rebel camp"><br>Three heroes fighting in the rebel camp</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/winter-tomb.jpg" alt="A tomb in the winter palace"><br>A tomb in the winter palace</td>
<td width="50%"><img src="docs/images/chains.jpg" alt="The great hall in the chains area"><br>The great hall in the chains area</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/atro.jpg" alt="Atro, where the orb of light waits"><br>Atro, where the orb of light waits</td>
<td width="50%"><img src="docs/images/deadgate.jpg" alt="Deadgate"><br>Deadgate</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/world-map.jpg" alt="The world map"><br>The world map</td>
<td width="50%"><img src="docs/images/launcher.png" alt="The launcher"><br>The launcher</td>
</tr>
</table>
<!-- gallery:end -->

The pictures are from the engine itself and show data of the original game.

## Get started

1. Download `re-silver-setup.exe` or the portable zip from the [latest release](https://github.com/maluramichael/re-silver/releases/latest).
2. The setup finds a GOG installation of Silver. With the zip, choose the folder of your installed game in the launcher.
3. Start the launcher and press Play.

It is made for Windows XP SP3 and later and tested most with the German GOG release 1.23; the English and Russian GOG releases finish the automated run too. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway". Everything else is in the [manual](docs/manual.md).

## Documentation

| Document | What is in it |
|---|---|
| [Manual](docs/manual.md) | setup, launcher, controls, saves, movies |
| [Testing](docs/testing.md) | what to play and what to compare |
| [Building](docs/building.md) | tools, command line, checks, folders |
| [Architecture](docs/architecture.md) | how the engine is built |
| [Launcher](docs/launcher.md), [Modding](docs/modding.md) | every setting, mods and the Lua interface |
| [Installer](docs/installer.md), [macOS](docs/macos.md) | setup and release, native build on a Mac (German) |
| [File formats](docs/formate.md), [all docs](docs/README.md) | formats, engine modules (German) |

## Contributors

Playing a region and writing down what is off counts as much as code. Everyone who helps gets a place here.

AI tools are welcome, for code, texts and research. The same rules hold as without them: you have run it, you can explain it, and the code is written for this engine, not pasted from a decompiler.

<!-- contributors: one <td> per person, GitHub login and what they did (code, testing, translation, research). Ask first. -->
<table>
<tr>
<td align="center"><a href="https://github.com/maluramichael"><img src="https://github.com/maluramichael.png?size=96" width="72" height="72" alt="maluramichael"><br><sub><b>maluramichael</b></sub></a><br><sub>code</sub></td>
<td align="center"><a href="docs/testing.md"><b>You?</b></a><br><sub>testing, code,<br>translation</sub></td>
</tr>
</table>

## Legal

This repository contains no code from the original programs and no game files; the banner, the launcher pictures and the screenshots show artwork of the original game. Silver and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them.

Licensed under Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Please credit Michael Malura ([malura.de](https://malura.de)) when you use this code. Built on [anvil](https://github.com/maluramichael/anvil), Lua and libtheora; the projects read to learn the file formats are in [THIRD_PARTY.md](THIRD_PARTY.md).

<details>
<summary>More reverse engineering projects</summary>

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

</details>

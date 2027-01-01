<div align="center">

<img src="docs/images/banner.jpg" alt="Silver, unofficial fan-made engine written in C++" width="100%">

# re-silver

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-silver) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-silver) [![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-silver) [![Listed on Decomp Buddy](https://decompbuddy.com/badge.svg)](https://decompbuddy.com/games/silver-re-silver-pc-windows)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**An unofficial fan-made engine for Silver (1999), open source and written from scratch in C++.**

Built by fans of the game, with no connection to the original developers or publishers.

The sorcerer Silver rules the Eight Islands of Jarrah, and David takes up the sword.<br>
Bring your own copy of the game, the engine does the rest.

**[Download](https://github.com/maluramichael/re-silver/releases/latest)** · [Manual](docs/manual.md) · [Help test](docs/testing.md) · [Build it](docs/building.md) · [Progress](docs/progress.md) · [Roadmap](https://github.com/maluramichael/re-games) · [All our games](https://games.devnetik.de)

</div>

> [!NOTE]
> **This is an unofficial fan project.** It is not affiliated with or endorsed by the original developers or publishers. All game names and trademarks belong to their owners.
>
> The engine is new C++ code, written from scratch. This repository contains no game files: the engine reads your own copy of the game.

> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably from a new game to the credits. An automated run gets there (with a little healing help), but nobody has played it through by hand yet.
>
> **Testers and helpers wanted.** Do you remember how Silver played? Play a region next to the original and tell us what is off: the sword fighting, speeds, health and damage, enemies, magic, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-silver).

## What you get

- **The whole game, from the company logo to the credits**: rooms, party, dialogue, ring menu, magic, combat, merchants, saving and loading, movies and the ending.
- **Modern screens**: widescreen shows more of wide rooms, figures and shadows are drawn at up to 4x the original resolution, any window or screen size, Alt+Enter.
- **Comfort**: 20 save slots with preview pictures, a marker where you clicked, classic or modern controls, a settings menu on F10, a frame rate display on Ctrl+F11, intro movies skipped by default.
- **A launcher and a setup without admin rights.** Silver itself is only read, never changed. There is a portable zip as well.
- **Co-op in the home network**: up to three players in one story, new and only tried on one computer so far ([how](docs/manual.md#co-op)).
- **Mods**: replace game files and run Lua scripts that react to the game.

## Status

<!-- status:start -->
**103 of 103 known features tested.** As of 30 Dec 2026, details in [docs/progress.md](docs/progress.md).

<p align="center">
<picture>
<source media="(prefers-color-scheme: dark)" srcset="docs/progress-dark.svg">
<img src="docs/progress.svg" alt="103 of 103 known features tested" width="100%">
</picture>
</p>
<!-- status:end -->

Take these numbers with a grain of salt. "Known" is our own list of what the game can do, and we have surely missed things. "Tested" means an automated test passes, not that it feels like the original. Found something that is not on the list? Tell us.

The automated run uses player commands only: no room jumps, no items handed out. Since melee damage follows the original it needs one aid: a hero below a third of their health with nothing to eat gets healed ([details](docs/durchspielen.md), German).

Still missing:

- Combat and some script functions still differ from the original.
- Not tried on XP hardware: every build is only checked statically for XP.
- On wide screens the interface stays in the 4:3 area in the middle.

## Your ideas wanted

This is our own engine, so we can build whatever we want. Tell us what you would love to see, on [Discord](https://malura.de/go/discord?ref=re-silver) or as an [issue](https://github.com/maluramichael/re-silver/issues/new/choose). No idea is too weird.

The goal: as close to the original as we can get, with cool extras you can switch on if you like, and everything open to extend. What we are aiming for:

- **Mods**: change and extend the game without touching the engine.
- **Modern systems**: today's screens, controls and hardware.
- **Quality of life**: the small things you always missed back then.
- **Runs everywhere**: from Windows XP up to current Windows, plus Linux and macOS.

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

1. Windows: download `re-silver-setup.exe` or the portable zip from the [latest release](https://github.com/maluramichael/re-silver/releases/latest).
2. The setup finds a GOG installation of Silver. With the zip, choose the folder of your installed game in the launcher.
3. Start the launcher and press Play.

It is made for Windows XP SP3 and later: the program is 32-bit and also runs on 64-bit Windows 10 and 11. It is tested most with the German GOG release 1.23; the English and Russian GOG releases finish the automated run too. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway". Everything else is in the [manual](docs/manual.md).

Something wrong? Open an [issue](https://github.com/maluramichael/re-silver/issues/new/choose) and attach `silver.log`. It lies beside the program (the install folder or the folder you unzipped) and starts with the version, your system and your release of Silver.

**Linux and Steam Deck** (from 0.17.0): `re-silver-linux-x86_64.tar.gz`, no Proton needed. Unpack it, start `re-silver-launcher`, choose your Silver folder; the `README.txt` inside has the Steam Deck steps. It has not run on a real Linux desktop or a Deck yet.

macOS has no download yet, you build the game and its launcher yourself: [macOS](docs/macos.md) (German).

## Documentation

| Document | What is in it |
|---|---|
| [Manual](docs/manual.md) | setup, launcher, controls, saves, movies |
| [Testing](docs/testing.md) | what to play and what to compare |
| [Building](docs/building.md) | tools, command line, checks, folders |
| [Architecture](docs/architecture.md) | how the engine is built |
| [Launcher](docs/launcher.md), [Modding](docs/modding.md) | every setting, mods and the Lua interface |
| [Linux](docs/linux.md) | Linux download and native build |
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

## More games

Silver is one of the classics we write fan engines for. You can find all of them on [games.devnetik.de](https://games.devnetik.de). The [roadmap](https://github.com/maluramichael/re-games) shows what works in which game and what is planned.

## Legal

This repository contains no code from the original programs and no game files; the banner, the launcher pictures and the screenshots show artwork of the original game. Silver and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them.

Licensed under Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Please credit Michael Malura ([malura.de](https://malura.de)) when you use this code. Built on [anvil](https://github.com/maluramichael/anvil), Lua and libtheora; the projects read to learn the file formats are in [THIRD_PARTY.md](THIRD_PARTY.md).

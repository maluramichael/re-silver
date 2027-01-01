# Manual

re-silver is an unofficial fan-made engine for Silver. It brings no game files, you play with your own copy of the game.

## What you need

Your own installed copy of Silver (1999). re-silver reads its files and never changes them.

| Release | State |
|---|---|
| GOG 1.23 German (build 22789) | the one that is tested most |
| GOG 1.23 English and Russian (build 22789) | the automated run finishes them (one seed each, 2026-12-20), nobody has played them by hand |
| Disc releases, other languages | not tested, the setup reports them as unknown |

Texts that re-silver adds itself are German for the German release and English for all others.

Windows XP SP3 or newer. No XP machine has run it yet: every build is only checked statically for XP ([tools/xp_check.py](../tools/xp_check.py)).

## Install

1. Download `re-silver-setup.exe` from the [releases](https://github.com/maluramichael/re-silver/releases/latest) and run it. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway".
2. It finds a GOG installation, checks the version and installs for your user only, without admin rights. It adds a Start menu entry and, unless you untick it, a desktop shortcut. Silent install: `/S /game <folder> /dir <folder>`.
3. Start re-silver from the Start menu and press Play in the launcher.

No installer wanted: download `re-silver-<version>-portable.zip`, extract it anywhere you can write to and start `re-silver-launcher.exe`. It writes nothing outside its folder and leaves the registry and the Start menu alone.

More in [installer.md](installer.md) (German).

Linux and the Steam Deck have a download of their own, `re-silver-linux-x86_64.tar.gz` ([linux.md](linux.md)). macOS has no download yet, there you build the game and its launcher yourself: [macos.md](macos.md) (German).

## Launcher

The start page holds the Silver folder with the result of its check, and Play. Behind it: Game, Picture, Sound, Controls, Mods and Workshop (test switches, for one start). Every setting is listed in [launcher.md](launcher.md). The game stores your settings in `silver.ini` next to the program. If that folder is read-only, settings, saves, the log and mods use the [user folder](launcher.md#where-it-writes).

**Original mode** turns every addition off: saving at the chronicler only, intro movies, classic controls, no mods.

## Controls

Classic, as in the original manual (pages 6, 7, 13, 14):

| Input | Action |
|---|---|
| Left click on the floor | walk there; double click to run |
| Left click on a door | leave through it |
| 1, 2, 3 (with Alt to add), `'` | select heroes, all heroes |
| Tab | next hero |
| Right click | ring menu: inventory, magic, weapons |
| Ctrl + click on a foe | quick slash, or a shot with a ranged weapon |
| Ctrl + hold left, move left or right | swing |
| Ctrl + hold left, move up or down | lunge or backhand |
| Ctrl + hold left long | special attack |
| Ctrl + right, tap or hold | dodge, shield |
| Shift instead of Ctrl | the same with a larger target area |
| F1, F2, F3 | magic level |
| M | world map |
| Esc | game menu: save, load, options |
| F10 | settings menu of re-silver |
| Ctrl+F11 | frame rate display: small, detailed, off |
| Alt + Enter | window or fullscreen |

Modern (switch in the launcher or the F10 menu):

| Input | Action |
|---|---|
| Mouse pointer | the hero looks there |
| Left click | quick slash, or a shot with a ranged weapon, at the enemy under the pointer or the nearest one in its direction |
| Left click on a figure, a door, an item or a chest | talk, leave, pick up, open |
| Hold right | shield |
| W, A, S, D, with Shift | walk, run; walk into a door to leave |
| J, U, O, I, K, L | slash, swing left, swing right, lunge, backhand, special attack |
| Space, E, F | dodge, shield (hold), ranged attack |
| T | next target |
| Q, G | spell at the nearest enemy in front of the hero, spell around the hero |
| Ctrl + 1 to 8 | magic orb: fire, ice, life, lightning, earth, acid, time, light |
| R | ring menu at the pointer |

A click on the floor does not walk here, and Ctrl and Shift do nothing with the mouse. While enemies are about the doors are shut, a click there strikes at them. Hero keys, magic level, map and menus are the same as above.

Each key has one job. Every key can be changed on the Controls page of the launcher, only Ctrl + digit and the mouse buttons are fixed.

## Teleporter for testers

Jump into any room of the game, without playing up to it.

The teleporter is there since release 0.16.0.

1. In the launcher tick "Cheats: teleporter for testers" on the Game page, then start the game.
2. Press F10 (or your menu key), in the main menu or anywhere in the game, and open the tab Teleporter.
3. Choose Area and Room with the left and right arrows, or click the left or right half of the row.
4. Choose Equipment: "As carried" keeps what you have now (from the main menu that is the start of a new game), "As in a new game" starts fresh, "Everything" gives every item, gold, ammunition and all magic orbs.
5. Press Jump.

A jump writes no savegame. The room starts in its first state, so story scenes and enemies may differ from a normal playthrough. The tab is hidden in original mode.

## Saving

20 slots with a preview picture, in `saves/` under the [program or user folder](launcher.md#where-it-writes). You can save at the chronicler or from the game menu. Switch "Allow saving anywhere" off to save only at the chronicler, as in the original.

## Co-op

Up to three players play the story together in the home network. Everybody needs re-silver in the same version and an own copy of Silver.

1. The host opens **Co-op** in the main menu and picks "Open a new game" or "Open a saved game". In a running game: Esc, Co-op, "Open for other players".
2. If Windows asks about the firewall, allow private networks (ports TCP 28840 and UDP 28841).
3. The others open **Co-op** in the main menu, choose name and figure, pick the game from the list and press Join. If the list stays empty, type the address of the host.

The host leads David and his companions, turns the pages of dialogues and owns the savegames. Every guest leads one figure of their own. A room is left together: who is first at the exit waits for the others. A guest who falls gets up again after 10 seconds.

This is new and was only tried with two programs on one computer. Open a game only in a network you trust, there is no password. Rules and technique: [coop.md](coop.md).

## Movies

Nothing to do with a GOG copy: it ships every AVI movie a second time as Theora (`silver\intro\*.ogv`), and re-silver plays the picture from there with [libtheora](https://theora.org/), the sound from the AVI. The other cutscenes (`.smk`) play directly.

The AVI files use Intel Indeo Video 3.2, which re-silver does not decode. A copy without the `.ogv` files (a disc release, not tested) shows a progress bar with sound for these four movies unless you convert them once with your own [ffmpeg](https://ffmpeg.org). Run this in the `silver\intro` folder of the game (Command Prompt), your original files stay untouched:

```
mkdir re-silver
for %f in (intro info out2 outcomp) do ffmpeg -i %f.avi -map 0:v:0 -map 0:a:0 -c:v mjpeg -pix_fmt yuvj420p -q:v 3 -c:a copy -fps_mode cfr -f avi re-silver\%f.avi
```

From a source checkout, `uv run --no-project python -I tools/convert_videos.py --game "<your Silver folder>"` does the same and checks every result. This works since release 0.14.0.

## Mods

Replace game files and run Lua scripts that react to the game, managed on the Mods page of the launcher: [modding.md](modding.md).

## Trouble

`silver.log` in the [program or user folder](launcher.md#where-it-writes) says what went wrong. If Play fails during startup, choose **Open the log** in the launcher. Report it with the [bug form](https://github.com/maluramichael/re-silver/issues/new/choose) or in the [Discord](https://malura.de/go/discord?ref=re-silver).

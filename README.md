# RE-SILVER

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-silver)
[![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-silver)
<!-- links:end -->

A from-scratch engine for Silver, the action RPG by Spiral House (Infogrames, 1999), written in C++ for Windows XP. It reads the original game data and reimplements the game. It contains no code from the original executable, uses no hooks and loads none of the original DLLs.

This started in 2018 as a reverse engineering notebook with the goal of an open Silver engine, [like Tomasz Lis did with Dungeon Keeper](http://keeper.lubiki.pl/html/dk_keeperfx.php). The engine is that goal.

## Status

Milestone 1 is done: every room archive, sprite sheet, dialog file, room script and 3D model of the game can be read. Parts of milestones 2 and 3 are in place: the viewer scrolls large room backgrounds and can overlay the room geometry, occlusion masks and camera decoded from the room archives, and it draws textured characters on their skeleton with their animations played back. Walking, combat, menus, sound and videos follow. Plan and milestones: [docs/xp-build.md](docs/xp-build.md) (German). File formats with what is verified and what is still a guess: [docs/formate.md](docs/formate.md) (German).

## Screenshots

All images are rendered by this engine from the original game files.

| | |
|---|---|
| ![Title screen](docs/images/title-screen.png) | ![Room in the Gnome caves](docs/images/room-gno-boilarea.png) |
| Title screen (`levels/menu.raw`) | Pre-rendered room background, decoded from its RNC-packed room archive |
| ![Room in the chains area](docs/images/room-chains-wozroom.png) | ![Room geometry overlay](docs/images/room-data-overlay-gno-boilarea.png) |
| A larger room, scrolled | Room geometry (yellow), floors (green) and occlusion layers projected with the room's camera |
| ![Overlay with rolled camera](docs/images/room-data-overlay-deadgate-telecave.png) | ![David running](docs/images/david-running.png) |
| Same overlay in a room shot from straight above | David, textured on his skeleton, mid-run (`chars/anims/run.anm`) |
| ![Demon walking](docs/images/demon-walking.png) | ![Spell effect sprites](docs/images/sprites-spell-effects.png) |
| A demon with its walk animation | Spell effect sprite sheet (`sprites/direct.spr`) |

## Building

Requires Visual Studio 2022 with the v141 toolset and "C++ Windows XP Support for VS 2017 (v141)".

```
pwsh -File tools/build.ps1 -Game "<path to installed Silver>"
```

This builds `silver.exe` and `silver_test.exe` into `.local/bin` and runs the tests against the game data. You need your own copy of Silver (the GOG release works); no game files are part of this repository.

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

Apache-2.0, see [LICENSE](LICENSE). Silver is a trademark of its owners; this project is not affiliated with them.

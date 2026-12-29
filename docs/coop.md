# Co-op

Two or three players play the story together, in the home network or by address. One of them hosts: his game is the only one that is really played, the others see it and lead a hero of their own. Code: `engine/net` (sockets), `engine/coop` (messages, host, guest), `engine/game/party.cpp` (heroes of guests), `engine/game/mirror.*` (state for a guest), `engine/ui/coop_page.*` and `app/game_coop.*` (menus). Tests: `coop_*`, `ui_coop_page`, `shell_coop`, and with two real programs `tools/coop_smoke.py`.

Tested on one Windows 11 computer only, with two hidden programs on 127.0.0.1. **Not tested:** two computers, Windows with macOS, Windows XP, the question of the Windows firewall, a slow line.

## Rules for the players

- **Co-op** in the main menu: name, figure, then open a new game or a saved one, or join a game from the list or by the address of the host. **Co-op** in the game menu opens the running game or closes it.
- The host leads the party of the story as always. A guest brings a figure of his own (Cagen, Chiaro, Vivienne, Jug or Sekune) and leads only that one. It does not count for the limit of the party, and the scripts of the story do not see it.
- The host turns the pages of dialogues and answers questions. Everybody sees dialogues, movies and room changes together.
- A room is left together: who is first at the exit waits until all players are within 450 units.
- A guest has a bag of his own. When he leaves, his things go to the first hero of the host.
- A guest who falls gets up again after 10 seconds. The game is over when the party of the host has fallen.
- Savegames belong to the host, there are no guests in them. A guest cannot save or load.
- The game menu of the host stops the game for all, his inventory does not.
- Mods run at the host only.

The figure of a guest, the distance at the exit and the 10 seconds are rules of our own: the original has no multiplayer.

## How it works

- **The host alone runs the logic**: script machine, AI, chance. A guest sends orders (`Command`) and never runs a tick.
- **After each tick the host sends the state**: what a savegame holds (`mirror_session`, `SaveAccess` with `Purpose::Mirror`), as the difference to the state before (`coop::delta_encode`). The guest shows it with `show_mirror`. So whatever is saved is also seen by the guest, and new state needs no message of its own.
- Measured in `gno/boilarea` (test `coop_cost_of_a_state`): 21 KB of state, about 50 bytes per tick, 0.1 ms to write and 0.3 ms to show. A guest who cannot keep up gets fewer states, not a queue of them.
- **Sounds** are recorded at the host while the logic runs (`coop::SoundTap`) and played by the guest.
- **Transport:** TCP on port 28840, messages with their length in front. Games are found with a UDP broadcast on port 28841. In background mode the sockets only listen on this computer, otherwise the Windows firewall would ask with a dialog.

## What the host accepts

`coop_messages_are_checked`, `coop_refuses_strangers` and `coop_two_players_in_one_room` show it:

- Another version is refused with a message. Raise `kProtocolVersion` when a message or `kSessionStateVersion` changes.
- An order counts for the hero of its sender, whatever it says. Selecting heroes, talking, dialogues and the things of others are ignored (`GameSession::guest_may`).
- A broken message ends the connection of this guest, the others play on. Lengths and counts are checked before memory is taken, sound names cannot leave the game folder.
- Who is silent for 20 seconds is gone.

There is no password and no encryption: open a game only in a network you trust.

## Trying it

By hand on one computer: start the game twice, in the second one join `127.0.0.1`. Without menus: `silver.exe -game gno/screen5 -state 2 -coop-host` and `silver.exe -coop-join 127.0.0.1`.

`uv run --no-project python -I tools/coop_smoke.py` starts both hidden (about 40 seconds): both walk and fight, the foe falls, the guest waits at the exit, the group goes on. With `-input` each side writes what it shows into `silver.log` every tick (`Koop-Takt`), the tool compares the ticks both have seen.

## Open

- Finding games over the internet (lobby server).
- A guest who joins in the middle of a scene sees it, but gets his hero only when the player may move again.

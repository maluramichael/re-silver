# Help us test

re-silver is an unofficial fan-made engine for Silver, and it gets better with every fan who tries it. You need your own copy of the game and an evening. No code, no tools. The best testers are people who remember how Silver played.

The automated run knows that the game can be finished. It does not know whether a sword fight feels right. That is what we ask you for.

## How it works

1. Install the [latest release](https://github.com/maluramichael/re-silver/releases/latest) and point it to your game ([manual](manual.md)).
2. Pick a region from the table. Play from a new game or from one of your re-silver saves. Or jump straight there: tick "Cheats: teleporter for testers" in the launcher, press F10 in the game and use the tab Teleporter ([manual](manual.md#teleporter-for-testers)). A jumped-to David has no level ups, so fights late in the game are not fair that way, even with "Everything": compare the look, the movement and the enemies.
3. Play it next to the original: the real game if you can run it, otherwise the video.
4. [Open an issue](https://github.com/maluramichael/re-silver/issues/new/choose) and tell us what differs. "Everything felt right" is a useful report too.

You do not have to finish a region. Ten minutes in one room, looked at closely, help more than a quick run through all of them.

## What the current release can play

Release 0.18.0 runs the whole game from a new game to the credits. That is shown by an automated run with the German GOG release (English and Russian were last run with 0.15.0); it gives a hero who is nearly dead and has nothing to eat a heal, so some fights may be harder by hand than in the original. Nobody has played it through by hand yet. Tell us where you get stuck.

## Regions

The videos are one [English walkthrough of the original](https://www.youtube.com/watch?v=_j9ytNQxBio) by felyyyTV, at the chapter of each region.

| Region | Room to start in | Video |
|---|---|---|
| Verdante, David's house and village | `verdante/davhouse` | [7:25](https://www.youtube.com/watch?v=_j9ytNQxBio&t=445s) |
| Haven, the rebel camp | `haven/h_camptp` | [22:33](https://www.youtube.com/watch?v=_j9ytNQxBio&t=1353s) |
| Library of Gno | `gno/courtyrd` | [30:00](https://www.youtube.com/watch?v=_j9ytNQxBio&t=1800s) |
| Cellar of Gno | `gno/boilarea` | [59:31](https://www.youtube.com/watch?v=_j9ytNQxBio&t=3571s) |
| Rain | `rain/rain_loc` | [1:13:50](https://www.youtube.com/watch?v=_j9ytNQxBio&t=4430s) |
| The oracle | `haven/h_oracle` | [1:24:20](https://www.youtube.com/watch?v=_j9ytNQxBio&t=5060s) |
| Othias' tower | `rain/inwiztow` | [1:30:21](https://www.youtube.com/watch?v=_j9ytNQxBio&t=5421s) |
| Winter, the ice caves | `winter/icecave1` | [1:38:15](https://www.youtube.com/watch?v=_j9ytNQxBio&t=5895s) |
| Verdante again, the fire tree | `verdante/firetree` | [1:51:18](https://www.youtube.com/watch?v=_j9ytNQxBio&t=6678s) |
| Lower Rain, the tavern | `rain/tavern01` | [2:06:00](https://www.youtube.com/watch?v=_j9ytNQxBio&t=7560s) |
| Spires | `spires/entrance` | [2:29:44](https://www.youtube.com/watch?v=_j9ytNQxBio&t=8984s) |
| The swamp | `verdante/swamp3` | [2:41:08](https://www.youtube.com/watch?v=_j9ytNQxBio&t=9668s) |
| The monastery | `monarea/monastry` | [2:45:56](https://www.youtube.com/watch?v=_j9ytNQxBio&t=9956s) |
| The winter palace | `winter/palace2` | [2:58:31](https://www.youtube.com/watch?v=_j9ytNQxBio&t=10711s) |
| Sewers | `rain/adesew01` | [3:18:47](https://www.youtube.com/watch?v=_j9ytNQxBio&t=11927s) |
| Chains | `chains/hall` | [3:38:47](https://www.youtube.com/watch?v=_j9ytNQxBio&t=13127s) |
| Deadgate | `deadgate/shipdock` | [4:23:42](https://www.youtube.com/watch?v=_j9ytNQxBio&t=15822s) |
| The dig | `haven/dig` | [4:40:29](https://www.youtube.com/watch?v=_j9ytNQxBio&t=16829s) |
| Atro | `atro/atro4` | [5:09:12](https://www.youtube.com/watch?v=_j9ytNQxBio&t=18552s) |
| Metalon | `lmetalon/met_beam` | [5:16:21](https://www.youtube.com/watch?v=_j9ytNQxBio&t=18981s) |
| Silver's palace | `palace/s_gates` | [5:34:08](https://www.youtube.com/watch?v=_j9ytNQxBio&t=20048s) |
| The throne room and the end | `palace/s_throne` | [5:54:36](https://www.youtube.com/watch?v=_j9ytNQxBio&t=21276s) |

## What to look at

**Feel.** Does a sword swing follow the mouse the way it did? Do dodging, the shield and the special attacks come out when you ask for them? Is walking and running right?

**Speed.** How long does David take from one door to the next? How fast do enemies, arrows and spells move? How long does a swing take?

**Health and damage.** How many blows does an enemy take, with which weapon? How much health does a hit cost you, and how much does food or a potion give back? Read the numbers off the screen, in the original and here.

**Mechanics.** The ring menu, weapon changes, ranged weapons, the magic orbs, chests, merchants, party orders, saving at the chronicler. Does anything work that should not, or the other way round?

**Enemies.** Are they in the same places, in the same number? When do they notice you, and what do they do then? How does a boss fight run?

**The story.** Dialogue, cutscenes, movies, music and sounds: at the right moment, in the right order? Does a quest ever stop, or can you do something twice?

**Languages.** re-silver runs with the German, English and Russian GOG releases. Play in yours: are texts and speech in the right language? Is anything cut off, missing, left in another language, or are letters broken? Do the few texts of re-silver itself read naturally?

## What a good report has

- the region and roughly where you were
- what happens here, and what the original does
- how you know: the real game (which version), a video with the time, or your memory. Memory is fine, just say so
- a screenshot or a short clip if something can be seen
- the version of the engine (bottom left in the launcher), your system, and where your game is from (GOG, disc)
- the language you played and whether you used classic or modern controls

Numbers beat adjectives, but a feeling is a start. "The swing seems too slow" is enough for us to go and measure it.

Please do not attach files of the game. Screenshots and clips are fine.

Whoever sends a report that helps gets a place with their avatar in the [README](../README.md#contributors), if they like. Just say so in the issue.

## Also wanted

- Does it run with a disc release or a release in another language?
- Does it run on a real Windows XP machine?

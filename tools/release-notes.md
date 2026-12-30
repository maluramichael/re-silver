> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably from a new game to the credits. An automated run gets there (with a little healing help), but nobody has played it through by hand yet.
>
> **Testers and helpers wanted.** Do you remember how Silver played? Play a region next to the original and tell us what is off: the sword fighting, speeds, health and damage, enemies, magic, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](https://github.com/maluramichael/re-silver/blob/master/docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-silver).

re-silver is a new engine for Silver (1999). Test build. No compiler needed, but you need your own copy of Silver.

With this release you can play the story together in your home network, merchants sell, and every speaker has a face.

## What's new

- **Co-op:** up to three players, the host plays David and his companions, every guest leads one figure. New and only tried with two programs on one computer ([how](https://github.com/maluramichael/re-silver/blob/master/docs/manual.md#co-op)).
- **Merchants sell:** choose to trade in a conversation and the trade window opens.
- **Faces:** every dialogue speaker shows the portrait of the original (59 of 60 in the German data, the last one has a name only).
- **Teleporter for testers:** jump into any room of the game. Tick "Cheats: teleporter for testers" in the launcher, then press F10 ([how](https://github.com/maluramichael/re-silver/blob/master/docs/manual.md#teleporter-for-testers)).
- **Frame rate display:** Ctrl+F11 switches between small, detailed and off.
- **Fixed:** with modern controls A now walks left and D walks right on the screen.
- **Fixed:** a film with a broken picture is skipped instead of ending the game.
- **Fixed:** damaged game files or save games end in a message instead of a crash.
- **F10 menu:** Load and Save are greyed out where they do not work.
- **Launcher:** it opens in front of other windows and remembers its size.
- **Bug reports:** `silver.log` now starts with the version, your system and your release of Silver.
- **If you build it yourself:** the launcher now exists on macOS and Linux, and holding a key on macOS no longer opens the accent popup over the game.

Save games from 0.15.0 still load. A game saved with 0.16.0 does not load in older versions.

## What works and what is missing

The game is playable from the company logo to the credits. An automated run finishes the main story with the German GOG release 1.23 (the English and Russian ones were last run with 0.15.0); nobody has played it through by hand yet, and combat and some script functions still differ from the original.

- Movies need no conversion with the GOG releases. A copy without the `.ogv` files shows a progress bar with sound for four of them unless you convert them once ([how](https://github.com/maluramichael/re-silver#movies)). Press Esc, Space, Enter or click to skip any movie.
- The picture is drawn in software and scaled to your window. Widescreen is 16:9 and 16:10 only, and the interface stays in the 640x480 area instead of moving to the screen edges. The new resolution setting was tested with windows up to 2560x1440; a real mode switch in exclusive fullscreen has not been tried with it.

More detail: the [README](https://github.com/maluramichael/re-silver#status).

## What you need

- Windows XP SP3 (32-bit) or newer, also 64-bit Windows 10 and 11 (the program is 32-bit). XP is checked statically (version and imports of the setup), this build has not been run on XP hardware.
- Silver installed on your PC. The German GOG release 1.23 is the most tested one, the English and Russian ones work too. Other versions may work, the setup tells you if your copy is unknown.
- macOS and Linux have no download yet, you build the game yourself: [macOS](https://github.com/maluramichael/re-silver/blob/master/docs/macos.md), [Linux](https://github.com/maluramichael/re-silver/blob/master/docs/linux.md).

## Install with the setup

1. Download `re-silver-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG installation of Silver. If it doesn't find yours, click "Browse..." and choose the folder that contains `silver.exe` and the `silver` subfolder.
3. Click "Install". re-silver goes to the folder shown under "Install re-silver to" (default `%LOCALAPPDATA%\Programs\re-silver`, change it with "Browse..."), for your user only, no admin rights. Your Silver installation is only read, never changed.
4. Start "re-silver" from the Start menu or the desktop shortcut and press Play in the launcher.

![Setup with a GOG installation found](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup.png)

If your copy of Silver is a version the setup doesn't know, it shows two hashes to report and asks before installing:

![Setup with an unknown version](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup-unknown-version.png)

## Portable

1. Extract `re-silver-0.16.0-portable.zip` to a folder you can write to (not into Program Files).
2. Start `re-silver-launcher.exe`, pick your Silver folder on the front of the box, press Play.

Saves and settings stay in the extracted folder.

## Good to know

- To see the intro, untick "Skip the intro movies" on the Game page of the launcher.
- Save games, `silver.ini` and the log `silver.log` are in the install folder (portable: the unzipped folder).
- Report a problem as an [issue](https://github.com/maluramichael/re-silver/issues/new/choose) and attach `silver.log`: it starts with the version, your system and your release of Silver.
- Uninstall the setup version through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

Silver is one of the classics we are rebuilding. You can find all of them on [games.devnetik.de](https://games.devnetik.de).

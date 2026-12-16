re-silver is a new engine for Silver (Spiral House / Infogrames, 1999). Test build. No compiler needed, but you need your own copy of Silver.

This is the first release with a portable zip and a selectable install folder.

## What's new

- **Portable zip** (`re-silver-0.9.0-portable.zip`): extract anywhere and run, no installer, no registry entries. Useful for game launchers and handhelds.
- **Install folder:** the setup now lets you choose where re-silver goes (`/dir` for silent installs).
- **Dialogs like the original:** the speaker's portrait and name at the top right, hints in the blue box at the top, long hints are no longer cut off.
- **Selection rings** under your party: green for the hero you control, blue for the others.
- **Keyboard configuration:** Options has a new page to rebind 29 keys (heroes, spell levels F1 to F3, shot counts F5 to F8, previous weapons, map and the modern movement and combat keys).
- **Classic or modern controls** can now be switched in the game's options menu.
- The new controls row and the key page are labelled in German for now.

## What works and what is missing

The game is playable from the company logo to the credits. An automated run finishes the main story with the German GOG release 1.23; nobody has played it through by hand yet, and combat and some script functions still differ from the original.

- The intro and outro movies (AVI, Indeo 3) show a placeholder with sound unless you convert them once with `tools/convert-videos.ps1` from the source repository and your own ffmpeg. Press Esc, Space, Enter or click to skip any movie. Other cutscenes play normally.
- No widescreen or 4K rendering yet: the picture is scaled to your window.
- No multiplayer.

More detail: the [README](https://github.com/maluramichael/re-silver#status).

## What you need

- Windows XP SP3 (32-bit) or newer. XP is checked statically (version and imports of the setup), this build has not been run on XP hardware.
- Silver installed on your PC. Tested with the German GOG release 1.23. Other versions (English, CD) may work, the setup tells you if your copy is unknown.

## Install with the setup

1. Download `re-silver-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG installation of Silver. If it doesn't find yours, click "Browse..." and choose the folder that contains `silver.exe` and the `silver` subfolder.
3. Click "Install". re-silver goes to the folder shown under "Install re-silver to" (default `%LOCALAPPDATA%\Programs\re-silver`, change it with "Browse..."), for your user only, no admin rights. Your Silver installation is only read, never changed.
4. Start "re-silver" from the Start menu or the desktop shortcut and press Play in the launcher.

![Setup with a GOG installation found](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup.png)

If your copy of Silver is a version the setup doesn't know, it shows two hashes to report and asks before installing:

![Setup with an unknown version](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup-unknown-version.png)

## Portable

1. Extract `re-silver-0.9.0-portable.zip` to a folder you can write to (not into the Silver folder, not into Program Files).
2. Start `re-silver-launcher.exe`, pick your Silver folder on the Game tab, press Play.

Saves and settings stay in the extracted folder.

## Good to know

- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall the setup version through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

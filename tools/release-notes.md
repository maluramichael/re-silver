re-silver is a new engine for Silver (Spiral House / Infogrames, 1999). Test build. No compiler needed, but you need your own copy of Silver.

This release gives the movies their sound back.

## What's new

- **Movies were silent in the game, in all releases:** the company logo, the intro and the outro movies played without any sound when the game showed them (only the developer movie viewer had sound). They have sound now. A movie with sound also stops the music and voices of the room it starts in.
- The release notes of 0.13.1 said the intro of the English and Russian releases "plays now". That was only true in the movie viewer; in the game it is true from this version.
- As before, the picture of the AVI movies needs a one-time conversion, see [Movies](https://github.com/maluramichael/re-silver#movies). The conversion works with the Russian intro too; ffmpeg prints two error lines for one broken frame in it and finishes normally.
- Checked again from a fresh download of the Russian GOG release: the game starts, menus and subtitles show in Russian, and an automated run in the game itself finishes the story. A few texts of re-silver itself (the key bindings page, for example) are still German only, and some of the original credits show odd letters because the Russian font replaces "u" and "v".

## What works and what is missing

The game is playable from the company logo to the credits. An automated run finishes the main story with the German, English and Russian GOG releases 1.23; nobody has played it through by hand yet, and combat and some script functions still differ from the original.

- The intro and outro movies (AVI, Indeo 3) show a placeholder with sound unless you convert them once with your own ffmpeg ([how](https://github.com/maluramichael/re-silver#movies)). Press Esc, Space, Enter or click to skip any movie. Other cutscenes play normally.
- The picture is drawn in software and scaled to your window. Widescreen is 16:9 and 16:10 only, and the interface stays in the 640x480 area instead of moving to the screen edges. The new resolution setting was tested with windows up to 2560x1440; a real mode switch in exclusive fullscreen has not been tried with it.
- No multiplayer.

More detail: the [README](https://github.com/maluramichael/re-silver#status).

## What you need

- Windows XP SP3 (32-bit) or newer. XP is checked statically (version and imports of the setup), this build has not been run on XP hardware.
- Silver installed on your PC. The German GOG release 1.23 is the most tested one, the English and Russian ones work too. Other versions may work, the setup tells you if your copy is unknown.

## Install with the setup

1. Download `re-silver-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG installation of Silver. If it doesn't find yours, click "Browse..." and choose the folder that contains `silver.exe` and the `silver` subfolder.
3. Click "Install". re-silver goes to the folder shown under "Install re-silver to" (default `%LOCALAPPDATA%\Programs\re-silver`, change it with "Browse..."), for your user only, no admin rights. Your Silver installation is only read, never changed.
4. Start "re-silver" from the Start menu or the desktop shortcut and press Play in the launcher.

![Setup with a GOG installation found](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup.png)

If your copy of Silver is a version the setup doesn't know, it shows two hashes to report and asks before installing:

![Setup with an unknown version](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup-unknown-version.png)

## Portable

1. Extract `re-silver-0.13.2-portable.zip` to a folder you can write to (not into the Silver folder, not into Program Files).
2. Start `re-silver-launcher.exe`, pick your Silver folder on the Game tab, press Play.

Saves and settings stay in the extracted folder.

## Good to know

- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall the setup version through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

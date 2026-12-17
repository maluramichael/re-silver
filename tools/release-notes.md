re-silver is a new engine for Silver (Spiral House / Infogrames, 1999). Test build. No compiler needed, but you need your own copy of Silver.

This release adds widescreen, a keyboard page with the spell, shot and weapon keys, and a start without arguments.

## What's new

- **Widescreen:** in the launcher (Graphics tab, "Picture") choose 16:9 or 16:10. Wide rooms then show more of the scene instead of scrolling, and the interface stays centered. Rooms that are only 640 wide keep the 4:3 picture with borders, and Original mode always plays in 4:3.
- **Keyboard configuration:** spell levels (F1 to F3), shot counts (F5 to F8), previous weapons and the map can now be rebound too.
- **Start without arguments:** `re-silver.exe` without `-data` finds the Silver folder you picked in the launcher next to it, or a GOG installation.
- **Tutorial hints** appear in the box and size of the original, no longer block the game and go away when the game says so.
- **Dialogs:** the default is now speech only, like the original (the speaker's portrait and German name stay, hints and questions still show their text). Change it in Options or the launcher.
- **Walk target:** a blue ring with a dot marks the spot you clicked while your hero walks there.

## What works and what is missing

The game is playable from the company logo to the credits. An automated run finishes the main story with the German GOG release 1.23; nobody has played it through by hand yet, and combat and some script functions still differ from the original.

- The intro and outro movies (AVI, Indeo 3) show a placeholder with sound unless you convert them once with `tools/convert-videos.ps1` from the source repository and your own ffmpeg. Press Esc, Space, Enter or click to skip any movie. Other cutscenes play normally.
- No 4K or free resolution yet: the picture is scaled to your window. Widescreen is a first step: 16:9 and 16:10 only.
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

1. Extract `re-silver-0.10.0-portable.zip` to a folder you can write to (not into the Silver folder, not into Program Files).
2. Start `re-silver-launcher.exe`, pick your Silver folder on the Game tab, press Play.

Saves and settings stay in the extracted folder.

## Good to know

- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall the setup version through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

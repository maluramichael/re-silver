Test build. No compiler needed, but you need your own copy of Silver.

## What's new

- The main story can be completed: an automated test run goes from a new game to the end of the game, with one heal as help. Nobody has played it through by hand yet, so please report where you get stuck.
- All eight orbs, the boss fights along the way, locked doors and doors that stay shut while enemies are near, as in the original.
- Original mode in the launcher: save only at the chronicler, intro movies, classic controls.
- Saving at the chronicler, finished room animations survive loading, many script functions and scenes that used to hang.

## What you need

- Windows 10 or 11 (Windows XP SP3 should work too but is not tested with this setup).
- Silver installed on your PC. Tested with the German GOG release 1.23. Other versions (English, CD) may work, the setup tells you if your copy is unknown.

## Install

1. Download `re-silver-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG installation of Silver. If it doesn't find yours, click "Browse..." and choose the folder that contains `silver.exe` and the `silver` subfolder.
3. Click "Install". re-silver goes to `%LOCALAPPDATA%\Programs\re-silver`, for your user only, no admin rights. Your Silver installation is only read, never changed.
4. Start "re-silver" from the Start menu or the desktop shortcut and press Play in the launcher.

![Setup with a GOG installation found](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup.png)

If your copy of Silver is a version the setup doesn't know, it shows two hashes to report and asks before installing:

![Setup with an unknown version](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup-unknown-version.png)

## Good to know

- The intro and outro movies (AVI) show a placeholder with sound. Press Esc, Space, Enter or click to skip any movie. Other cutscenes play normally.
- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

What works and what is still missing: see the [README](https://github.com/maluramichael/re-silver#status).

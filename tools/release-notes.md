Test build. No compiler needed, but you need your own copy of Silver.

## What's new

- Boss fights have their own behavior now, read from the original: Rend, the ice dragon (flights, attacks, freezing your companions), Apocalypse (air attacks), the rat god, Tarasque and more. Enemies also use element weaknesses and immunities like the original.
- Teleporting enemies teleport, and enemy aggression follows the original behavior module.
- Internal menu on F10 (settings, key bindings, mouse control), usable in the game window without the launcher.
- Mods: a Mods tab in the launcher turns mods on and off, sets their order and shows conflicts. Mods can replace game files or add Lua logic, see `docs/modding.md` and the example mod.
- The automated play-through now reaches the credits from every tested start without any helper.
- LICENSE and NOTICE (Apache-2.0, credit required, see NOTICE) are part of the setup and attached to this release.

## What you need

- Two ways to get it: the setup (`re-silver-setup.exe`, with a choice of install folder) or `re-silver-<version>-portable.zip` to extract anywhere (see Install).

- Windows XP SP3 (32-bit) or newer. XP is checked statically (version and imports of the setup), this build has not been run on XP hardware.
- Silver installed on your PC. Tested with the German GOG release 1.23. Other versions (English, CD) may work, the setup tells you if your copy is unknown.

## Install

1. Download `re-silver-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG installation of Silver. If it doesn't find yours, click "Browse..." and choose the folder that contains `silver.exe` and the `silver` subfolder.
3. Click "Install". re-silver goes to the folder shown under "Install re-silver to" (default `%LOCALAPPDATA%\Programs\re-silver`, change it with "Browse..."), for your user only, no admin rights. Your Silver installation is only read, never changed.
4. Start "re-silver" from the Start menu or the desktop shortcut and press Play in the launcher.

**Without the setup:** extract `re-silver-<version>-portable.zip` anywhere you can write to and start `re-silver-launcher.exe`. Pick your Silver folder on the Game tab, press Play. Saves and settings stay in the extracted folder; nothing is written to the registry.

![Setup with a GOG installation found](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup.png)

If your copy of Silver is a version the setup doesn't know, it shows two hashes to report and asks before installing:

![Setup with an unknown version](https://raw.githubusercontent.com/maluramichael/re-silver/master/docs/images/setup-unknown-version.png)

## Good to know

- The intro and outro movies (AVI) show a placeholder with sound. Press Esc, Space, Enter or click to skip any movie. Other cutscenes play normally.
- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

What works and what is still missing: see the [README](https://github.com/maluramichael/re-silver#status).

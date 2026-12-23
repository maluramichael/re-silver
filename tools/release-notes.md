re-silver is a new engine for Silver (Spiral House / Infogrames, 1999). Test build. No compiler needed, but you need your own copy of Silver.

With this release the intro and the other movies play straight from a GOG copy of Silver, without converting anything first. The launcher also no longer crashes in folders whose name has umlauts, Cyrillic or other special letters.

## What's new

- **Fixed: crash on Save and Play.** The launcher closed without a message when its path had a character outside plain ASCII, which is the default install folder for Windows user names with umlauts or Cyrillic letters.
- **Movies without conversion:** the GOG releases contain every AVI movie a second time in a format re-silver can read, so intro and outro now show their picture right away. ffmpeg is only needed for copies without those `.ogv` files. The intro movies are skipped by default, see "Good to know".
- **Ring menu rebuilt after the original:** same order and layout, stars on slots that open a submenu, item counts and orb levels, and the marked item with its name at the top right. It now closes after you use an item, as in the original. The row "Pie menu closes" in the F10 menu changes that, and an existing `silver.ini` keeps your old choice.
- **Combat closer to the original:** melee damage follows the formula of the original. Enemies and companions parry, raise their shields and dodge by the dice roll of the original, so not every swing lands. Enemies around one hero take turns instead of all striking at once, and the fire demon guards against the ice wand. A hero who takes a deadly blow is knocked out and gets up again once the room is clear or after being healed. When David falls while he is alone, the game is over.
- **Magic items work:** the magic weapons and the hammer fire charged shots, the two rings hide you from enemies or protect against spells, the golem scroll summons a golem that fights with you, and the amulet LYCAN turns the hero into a werewolf. All of them recharge at the pace of the original.
- **Enemies drop loot:** many enemies that arrive in waves now leave what the original gives them, mostly food, also orbs, throwing weapons, arrows and potions.
- **Unlimited party (optional, off by default):** take more than two companions along. Switch it on in the launcher or in the F10 menu.
- **Fixed:** doors could stay shut after the last enemy of a room was dead, and with a window size that is not a whole multiple of the picture some clicks landed one pixel off.

Save games from older versions still load. Saves made with this version do not load in older ones.

## What works and what is missing

The game is playable from the company logo to the credits. An automated run finishes the main story with the German, English and Russian GOG releases 1.23; nobody has played it through by hand yet, and combat and some script functions still differ from the original.

- Movies need no conversion with the GOG releases. A copy without the `.ogv` files shows a progress bar with sound for four of them unless you convert them once ([how](https://github.com/maluramichael/re-silver#movies)). Press Esc, Space, Enter or click to skip any movie.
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

1. Extract `re-silver-0.14.0-portable.zip` to a folder you can write to (not into the Silver folder, not into Program Files).
2. Start `re-silver-launcher.exe`, pick your Silver folder on the Game tab, press Play.

Saves and settings stay in the extracted folder.

## Good to know

- To see the intro, untick "Skip the intro movies (logo and intro) at start" on the Game tab of the launcher.
- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall the setup version through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

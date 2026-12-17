re-silver is a new engine for Silver (Spiral House / Infogrames, 1999). Test build. No compiler needed, but you need your own copy of Silver.

This release adds a free screen resolution and switches the settings file to English names.

## What's new

- **Resolution:** launcher, Graphics tab, "Resolution". "Automatic" (the default) behaves as before. You can pick one of your screen modes or type your own, for example 2560x1080. It sets the window size and the mode that exclusive fullscreen tries first; if your graphics card does not offer that mode, the game picks one as before. Borderless fullscreen always uses the desktop size. The game still draws the original picture and scales it, so a higher resolution does not show more of a room. Command line: `-res 1920x1080`.
- **silver.ini in English:** settings are now written with English names (`width=`, `renderer=`, `controls=`, ...). Your old German file is still read and gets the new names the next time it is saved. Versions 0.12.2 and older do not understand the new names, so if you go back, the renamed settings fall back to their defaults. The old `aufloesung=` line never did anything and is ignored.

## Since 0.11.0

- **Attacking an enemy on another level (0.12.2):** if an enemy was close to you but higher or lower (a bat below the stairs, for example), your hero stood still and swung at the air. A click on such an enemy now makes the hero walk to it first.
- **Direct3D 9: picture offset fixed (0.12.1):** the scaled picture could drift by up to 3 screen pixels towards the right and bottom edges. At whole-number scaling it now matches the GDI output pixel for pixel.
- **Direct3D 9 output (optional):** in the launcher (Graphics tab, "Output") choose Direct3D 9 instead of GDI. The graphics card then scales the picture to your window, which also allows a smooth scaling filter ("Scaling": Smooth). The game is still computed in software, so do not expect more speed: on a 4K window the output step took about 4 ms with GDI and 3.4 ms with Direct3D 9 on the test PC. Without DirectX 9, a graphics device, a 32-bit desktop or enough texture size the game falls back to GDI by itself; the line "Ausgabe:" in `silver.log` says which one is used. Borders are black with Direct3D 9. Off by default. Not tested on Windows XP or on old graphics cards yet.
- **Sharp figures:** in the launcher (Graphics tab, "Sharp figures") choose Automatic or 2x to 4x. Characters, their shadows and the selection rings are then drawn at the full output resolution instead of being enlarged, so edges stay clean on a big window or at 4K. The background is still the original pre-rendered picture, enlarged. Automatic follows the window height. The interface and the mouse pointer are enlarged in whole steps and stay blocky. It is off by default, costs speed on slow PCs, and Original mode ignores it.
- It works with widescreen (Graphics tab, "Picture": 16:9 or 16:10): 16:9 at factor 4 gives a 3416 x 1920 picture.

## What works and what is missing

The game is playable from the company logo to the credits. An automated run finishes the main story with the German GOG release 1.23; nobody has played it through by hand yet, and combat and some script functions still differ from the original.

- The intro and outro movies (AVI, Indeo 3) show a placeholder with sound unless you convert them once with `tools/convert-videos.ps1` from the source repository and your own ffmpeg. Press Esc, Space, Enter or click to skip any movie. Other cutscenes play normally.
- The picture is drawn in software and scaled to your window. Widescreen is 16:9 and 16:10 only, and the interface stays in the 640x480 area instead of moving to the screen edges. The new resolution setting was tested with windows up to 2560x1440; a real mode switch in exclusive fullscreen has not been tried with it.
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

1. Extract `re-silver-0.13.0-portable.zip` to a folder you can write to (not into the Silver folder, not into Program Files).
2. Start `re-silver-launcher.exe`, pick your Silver folder on the Game tab, press Play.

Saves and settings stay in the extracted folder.

## Good to know

- Save games, `silver.ini` and the log `silver.log` are in the install folder. Please attach `silver.log` when you report a problem.
- Uninstall the setup version through Windows "Installed apps" or the "Uninstall" button in the setup. Save games are kept.
- If the setup says your version is unknown, please open an issue with the two SHA256 values it shows. The setup log is `%TEMP%\re-silver-setup.log`.

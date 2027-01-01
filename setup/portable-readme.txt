re-silver (portable)
====================

re-silver is a new engine for Silver (1999). It needs your own
installed copy of Silver and does not change it. Tested: German GOG release 1.23; the English and
Russian ones work too.

1. Extract this folder anywhere you can write to (not into Program Files). Do not run the exe
   from inside the zip. Windows XP SP3 (32-bit) or newer, also 64-bit Windows 10 and 11 (the
   program is 32-bit). If you copy the files into the Silver folder itself, the game is found
   without asking, but leave this README.txt out: it would replace the game's readme.txt.
2. Start re-silver-launcher.exe. "Silver folder" on the front of the box is the folder that
   contains silver.exe and the silver subfolder. A GOG installation is found
   automatically, otherwise press Browse.
3. Press Play.

Settings, saves, the log and mods stay in this folder while it is writable. If it
is read-only, re-silver writes them under %APPDATA%\re-silver. To move or remove
the portable copy, move or delete its folder. Nothing is written to the registry
or the Start menu.

Without the launcher (for example from another launcher):
  re-silver.exe -data "<Silver folder>"
Game options such as -mute or -scale 2 can be added to it.
Without -data, re-silver.exe takes the folder you saved in the launcher, then a GOG
installation.

Linux and Steam Deck: there is a download without Proton on the release page,
re-silver-linux-x86_64.tar.gz.

Windows SmartScreen may warn about the unsigned files the first time: "More info",
then "Run anyway".

Bugs, questions: https://github.com/maluramichael/re-silver/issues , please attach silver.log.
License: Apache-2.0, see LICENSE.txt and NOTICE.txt.

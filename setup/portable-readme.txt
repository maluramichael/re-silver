re-silver (portable)
====================

re-silver is a new engine for Silver (Spiral House / Infogrames, 1999). It needs your own
installed copy of Silver and does not change it. Tested: German GOG release 1.23.

1. Extract this folder anywhere you can write to (not into the Silver folder, not into
   Program Files). Do not run the exe from inside the zip. Windows XP SP3 (32-bit) or newer.
2. Start re-silver-launcher.exe. "Silver folder" on the front of the box is the folder that
   contains silver.exe and the silver subfolder. A GOG installation is found
   automatically, otherwise press Browse.
3. Press Play.

Everything re-silver writes (silver.ini, launcher.ini, saves\, silver.log, mods\) stays
in this folder. To move or remove re-silver, move or delete the folder. Nothing is
written to the registry or the Start menu.

Without the launcher (for example from another launcher):
  re-silver.exe -data "<Silver folder>"
Game options such as -mute or -scale 2 can be added to it.
Without -data, re-silver.exe takes the folder you saved in the launcher, then a GOG
installation.

Steam Deck (not tested yet): in Desktop Mode add re-silver.exe as a non-Steam game, force a
Proton version under Properties > Compatibility, and put -data "Z:\home\deck\...\Silver"
(your Silver folder as Proton sees it) into the launch options. Steam starts exactly the exe
you add, so the launch options are the place for the Silver folder.

Windows SmartScreen may warn about the unsigned files the first time: "More info",
then "Run anyway".

Bugs, questions: https://github.com/maluramichael/re-silver
License: Apache-2.0, see LICENSE.txt and NOTICE.txt.

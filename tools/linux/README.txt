re-silver for Linux (x86_64)

re-silver is a new engine for Silver (1999). It brings no game files: you need the
folder of your own installed copy (with silver.exe, fixed.pal and the silver
subfolder). The files are only read. Tested: German GOG release 1.23; the English
and Russian ones work too.

1. Unpack the archive to a folder you may write to, for example ~/Games/re-silver.
2. Copy the folder of your installed game to this computer, or use the one that
   Wine, Lutris or Steam's Proton made.
3. Start ./re-silver-launcher, choose that folder and press Play.

Without the launcher (for example from another launcher):
  ./re-silver -data "<Silver folder>"
Game options such as -mute or -scale 2 can be added to it.

Everything re-silver writes (silver.ini, launcher.ini, saves/, silver.log, mods/)
stays in this folder. To move or remove re-silver, move or delete the folder.

Steam Deck, without Proton (not tested on a Deck yet):
  1. In Desktop Mode unpack the archive in your home folder.
  2. Copy your Silver folder to the Deck.
  3. In Steam: Games > Add a Non-Steam Game > Browse, pick re-silver-launcher,
     or re-silver with -data "/home/deck/Games/Silver" as launch option.
  4. Do not force a compatibility tool.

Needed: a 64-bit system with glibc 2.28 or newer (Debian 10, Ubuntu 20.04,
Fedora 29, SteamOS 3 or later), X11 or Wayland and a graphics driver with
OpenGL 3.3 or newer. SDL2 is built into the programs. The button that opens a
folder dialog uses zenity or kdialog; without them type or paste the path.

An update: unpack the new archive over the old folder. Your settings and save
games stay.

Manual, source and bug reports: https://github.com/maluramichael/re-silver
(please attach silver.log).
Licences: LICENSE (Apache-2.0), NOTICE and SDL2-LICENSE.txt

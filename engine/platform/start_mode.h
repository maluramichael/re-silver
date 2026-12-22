#pragma once
#include <string>
#include <vector>

namespace silver {

// Which part of silver.exe a command line starts (app/main.cpp). The game is the default, so options that a launcher
// such as Steam, Heroic or Playnite appends (-mute, -scale 2, -res 1920x1080, ...) need no -shell. A viewer starts only
// through an option of its own (-room, -model, -video, -menu, -gamedata, ...); -shell, -game and -load always win.
// `args` is the command line without the program name. -showcase is decided before this (app/showcase.h).
bool starts_game(const std::vector<std::string>& args);

}  // namespace silver

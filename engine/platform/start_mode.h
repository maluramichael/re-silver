#pragma once
#include <string>
#include <vector>

namespace silver {

// Which part of silver.exe a command line starts (app/main.cpp). The game is the default, so options that a launcher
// such as Steam, Heroic or Playnite appends (-mute, -scale 2, -res 1920x1080, ...) need no -shell. A viewer starts only
// through an option of its own (-room, -model, -video, -menu, -gamedata, ...); -shell, -game and -load always win.
// `args` is the command line without the program name. -showcase is decided before this (app/showcase.h).
bool starts_game(const std::vector<std::string>& args);

// Whether these options run the game without a window (app/main.cpp then sets SILVER_BACKGROUND=1). -background and
// -headless always do. Captures, time limits and input scripts do too, because they are mostly unattended runs, unless
// SILVER_BACKGROUND is "0" (`env`, may be null): the launcher sets that, its games always have a window (SIL-6035).
bool hides_window(const std::vector<std::string>& args, const char* env);

}  // namespace silver

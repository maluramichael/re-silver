#pragma once
// The first lines of silver.log, so that a player's report names version, system and release (docs/launcher.md).
// Tests: tests/test_reports.cpp.
#include <string>
#include <vector>

namespace silver::setup {

struct Edition {
    bool found;
    std::string text;
};

std::string version_line();
Edition edition_of(const std::string& game_dir);
std::vector<std::string> log_head(const Edition& edition);

// "re-silver <version>", "System: ...", "Edition: ..." for the game folder game_dir (UTF-8).
std::vector<std::string> log_head(const std::string& game_dir);

}  // namespace silver::setup

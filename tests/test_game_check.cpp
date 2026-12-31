// The check of the game folder that setup and launcher share (setup/game_check.h), on every system. The Windows-only
// parts of the setup are in test_setup.cpp.
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "game_check.h"
#include "widen.h"

using namespace silver::setup;
using silver::join_path;
using silver::test::check;
using silver::test::widen;

namespace {

void write(const std::string& path, const std::string& text) {
    silver::write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

}  // namespace

// A copy of the game may spell its files in any case, and Linux tells them apart.
SILVER_TEST(setup_check_missing_and_any_case) {
    const std::string dir = join_path(silver::executable_dir(), "test_game_check");
    const std::vector<std::string> folders = {"", "Silver", "Silver/Levels", "Silver/Levels/Global",
                                              "Silver/Levels/Global/Global"};
    const std::vector<std::string> files = {"Fixed.pal", "Silver/Levels/Menu.raw",
                                            "Silver/Levels/Global/Global/Global.eng"};
    for (const std::string& folder : folders) silver::make_dirs(join_path(dir, folder));
    GameCheck c = check_game_dir(widen(dir));
    check(c.state == GameState::Missing && c.missing == L"fixed.pal", "folder without game data: no fixed.pal");

    for (const std::string& file : files) write(join_path(dir, file), "x");
    c = check_game_dir(widen(dir));
    check(c.state == GameState::Unknown && c.version.empty(), "other files: found, version not known");

    for (const std::string& file : files) silver::remove_file(join_path(dir, file));
    for (size_t i = folders.size(); i > 0; --i) silver::remove_dir(join_path(dir, folders[i - 1]));
}

// Every known version counts (German, English, Russian), so that the suite runs against all data.
SILVER_TEST_DATA(setup_game_check) {
    const GameCheck c = check_game_dir(widen(game_dir));
    std::printf("   version: %ls\n", c.version.c_str());
    check(c.state == GameState::Known && c.version.rfind(L"GOG 1.23 ", 0) == 0,
          "game folder recognised as GOG 1.23 (silver.exe " + c.exe_sha256 + ", global.eng " + c.text_sha256 + ")");
}

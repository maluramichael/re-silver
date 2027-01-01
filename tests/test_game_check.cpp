// The check of the game folder that setup and launcher share (setup/game_check.h), on every system. The Windows-only
// parts of the setup are in test_setup.cpp.
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "game_check.h"
#include "re/sha256.h"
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

// check_game_dir names the edition by the SHA-256 of silver.exe and global.eng (anvil re/sha256.h). Anvil's own cases
// (sha256_known_vectors, sha256_of_a_file) hash 0, 3 and 1000000 bytes, which leave 0 or 3 bytes in the last block.
// A remainder of 56 to 63 bytes leaves room for the 0x80 but not for the 8-byte length, which then needs a further
// block: 56 letters, FIPS 180-2, second example.
SILVER_TEST(setup_sha256) {
    const std::string path = join_path(silver::executable_dir(), "test_sha256.bin");
    write(path, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
    check(re::sha256_file(path) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
          "SHA-256 of 56 letters, padding in a second block");
    silver::remove_file(path);
}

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

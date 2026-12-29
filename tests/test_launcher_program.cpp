// The built launcher beside the test program, macOS and Linux (tests/CMakeLists.txt): it starts, draws itself, refuses
// Play without game data and starts the game with what was chosen. Always unattended: no window, no sound, and the
// player's ini files are neither read nor written.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "re/launcher/system.h"

using silver::path_join;
using silver::test::check;

namespace {

constexpr int kOk = 0, kNoGameData = 3;  // exit codes of the launcher (anvil docs/launcher.md)

// Its exit code, -1 if it did not start or hung.
int run_launcher(std::vector<std::string> args) {
    re::launcher::Run start;
    start.exe = path_join(silver::exe_directory(), "re-silver-launcher");
    args.insert(args.begin(), "-background");
    start.args = args;
    start.capture = true;
    start.timeout_ms = 300000;  // a loaded machine takes long for a program that needs a second when idle
    const re::launcher::RunResult result = re::launcher::run(start);
    std::string line;
    for (const std::string& arg : args) line += " " + arg;
    std::printf("   re-silver-launcher%s: exit %d %s%s\n", line.c_str(), result.exit_code, result.error.c_str(),
                result.output.c_str());
    return result.started && !result.timed_out ? result.exit_code : -1;
}

// The launcher runs the game in its own folder, so a relative game folder would not be found.
std::string absolute(const std::string& path) {
    char* full = realpath(path.c_str(), nullptr);
    const std::string out = full ? full : path;
    std::free(full);
    return out;
}

}  // namespace

SILVER_TEST(launcher_program_starts) {
    const std::string picture = path_join(silver::exe_directory(), "test_launcher.png");
    silver::remove_file(picture);
    check(run_launcher({"-tab", "picture", "-shot", picture}) == kOk, "the launcher ends well");
    uint64_t size = 0;
    check(silver::file_size(picture, size) && size > 20000, "a picture of its window");
    silver::remove_file(picture);
    check(run_launcher({"-play", "-data", "/nonexistent"}) == kNoGameData, "Play without game data is refused");
}

SILVER_TEST_DATA(launcher_program_plays) {
    check(run_launcher({"-play", "-data", absolute(game_dir), "-set", "quit=3"}) == kOk,
          "Play starts the game, and it ends by the chosen switch");
}

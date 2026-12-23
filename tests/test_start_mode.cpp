// Game or viewer (engine/platform/start_mode): what silver.exe starts for a command line.
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "platform/start_mode.h"

using namespace silver;
using silver::test::check;

namespace {

using Args = std::vector<std::string>;

// Options a parser in app/ compares its argument with: a == "-name".
std::set<std::string> parsed_options(const std::string& file) {
    const std::vector<uint8_t> bytes = read_file(std::string(SILVER_SOURCE_DIR) + "/app/" + file);
    const std::string text(bytes.begin(), bytes.end()), mark = "a == \"-";
    std::set<std::string> out;
    for (size_t p = text.find(mark); p != std::string::npos; p = text.find(mark, p + 1)) {
        const size_t from = p + mark.size() - 1;
        out.insert(text.substr(from, text.find('"', from) - from));
    }
    return out;
}

Args with_data(const Args& args) {
    Args out = {"-data", "C:\\GOG Games\\Silver"};
    out.insert(out.end(), args.begin(), args.end());
    return out;
}

}  // namespace

SILVER_TEST(start_mode_game_options) {
    const Args lines[] = {{},
                          {"-mute"},
                          {"-scale", "2"},
                          {"-res", "1920x1080"},
                          {"-output", "d3d9"},
                          {"-sharp", "auto"},
                          {"-saves", "D:\\saves"},
                          {"-ini", "D:\\silver.ini"},
                          {"-skipintro"},
                          {"-no-intro"},
                          {"-playintro"},
                          {"-controls", "modern"},
                          {"-background"},
                          {"-mute", "-shot", "a.bmp", "-quit", "3"}};
    for (const Args& line : lines) {
        const std::string name = line.empty() ? "(none)" : line[0];
        check(starts_game(line), name + " alone starts the game");
        check(starts_game(with_data(line)), name + " with -data starts the game");
    }
}

SILVER_TEST(start_mode_viewers) {
    const Args lines[] = {{"-room", "gno/boilarea"},
                          {"-model", "chars/david/david.chr"},
                          {"-video", "intro/silver2.smk"},
                          {"-raw", "levels/menu.raw"},
                          {"-menu"},
                          {"-gamedata", "items"},
                          {"-scale", "2", "-room", "gno/boilarea", "-shot", "a.bmp"}};
    for (const Args& line : lines) {
        check(!starts_game(line), line[0] + " alone starts the viewer");
        check(!starts_game(with_data(line)), line[0] + " with -data starts the viewer");
    }
    check(starts_game({"-shell", "-room", "gno/boilarea"}) && starts_game({"-game", "gno/boilarea", "-mute"}) &&
              starts_game({"-load", "a.sav"}),
          "-shell, -game and -load always start the game");
}

SILVER_TEST(start_mode_knows_all_viewer_options) {
    const std::set<std::string> game = parsed_options("game_shell.cpp");
    check(game.count("-mute") && game.count("-scale"), "options of the game read from app/game_shell.cpp");
    std::string wrong;
    size_t viewer_only = 0;
    for (const char* file : {"main.cpp", "ui_views.cpp", "gamedata_view.cpp"})
        for (const std::string& option : parsed_options(file)) {
            if (game.count(option)) continue;
            ++viewer_only;
            if (starts_game({option})) wrong += " " + option;
        }
    check(viewer_only > 25 && wrong.empty(), "every option only a viewer reads starts the viewer:" + wrong);
    for (const std::string& option : game)
        if (!starts_game({option})) wrong += " " + option;
    check(wrong.empty(), "every option of the game starts the game:" + wrong);
}

SILVER_TEST(start_mode_hides_window) {
    for (const char* option : {"-background", "-headless"})
        check(hides_window({"-shell", option}, nullptr) && hides_window({"-shell", option}, "0"),
              std::string(option) + " always runs without a window");
    for (const char* option : {"-shot", "-quit", "-quit-tick", "-input", "-showcase-record"})
        check(hides_window({option, "7"}, nullptr) && hides_window({option, "7"}, "") &&
                  !hides_window({option, "7"}, "0"),
              std::string(option) + " hides the window unless SILVER_BACKGROUND is 0");
    check(!hides_window({}, nullptr) && !hides_window({"-shell", "-mute", "-speed", "4"}, nullptr),
          "a normal start has a window");
}

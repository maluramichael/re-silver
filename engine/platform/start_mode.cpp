#include "platform/start_mode.h"

#include <algorithm>
#include <iterator>

namespace silver {

namespace {

// Every option that only a viewer understands. The test start_mode_knows_all_viewer_options compares the list with the
// parsers in app/.
constexpr const char* kViewerOptions[] = {
    // app/main.cpp
    "-room", "-raw", "-sprite", "-model", "-anim", "-model-yaw", "-overlay", "-scroll", "-sound", "-music", "-video",
    "-video-dir", "-video-start", "-loop", "-no-room", "-actor", "-nav", "-nav-path", "-nav-exit", "-script-trace",
    // app/ui_views.cpp
    "-menu", "-menu-page", "-ui-demo", "-ui-page", "-ui-steps", "-dialog", "-font", "-map", "-mouse",
    // app/gamedata_view.cpp
    "-gamedata", "-gamedata-anim-s", "-gamedata-sheet", "-gamedata-page"};

bool is_viewer_option(const std::string& a) {
    return std::find(std::begin(kViewerOptions), std::end(kViewerOptions), a) != std::end(kViewerOptions);
}

}  // namespace

bool starts_game(const std::vector<std::string>& args) {
    for (const std::string& a : args)
        if (a == "-shell" || a == "-game" || a == "-load") return true;
    return std::none_of(args.begin(), args.end(), is_viewer_option);
}

}  // namespace silver

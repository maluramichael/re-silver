#include "start_options.h"

#include <algorithm>

#include "assets/game_data.h"
#include "assets/image.h"
#include "core/file.h"
#include "core/log.h"
#include "core/player_files.h"
#include "game/game_session.h"
#include "gamedata/game_database.h"
#include "log_head.h"
#include "ui/ui_assets.h"

namespace silver {
namespace {

int report_game_data(const std::string& path) {
    const setup::Edition edition = setup::edition_of(path);
    if (!edition.found) {
        write_cli_line(edition.text);
        return kExitNoGame;
    }

    try {
        const GameData data(path);
        const ui::UiAssets assets(data);
        assets.sprites("mouse");
        const auto menu = read_file(data.path("levels/menu.raw"));
        parse_raw({menu.data(), menu.size()});
        for (const char* room : {game::GameSession::kNewGameRoom, game::GameSession::kHomeRoom}) {
            const std::string pak = data.room_pak(room);
            if (!file_exists(pak)) throw std::runtime_error("missing " + pak);
        }
        load_game_database(data);
    } catch (const std::runtime_error& e) {
        std::string detail = e.what();
        std::replace(detail.begin(), detail.end(), '\r', ' ');
        std::replace(detail.begin(), detail.end(), '\n', ' ');
        write_cli_line("incomplete: " + detail);
        return kExitNoGame;
    }
    write_cli_line(edition.text);
    return kExitOk;
}

}  // namespace

std::string option_path(const std::string& option, std::string value) {
    if (value.empty() || value.front() == '-') throw BadOption("Missing path after " + option);
    return value;
}

void open_start_log(const std::string& path) {
    if (!path.empty() && !make_dirs(re::parent_dir(path)))
        throw std::runtime_error("Cannot create log folder: " + path);
    log_open(path.empty() ? player_files().log() : path);
    if (!path.empty() && !re::file_exists(path)) throw std::runtime_error("Cannot open log: " + path);
}

std::optional<int> run_start_query(const std::vector<std::string>& args) {
    if (args.empty()) return std::nullopt;
    if (args.front() == "-version") {
        if (args.size() != 1) throw BadOption("Usage: -version");
        write_cli_line(setup::version_line());
        return kExitOk;
    }
    if (args.front() == "-check") {
        if (args.size() != 3 || args[1] != "-data") throw BadOption("Usage: -check -data <folder>");
        return report_game_data(option_path("-data", args[2]));
    }
    return std::nullopt;
}

}  // namespace silver

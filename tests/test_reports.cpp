// One case per kind of report players send, under the name every rebuild uses (re-playbook chapter 57). A file is taken
// away through the overlay of GameData, never on disk. Filter: report_
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "audio/audio_device.h"
#include "check.h"
#include "core/file.h"
#include "core/log.h"
#include "game/game_audio.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game_check.h"
#include "log_head.h"
#include "mods/mod_set.h"
#include "ui/ui_assets.h"
#include "widen.h"

using namespace silver;
using silver::test::check;
using silver::test::widen;

namespace {

void write_text(const std::string& path, const std::string& text) {
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

// A folder like the original's, with the files check_game_dir asks for, below the test program.
struct FakeGame {
    std::string dir;
    std::vector<std::string> folders;
    std::vector<std::string> files;

    explicit FakeGame(const std::string& name) : dir(path_join(exe_directory(), name)) {
        const std::string levels = path_join(path_join(dir, "silver"), "levels");
        folders = {dir, path_join(dir, "silver"), levels, path_join(levels, "global"),
                   path_join(path_join(levels, "global"), "global")};
        for (const std::string& folder : folders) make_directory(folder);
        for (const std::string& file :
             {path_join(dir, "fixed.pal"), path_join(levels, "menu.raw"), path_join(folders.back(), "global.eng")}) {
            write_text(file, "x");
            files.push_back(file);
        }
    }
    ~FakeGame() {
        for (const std::string& file : files) remove_file(file);
        for (size_t i = folders.size(); i > 0; --i) remove_directory(folders[i - 1]);
    }
    FakeGame(const FakeGame&) = delete;
    FakeGame& operator=(const FakeGame&) = delete;
    FakeGame(FakeGame&&) = delete;
    FakeGame& operator=(FakeGame&&) = delete;
};

// A GameData on the real game folder that lacks one file, by the name relative to the game folder.
GameData without_file(const std::string& game_dir, const std::string& rel, const std::string& name) {
    GameData data(game_dir);
    data.set_overlay({{overlay_key(rel), path_join(path_join(exe_directory(), "report_gone"), name)}});
    return data;
}

}  // namespace

// Portable: settings, saves and mods lie beside the program (the zip of the release holds no more than the programs).
SILVER_TEST(report_portable_files_beside_program) {
    const std::string here = exe_directory();
    check(game::default_settings_path() == path_join(here, "silver.ini"), "silver.ini lies beside the program");
    check(game::SaveStore::default_dir() == path_join(here, "saves"), "saves lie beside the program");
    check(mods::default_mods_dir() == path_join(here, "mods"), "mods lie beside the program");
}

#ifdef _WIN32
// Portable: the program lies inside the original's folder, so it needs neither -data nor a registry entry.
SILVER_TEST(report_portable_game_beside_program) {
    const FakeGame game("test_report_portable");
    const std::wstring dir = widen(game.dir);
    check(setup::pick_game_dir(dir, L"") == dir, "the folder of the program is the game folder");
}
#endif

// Another edition: a file that only some releases have never stops the start, the log names it.
SILVER_TEST_DATA(report_other_edition_missing_file) {
    const std::string log = path_join(exe_directory(), "test_report_edition.log");
    log_open(log);
    {
        const GameData data = without_file(game_dir, "silver/sound/sfxdefs.sct", "sfxdefs.sct");
        AudioDevice device(nullptr, data, Mixer::kDefaultRate, AudioTarget::Offline);
        const game::GameAudio audio(device, data);
        const GameData sound = without_file(game_dir, "silver/sound/hoot.wav", "hoot.wav");
        AudioDevice other(nullptr, sound, Mixer::kDefaultRate, AudioTarget::Offline);
        check(other.play("sound/hoot.wav") == 0, "the missing sound is left out");
    }
    log_open("");
    const std::vector<uint8_t> raw = read_file(log);
    const std::string text(raw.begin(), raw.end());
    check(contains(text, "sfxdefs.sct"), "the log names the missing sound table");
    check(contains(text, "hoot.wav"), "the log names the missing sound");
    remove_file(log);
}

// Another edition: a file that is really needed gives one message with its name.
SILVER_TEST_DATA(report_other_edition_needed_file) {
    const GameData data = without_file(game_dir, "fixed.pal", "fixed.pal");
    std::string message;
    try {
        const ui::UiAssets assets(data);
    } catch (const std::exception& e) {
        message = e.what();
    }
    check(contains(message, "fixed.pal"), "the message names the missing file: " + message);
}

// Folder names with umlaut, Cyrillic and space, for the game folder and the folder of the program.
SILVER_TEST(report_folder_names_cyrillic_and_space) {
    const std::string name = "test_report M\xC3\xBCller \xD0\x96\xD1\x83\xD0\xBA";  // Müller Жук
    const FakeGame game(name);
    const setup::GameCheck c = setup::check_game_dir(widen(game.dir));
    check(c.state == setup::GameState::Unknown, "the game folder is found");
    check(read_file(GameData(game.dir).fixed_palette()).size() == 1, "a game file is read from it");

    const std::string ini = path_join(game.dir, "silver.ini");
    game::Settings settings;
    settings.brightness = 70;
    game::save_settings(ini, settings);
    check(game::load_settings(ini) == settings, "silver.ini is written and read there");
#ifdef _WIN32
    const std::wstring program = widen(game.dir);
    check(setup::write_launcher_game(program, program) && setup::read_launcher_game(program) == program,
          "launcher.ini beside the program keeps the folder");
    remove_file(path_join(game.dir, "launcher.ini"));
#endif
    remove_file(ini);
}

// A log that ends early still tells version, system and release.
SILVER_TEST(report_start_failure_log) {
    const std::string none = path_join(exe_directory(), "test_report_no_game");
    std::vector<std::string> head = setup::log_head(none);
    check(head.size() == 3 && head[0].rfind("re-silver ", 0) == 0 && head[0].size() > 10, "version first");
    check(head[1].rfind("System: ", 0) == 0 && head[1].size() > 10, "then the system: " + head[1]);
    check(head[2] == "Edition: no game data (missing fixed.pal)", "no game: " + head[2]);
    const FakeGame game("test_report_unknown_game");
    head = setup::log_head(game.dir);
    check(head[2].rfind("Edition: unknown (silver.exe missing, global.eng ", 0) == 0, "other files: " + head[2]);
}

SILVER_TEST_DATA(report_start_failure_log_edition) {
    const std::vector<std::string> head = setup::log_head(game_dir);
    check(head.size() == 3 && head[2].rfind("Edition: GOG 1.23 ", 0) == 0, "the release is named: " + head.back());
}

// One case per kind of report players send, under the name every rebuild uses (re-playbook chapter 57). A file is taken
// away through the overlay of GameData, never on disk. Filter: report_
#include <regex>
#include <string>
#include <vector>

#include <re/user_dir.h>

#include "assets/game_data.h"
#include "audio/audio_device.h"
#include "check.h"
#include "core/file.h"
#include "core/log.h"
#include "core/player_files.h"
#include "game/game_audio.h"
#include "game/game_session.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game_check.h"
#include "log_head.h"
#include "mods/mod_set.h"
#include "platform/clock.h"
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

    explicit FakeGame(const std::string& name) : dir(join_path(executable_dir(), name)) {
        const std::string levels = join_path(join_path(dir, "silver"), "levels");
        folders = {dir, join_path(dir, "silver"), levels, join_path(levels, "global"),
                   join_path(join_path(levels, "global"), "global")};
        for (const std::string& folder : folders) make_dirs(folder);
        for (const std::string& file :
             {join_path(dir, "fixed.pal"), join_path(levels, "menu.raw"), join_path(folders.back(), "global.eng")}) {
            write_text(file, "x");
            files.push_back(file);
        }
    }
    ~FakeGame() {
        for (const std::string& file : files) remove_file(file);
        for (size_t i = folders.size(); i > 0; --i) remove_dir(folders[i - 1]);
    }
    FakeGame(const FakeGame&) = delete;
    FakeGame& operator=(const FakeGame&) = delete;
    FakeGame(FakeGame&&) = delete;
    FakeGame& operator=(FakeGame&&) = delete;
};

// A GameData on the real game folder that lacks one file, by the name relative to the game folder.
GameData without_file(const std::string& game_dir, const std::string& rel, const std::string& name) {
    GameData data(game_dir);
    data.set_overlay({{overlay_key(rel), join_path(join_path(executable_dir(), "report_gone"), name)}});
    return data;
}

// All files below a folder of the source tree, as paths relative to the tree.
void collect(const std::string& dir, std::vector<std::string>& files) {
    for (const DirEntry& e : list_directory(join_path(SILVER_SOURCE_DIR, dir))) {
        if (e.is_directory)
            collect(dir + "/" + e.name, files);
        else
            files.push_back(dir + "/" + e.name);
    }
}

std::string source(const std::string& file) {
    const std::vector<uint8_t> raw = read_file(join_path(SILVER_SOURCE_DIR, file));
    return {raw.begin(), raw.end()};
}

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The C++ files of the four program folders, comments cut off at //.
std::vector<std::pair<std::string, std::string>> program_sources() {
    std::vector<std::string> files;
    for (const char* dir : {"engine", "app", "launcher", "setup"}) collect(dir, files);
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& file : files)
        if (ends_with(file, ".cpp") || ends_with(file, ".h") || ends_with(file, ".inl"))
            out.emplace_back(file, source(file));
    return out;
}

std::string without_line_comments(const std::string& text) {
    std::string out;
    for (size_t start = 0, end = 0; end != std::string::npos; start = end + 1) {
        end = text.find('\n', start);
        const std::string line = text.substr(start, end == std::string::npos ? end : end - start);
        out += line.substr(0, line.find("//")) + "\n";
    }
    return out;
}

// Byte tables with more than 256 numbers need a comment above that names them as a constant of a format.
std::vector<int> unexplained_byte_tables(const std::string& text) {
    static const std::regex table(
        R"(\b(uint8_t|int8_t|unsigned char|char|BYTE)\b[^;(){}]*(\[[^\]]*\]|>\s*\w+)\s*=?\s*\{)");
    static const std::regex number(R"(\b(0x[0-9a-fA-F]+|[0-9]+)\b)");
    std::vector<int> lines;
    if (std::count(text.begin(), text.end(), ',') < 256) return lines;  // too short for such a table
    for (auto it = std::sregex_iterator(text.begin(), text.end(), table); it != std::sregex_iterator(); ++it) {
        const size_t start = size_t(it->position()), open = start + size_t(it->length()) - 1;
        size_t end = open;
        for (int depth = 0; end < text.size(); ++end) {
            depth += text[end] == '{' ? 1 : text[end] == '}' ? -1 : 0;
            if (depth == 0) break;
        }
        const auto first = text.begin() + ptrdiff_t(open), last = text.begin() + ptrdiff_t(end);
        if (std::distance(std::sregex_iterator(first, last, number), std::sregex_iterator()) <= 256) continue;
        size_t above = start;
        for (int i = 0; i < 6 && above > 0; ++i) {
            const size_t previous = text.rfind('\n', above - 1);
            above = previous == std::string::npos ? 0 : previous;
        }
        const std::string before = text.substr(above, start - above);
        if (before.find("//") == std::string::npos || before.find("format") == std::string::npos)
            lines.push_back(int(std::count(text.begin(), text.begin() + ptrdiff_t(start), '\n')) + 1);
    }
    return lines;
}

}  // namespace

// Player report: the game stutters or stands still after weeks without a restart. The loop works with differences of
// two clock readings, and no float holds a time since the start of the system.
SILVER_TEST(report_long_uptime) {
    const auto ticks_of_ten_seconds = [](double since_start) {
        re::Timeline clock(game::kTicksPerSecond, 10);
        int ticks = 0;
        double last = since_start;
        for (int frame = 1; frame <= 600; ++frame) {
            const double now = since_start + frame / 60.0;
            ticks += frame_ticks(clock, last, now);
            last = now;
        }
        return ticks;
    };
    const double day = 86400;
    const int at_start = ticks_of_ten_seconds(0);
    check(at_start == int(10 * game::kTicksPerSecond), "ten seconds of frames: " + std::to_string(at_start));
    check(ticks_of_ten_seconds(28 * day) == at_start, "the same after 28 days");
    check(ticks_of_ten_seconds(4294967.296 - 5) == at_start, "the same across 49.7 days");
    check(seconds_between(0xFFFFFF00u, 0x00000100u) == 0.512, "tick_ms wraps after 49.7 days, the difference holds");

    static const std::regex narrow(R"(\bfloat\b[^;\n]*\b(now_seconds|tick_ms|wall_now)\s*\()");
    for (const auto& [file, text] : program_sources())
        if (contains(text, "float"))
            check(!std::regex_search(without_line_comments(text), narrow), file + ": no time since start in a float");
}

// Player report: a rebuild must hold nothing of the original. No machine code, no large unexplained tables, every
// picture listed with its origin (docs/herkunft.md), and the setup writes only what it brought itself.
SILVER_TEST(report_no_original_content) {
    const std::string long_table = "const uint8_t kT[] = {" + std::string(257 * 2, ' ') + "};";
    std::string numbers = "const uint8_t kT[] = {";
    for (int i = 0; i < 257; ++i) numbers += "1,";
    check(unexplained_byte_tables(long_table).empty() && unexplained_byte_tables(numbers + "};").size() == 1 &&
              unexplained_byte_tables("// A constant of the file format.\n" + numbers + "};").empty(),
          "the table scan finds a long table without its source");

    static const std::regex machine(R"(\b(__asm|_asm|__emit|_emit)\b)");
    size_t files = 0;
    for (const auto& [file, text] : program_sources()) {
        ++files;
        if (contains(text, "asm") || contains(text, "emit"))
            check(!std::regex_search(without_line_comments(text), machine), file + ": no machine code");
        for (const int line : unexplained_byte_tables(text))
            check(false, file + ":" + std::to_string(line) + " byte table without its source");
    }
    check(files > 100, "the sources were read: " + std::to_string(files));

    const std::string origins = source("docs/herkunft.md");
    std::vector<std::string> pictures;
    for (const char* dir : {"app", "launcher", "setup", "docs"}) collect(dir, pictures);
    for (const std::string& file : pictures)
        for (const char* type : {".png", ".jpg", ".jpeg", ".ico", ".bmp", ".gif", ".webp"})
            if (ends_with(file, type))
                check(contains(origins, "`" + file + "`"), file + ": listed in docs/herkunft.md");

    // The shared setup packs only our targets and the two licence files.
    const std::string setup = source("setup/CMakeLists.txt");
    check(
        contains(setup, "ENGINE silver ENGINE_NAME re-silver.exe") &&
            contains(setup, "LAUNCHER re_silver_launcher LAUNCHER_NAME re-silver-launcher.exe") &&
            std::regex_search(
                setup,
                std::regex(
                    R"re(FILES "\$\{PROJECT_SOURCE_DIR\}/LICENSE=LICENSE\.txt" "\$\{PROJECT_SOURCE_DIR\}/NOTICE=NOTICE\.txt"\s+ICON)re")),
        "setup payload is the engine, launcher and licences");
    const std::string installer = without_line_comments(source("setup/setup.cpp"));
    check(contains(installer, R"(spec.remove = {"silver.log"};)") && !contains(installer, "spec.after_uninstall"),
          "uninstall removes only the packed files and the log");
}

SILVER_TEST(report_folder_names_no_write_rights) {
    const std::string program = "program";
    const std::string user = "user";
    for (const bool writable : {true, false}) {
        const std::string& expected = writable ? program : user;
        const PlayerFiles files{re::choose_data_dir(program, user, writable)};
        check(files.settings() == join_path(expected, "silver.ini"), "settings follow the selected folder");
        check(files.saves() == join_path(expected, "saves"), "saves follow the selected folder");
        check(files.log() == join_path(expected, "silver.log"), "log follows the selected folder");
        check(files.mods() == join_path(expected, "mods"), "mods follow the selected folder");
    }
}

// Portable: settings, saves and mods lie beside the program (the zip of the release holds no more than the programs).
SILVER_TEST(report_portable_files_beside_program) {
    const std::string here = executable_dir();
    check(game::default_settings_path() == join_path(here, "silver.ini"), "silver.ini lies beside the program");
    check(game::SaveStore::default_dir() == join_path(here, "saves"), "saves lie beside the program");
    check(mods::default_mods_dir() == join_path(here, "mods"), "mods lie beside the program");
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
    const std::string log = join_path(executable_dir(), "test_report_edition.log");
    log_open(log);
    {
        const GameData data = without_file(game_dir, "silver/sound/sfxdefs.sct", "sfxdefs.sct");
        AudioDevice device(data, AudioTarget::Offline);
        const game::GameAudio audio(device, data);
        const GameData sound = without_file(game_dir, "silver/sound/hoot.wav", "hoot.wav");
        AudioDevice other(sound, AudioTarget::Offline);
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

    const std::string ini = join_path(game.dir, "silver.ini");
    game::Settings settings;
    settings.brightness = 70;
    game::save_settings(ini, settings);
    check(game::load_settings(ini) == settings, "silver.ini is written and read there");
#ifdef _WIN32
    const std::wstring program = widen(game.dir);
    check(setup::write_launcher_game(program, program) && setup::read_launcher_game(program) == program,
          "launcher.ini beside the program keeps the folder");
    remove_file(join_path(game.dir, "launcher.ini"));
#endif
    remove_file(ini);
}

// A log that ends early still tells version, system and release.
SILVER_TEST(report_start_failure_log) {
    const std::string none = join_path(executable_dir(), "test_report_no_game");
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

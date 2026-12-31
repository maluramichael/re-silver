// Paths with characters above ASCII (SIL-5950): user names end up in the install folder. silver_test carries the same
// manifest as the game (app/utf8.manifest). Filter: unicode_path
#include <windows.h>

#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "game/settings.h"
#include "game_check.h"
#include "platform/args.h"
#include "re/launcher/command.h"
#include "re/launcher/system.h"
#include "silver_launcher.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr char kName[] = "test_unicode_M\xC3\xBCller_\xD0\x96\xD1\x83\xD0\xBA";  // Müller, Жук
constexpr wchar_t kWideName[] = L"test_unicode_M\u00FCller_\u0416\u0443\u043A";

std::wstring exe_dir_w() {
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring p = self;
    return p.substr(0, p.find_last_of(L'\\'));
}

void write_text(const std::string& path, const std::string& text) {
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

}  // namespace

SILVER_TEST(unicode_path_settings) {
    check(GetACP() == CP_UTF8, "the ANSI APIs of this process take UTF-8 (Windows 10 1903 or newer)");
    const std::string dir = join_path(executable_dir(), kName);
    make_dirs(dir);
    const std::string ini = join_path(dir, "silver.ini");
    Settings s;
    s.brightness = 70;
    save_settings(ini, s);
    check(load_settings(ini) == s, "silver.ini is read back from a folder with umlaut and Cyrillic letters");
    const std::wstring wide = exe_dir_w() + L"\\" + kWideName;
    check(GetFileAttributesW((wide + L"\\silver.ini").c_str()) != INVALID_FILE_ATTRIBUTES,
          "the folder carries exactly these letters, no question marks");
    remove_file(ini);
    remove_dir(dir);
}

SILVER_TEST(unicode_path_launcher_ini) {
    const std::wstring dir = exe_dir_w() + L"\\" + kWideName;
    const std::string narrow_dir = join_path(executable_dir(), kName);
    make_dirs(narrow_dir);
    write_text(join_path(narrow_dir, "fixed.pal"), "x");
    const std::wstring ini = dir + L"\\launcher.ini";
    DeleteFileW(ini.c_str());
    const auto stored = [&] { return setup::read_launcher_game(dir); };
    // A launcher that is not unattended, as a player runs it (silver_test itself has SILVER_BACKGROUND=1).
    const std::string background = re::launcher::env_value("SILVER_BACKGROUND");
    re::launcher::set_env("SILVER_BACKGROUND", "");
    const auto run = [&](const std::string& folder) {
        re::launcher::ui::BoxView view(silver::launcher::theme());
        silver::launcher::Launcher box(silver::launcher::info(), view);
        view.attach(box);
        box.start(narrow_dir, {});
        if (!folder.empty()) check(box.set("game_dir", folder) && box.save(), "launcher.ini is written");
    };
    run(narrow_dir);
    check(stored() == dir, "the game folder survives launcher.ini");
    // The engine started without -data reads the folder from launcher.ini next to it.
    const std::wstring app = dir + L"\\app";
    CreateDirectoryW(app.c_str(), nullptr);
    check(setup::write_launcher_game(app, dir) && setup::read_launcher_game(app) == dir, "a new launcher.ini");
    write_text(join_path(narrow_dir, "app/launcher.ini"), std::string("\xFF\xFE", 2));
    check(setup::write_launcher_game(app, dir) && setup::read_launcher_game(app) == dir, "a UTF-16 one (0.15.0)");
    CopyFileW(ini.c_str(), (app + L"\\launcher.ini").c_str(), FALSE);
    check(setup::pick_game_dir(app, L"") == dir, "the engine finds the game folder through launcher.ini");
    DeleteFileW((app + L"\\launcher.ini").c_str());
    RemoveDirectoryW(app.c_str());

    // An older launcher wrote the file in the code page of the system: umlauts must survive the update.
    wchar_t expected[64] = {};
    DWORD cp = 0;
    GetLocaleInfoW(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                   reinterpret_cast<LPWSTR>(&cp), sizeof(cp) / sizeof(wchar_t));
    MultiByteToWideChar(cp, 0, "C:\\M\xFCller", -1, expected, 64);
    write_text(join_path(narrow_dir, "launcher.ini"), "[launcher]\r\ngame=C:\\M\xFCller\r\n");
    run("");
    check(stored() == expected, "an ANSI launcher.ini of 0.14.0 is converted and keeps its value");
    re::launcher::set_env("SILVER_BACKGROUND", background);

    DeleteFileW(ini.c_str());
    DeleteFileW((dir + L"\\fixed.pal").c_str());
    RemoveDirectoryW(dir.c_str());
}

SILVER_TEST(unicode_path_command_line) {
    const std::string dir = join_path(executable_dir(), kName);
    make_dirs(dir);
    write_text(join_path(dir, "fixed.pal"), "x");
    // The launcher's quoting and Windows' splitting of a whole line: what the engine gets as arguments.
    const std::vector<std::string> args = re::launcher::split_command_line("-data \"" + dir + "\" -quit 1");
    check(args.size() == 4 && args[0] == "-data" && args[1] == dir, "the folder after -data is parsed unchanged");
    check(args.size() > 1 && file_exists(join_path(args[1], "fixed.pal")), "the file functions find the game there");
    remove_file(join_path(dir, "fixed.pal"));
    remove_dir(dir);
}

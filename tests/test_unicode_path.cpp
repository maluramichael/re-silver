// Paths with characters above ASCII (SIL-5950): user names end up in the install folder. silver_test carries the same
// manifest as the game (app/utf8.manifest). Filter: unicode_path
#include <windows.h>

#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "game/settings.h"
#include "game_check.h"
#include "launcher_logic.h"

using namespace silver;
using namespace silver::game;
using namespace silver::launcher;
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
    const std::string dir = path_join(exe_directory(), kName);
    make_directory(dir);
    const std::string ini = path_join(dir, "silver.ini");
    Settings s;
    s.brightness = 70;
    save_settings(ini, s);
    check(load_settings(ini) == s, "silver.ini is read back from a folder with umlaut and Cyrillic letters");
    const std::wstring wide = exe_dir_w() + L"\\" + kWideName;
    check(GetFileAttributesW((wide + L"\\silver.ini").c_str()) != INVALID_FILE_ATTRIBUTES,
          "the folder carries exactly these letters, no question marks");
    remove_file(ini);
    remove_directory(dir);
}

SILVER_TEST(unicode_path_launcher_ini) {
    const std::wstring dir = exe_dir_w() + L"\\" + kWideName;
    const std::string narrow_dir = path_join(exe_directory(), kName);
    CreateDirectoryW(dir.c_str(), nullptr);
    write_text(path_join(narrow_dir, "fixed.pal"), "x");
    const std::wstring ini = dir + L"\\launcher.ini";
    DeleteFileW(ini.c_str());
    Prefs p;
    p.game_dir = dir;
    check(write_ini(ini, p), "launcher.ini is written");
    Prefs q;
    read_ini(ini, q);
    check(q.game_dir == dir, "the game folder survives launcher.ini");
    // The engine started without -data reads the folder from launcher.ini next to it.
    const std::wstring app = dir + L"\\app";
    CreateDirectoryW(app.c_str(), nullptr);
    write_ini(app + L"\\launcher.ini", p);
    check(setup::pick_game_dir(app, L"") == dir, "the engine finds the game folder through launcher.ini");
    DeleteFileW((app + L"\\launcher.ini").c_str());
    RemoveDirectoryW(app.c_str());

    // An older launcher wrote the file in the code page of the system: umlauts must survive the update.
    const char* const old = "[launcher]\r\ngame=C:\\M\xFCller\r\n";
    wchar_t expected[64] = {};
    DWORD cp = 0;
    GetLocaleInfoW(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                   reinterpret_cast<LPWSTR>(&cp), sizeof(cp) / sizeof(wchar_t));
    MultiByteToWideChar(cp, 0, "C:\\M\xFCller", -1, expected, 64);
    write_text(path_join(narrow_dir, "launcher.ini"), old);
    Prefs before;
    read_ini(ini, before);
    check(before.game_dir == expected, "an ANSI launcher.ini is read");
    write_ini(ini, before);
    Prefs after;
    read_ini(ini, after);
    check(after.game_dir == expected, "and keeps its value after saving");

    DeleteFileW(ini.c_str());
    DeleteFileW((dir + L"\\fixed.pal").c_str());
    RemoveDirectoryW(dir.c_str());
}

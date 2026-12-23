// Paths with characters above ASCII (SIL-5950): user names end up in the install folder. silver_test carries the same
// manifest as the game (app/utf8.manifest). Filter: unicode_path
#include <windows.h>

#include <cstdio>
#include <string>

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

const char* const kName = "test_unicode_M\xC3\xBCller_\xD0\x96\xD1\x83\xD0\xBA";  // Müller, Жук
const wchar_t* const kWideName = L"test_unicode_M\u00FCller_\u0416\u0443\u043A";

std::wstring exe_dir_w() {
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring p = self;
    return p.substr(0, p.find_last_of(L'\\'));
}

void write_bytes(const std::wstring& path, const char* bytes) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    check(f != nullptr, "test file can be written");
    if (!f) return;
    std::fputs(bytes, f);
    std::fclose(f);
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
    CreateDirectoryW(dir.c_str(), nullptr);
    write_bytes(dir + L"\\fixed.pal", "x");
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
    write_bytes(ini, old);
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

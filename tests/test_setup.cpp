// Windows game-folder selection shared by the engine and installer (setup/game_check.h).
// Fassung und Hashes: test_game_check.cpp.
#include <windows.h>

#include <cstdio>
#include <string>

#include "check.h"
#include "game_check.h"

using namespace silver::setup;
using silver::test::check;

namespace {

void write(const std::wstring& path, const char* text) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return;
    std::fputs(text, f);
    std::fclose(f);
}

}  // namespace

// Karte 4030: re-silver.exe ohne -data aus dem Zip oder der Installation (dort liegen keine Spieldaten) nimmt den
// Ordner, den der Launcher in launcher.ini gemerkt hat, sonst die GOG-Installation.
SILVER_TEST(setup_pick_game_dir) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring root = std::wstring(tmp) + L"re-silver-test-pick";
    const std::wstring exe = root + L"\\exe", ini_game = root + L"\\game", gog = root + L"\\gog";
    for (const std::wstring& d : {root, exe, ini_game, gog}) CreateDirectoryW(d.c_str(), nullptr);
    write(gog + L"\\fixed.pal", "x");

    check(pick_game_dir(exe, L"") == exe, "nichts gefunden: Ordner der Exe, die Fehlermeldung nennt ihn");
    check(pick_game_dir(exe, gog) == gog, "ohne launcher.ini: GOG");
    write(exe + L"\\launcher.ini", "[launcher]\r\n");
    WritePrivateProfileStringW(L"launcher", L"game", ini_game.c_str(), (exe + L"\\launcher.ini").c_str());
    check(pick_game_dir(exe, gog) == gog, "Ordner aus launcher.ini ohne Spieldaten zählt nicht");
    write(ini_game + L"\\fixed.pal", "x");
    check(pick_game_dir(exe, gog) == ini_game, "Ordner aus launcher.ini geht vor GOG");
    write(exe + L"\\fixed.pal", "x");
    check(pick_game_dir(exe, gog) == exe, "Spieldaten neben der Exe gehen vor");

    for (const std::wstring& f :
         {exe + L"\\fixed.pal", exe + L"\\launcher.ini", ini_game + L"\\fixed.pal", gog + L"\\fixed.pal"})
        DeleteFileW(f.c_str());
    for (const std::wstring& d : {exe, ini_game, gog, root}) RemoveDirectoryW(d.c_str());
}

// SIL-7791: the setup writes the game folder, the engine reads it back.
SILVER_TEST(setup_launcher_game_roundtrip) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"re-silver-test-ini";
    CreateDirectoryW(dir.c_str(), nullptr);
    DeleteFileW((dir + L"\\launcher.ini").c_str());

    check(read_launcher_game(dir).empty(), "without launcher.ini: empty");
    const std::wstring game = L"E:\\Spiele\\M\u00fcller Silver";
    check(write_launcher_game(dir, game), "write");
    check(read_launcher_game(dir) == game, "umlaut and space survive");

    DeleteFileW((dir + L"\\launcher.ini").c_str());
    RemoveDirectoryW(dir.c_str());
}

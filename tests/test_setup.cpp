// Die Windows-Teile der Prüfung im Setup (setup/game_check.h): Spielordner ohne -data, Zielordner, Selbstlöschen.
// Fassung und Hashes: test_game_check.cpp.
#include <windows.h>

#include <cstdio>
#include <string>

#include "check.h"
#include "game_check.h"
#include "self_delete.h"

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

// Karte 4030: Zielordner des Setups (/dir und Feld im Fenster) muss ein voller Pfad sein.
SILVER_TEST(setup_target_folder_is_full_path) {
    check(is_full_path(L"C:\\Games\\re-silver"), "Laufwerkspfad ist voll");
    check(is_full_path(L"D:/Games"), "auch mit Schrägstrich");
    check(is_full_path(L"\\\\server\\share\\re-silver"), "Netzpfad ist voll");
    check(!is_full_path(L""), "leer ist nicht voll");
    check(!is_full_path(L"re-silver"), "relativer Name ist nicht voll");
    check(!is_full_path(L"C:re-silver"), "Laufwerk ohne Wurzel ist nicht voll");
    check(!is_full_path(L"..\\x"), "relativ mit .. ist nicht voll");
    check(!is_full_path(L"\\Programs\\re-silver"), "ohne Laufwerk (LOCALAPPDATA leer, #3291) ist nicht voll");
}

// Karte 3460: Die Datei ist 4 s gesperrt (wie die laufende Setup-Exe hinter der Abschlussmeldung) und verschwindet
// danach samt Ordner.
SILVER_TEST(setup_self_delete_waits_for_lock) {
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring dir = std::wstring(temp) + L"resilver_del_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring file = dir + L"\\setup.exe";
    HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    check(h != INVALID_HANDLE_VALUE, "Probedatei angelegt");
    check(start_self_delete(file, dir), "Löschprozess gestartet");
    Sleep(4000);
    check(GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES, "gesperrte Datei noch da");
    CloseHandle(h);
    // Bis zu 60 s: das cmd läuft unter Last (Prüf-Build, ASan) mit niedriger Priorität; im Erfolgsfall endet die
    // Schleife früh.
    for (int i = 0; i < 600 && GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) Sleep(100);
    check(GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES, "Datei und Ordner nach dem Ende der Sperre weg");
}

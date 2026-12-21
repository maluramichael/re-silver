// Prüfung der Spielfassung im Setup (setup/game_check.h): SHA256 gegen einen Normwert, echte GOG-Fassung bekannt,
// leerer Ordner ohne Spieldaten, Ordner mit fremden Dateien als unbekannte Fassung.
#include <windows.h>

#include <cstdio>
#include <string>

#include "check.h"
#include "game_check.h"
#include "self_delete.h"

using namespace silver::setup;
using silver::test::check;

namespace {

std::wstring widen(const std::string& s) {
    wchar_t buf[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, buf, MAX_PATH);
    return buf;
}

void write(const std::wstring& path, const char* text) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return;
    std::fputs(text, f);
    std::fclose(f);
}

}  // namespace

SILVER_TEST_DATA(setup_game_check) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"re-silver-test-setup";
    CreateDirectoryW(dir.c_str(), nullptr);

    // SHA256("abc") laut FIPS 180-2, Anhang B.1.
    write(dir + L"\\silver.exe", "abc");
    check(sha256_file(dir + L"\\silver.exe") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA256 von \"abc\" stimmt");

    GameCheck c = check_game_dir(dir);
    check(c.state == GameState::Missing && c.missing == L"fixed.pal", "Ordner ohne Spieldaten: fehlt fixed.pal");

    const wchar_t* sub[] = {L"\\silver", L"\\silver\\levels", L"\\silver\\levels\\global",
                            L"\\silver\\levels\\global\\global"};
    for (const wchar_t* s : sub) CreateDirectoryW((dir + s).c_str(), nullptr);
    write(dir + L"\\fixed.pal", "x");
    write(dir + L"\\silver\\levels\\menu.raw", "x");
    write(dir + L"\\silver\\levels\\global\\global\\global.eng", "x");
    c = check_game_dir(dir);
    check(c.state == GameState::Unknown && c.version.empty(), "fremde Dateien: unbekannte Fassung");

    DeleteFileW((dir + L"\\silver\\levels\\global\\global\\global.eng").c_str());
    DeleteFileW((dir + L"\\silver\\levels\\menu.raw").c_str());
    DeleteFileW((dir + L"\\fixed.pal").c_str());
    DeleteFileW((dir + L"\\silver.exe").c_str());
    for (int i = 3; i >= 0; --i) RemoveDirectoryW((dir + sub[i]).c_str());
    RemoveDirectoryW(dir.c_str());

    c = check_game_dir(widen(game_dir));
    // Jede bekannte Fassung zählt (deutsch, englisch, russisch), damit die Suite gegen alle Daten läuft. Welche es ist,
    // steht in der Ausgabe.
    std::printf("   Fassung: %ls\n", c.version.c_str());
    check(c.state == GameState::Known && c.version.rfind(L"GOG 1.23 ", 0) == 0,
          "Spielverzeichnis als GOG 1.23 erkannt (silver.exe " + c.exe_sha256 + ", global.eng " + c.text_sha256 + ")");
}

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

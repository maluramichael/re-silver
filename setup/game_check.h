#pragma once
// Recognises the player's Silver installation, for re-silver-setup.exe (docs/installer.md) and for the launcher on
// every system (docs/launcher.md). Tests: tests/test_game_check.cpp.
#include <string>

namespace silver::setup {

enum class GameState {
    Missing,  // keine Spieldaten im Ordner (fixed.pal, silver/levels/menu.raw oder global.eng fehlt)
    Known,    // Spieldaten da, Fassung bekannt (Hashes in game_check.cpp)
    Unknown,  // Spieldaten da, Fassung unbekannt: Setup warnt, installiert nur auf Nachfrage
};

struct GameCheck {
    GameState state = GameState::Missing;
    std::wstring version;     // z. B. "GOG 1.23 German", leer wenn unbekannt
    std::wstring missing;     // bei Missing: erste fehlende Datei, relativ zum Ordner
    std::string exe_sha256;   // SHA256 von silver.exe (klein, hex), leer wenn die Datei fehlt
    std::string text_sha256;  // SHA256 von silver/levels/global/global/global.eng
};

GameCheck check_game_dir(const std::wstring& dir);

// SHA-256 of a file in lower case hex, empty if it cannot be read. Windows: CryptoAPI with PROV_RSA_AES, from XP SP3
// on; elsewhere sha256.h.
std::string sha256_file(const std::wstring& path);

// Without a UTF-16 byte order mark the profile API writes an ini in the code page of the process: a game folder outside
// it became "?", and the game (UTF-8, app/utf8.manifest) misread umlauts an older launcher had written. This puts the
// mark in front and converts such a file from the system code page. Write: the file is about to be written, so a
// missing or pure ASCII one gets the mark too. Read: only a file with other bytes is touched.
enum class IniUse { Read, Write };
void make_unicode_ini(const std::wstring& path, IniUse use);

// Ordner einer GOG-Installation aus der Registry (GOG.com\Games\1207659041, "path"), sonst leer.
std::wstring find_gog_dir();

// [launcher] game in the launcher.ini in exe_dir. Reading: empty if nothing is stored. Writing: false if it failed.
std::wstring read_launcher_game(const std::wstring& exe_dir);
bool write_launcher_game(const std::wstring& exe_dir, const std::wstring& game_dir);

// Spielordner für re-silver.exe ohne -data: der Ordner der Exe, wenn dort fixed.pal liegt, sonst "game" aus der
// launcher.ini daneben, sonst gog_dir (find_gog_dir). Passt nichts, bleibt es der Ordner der Exe.
std::wstring pick_game_dir(const std::wstring& exe_dir, const std::wstring& gog_dir);

// Ein Zielordner muss ein voller Pfad sein (Laufwerk "C:\..." oder "\\Server\..."): ein relativer hinge vom Startordner
// des Setups ab.
bool is_full_path(const std::wstring& p);

}  // namespace silver::setup

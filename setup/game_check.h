#pragma once
// Erkennt die Silver-Installation des Spielers für re-silver-setup.exe (docs/installer.md). Nur Windows-API
// (Registry, CryptoAPI), damit Setup und silver_test dieselbe Prüfung benutzen (tests/test_setup.cpp).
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

// SHA256 einer Datei als Hex (klein), leer bei Lesefehler. CryptoAPI mit PROV_RSA_AES, ab XP SP3.
std::string sha256_file(const std::wstring& path);

// Ordner einer GOG-Installation aus der Registry (GOG.com\Games\1207659041, "path"), sonst leer.
std::wstring find_gog_dir();

// Spielordner für re-silver.exe ohne -data: der Ordner der Exe, wenn dort fixed.pal liegt, sonst "game" aus der
// launcher.ini daneben, sonst gog_dir (find_gog_dir). Passt nichts, bleibt es der Ordner der Exe.
std::wstring pick_game_dir(const std::wstring& exe_dir, const std::wstring& gog_dir);

// Ein Zielordner muss ein voller Pfad sein (Laufwerk "C:\..." oder "\\Server\..."): ein relativer hinge vom Startordner
// des Setups ab.
bool is_full_path(const std::wstring& p);

}  // namespace silver::setup

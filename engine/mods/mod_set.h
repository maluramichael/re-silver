#pragma once
// Mods: Ordner unter <exe>/mods, Ladereihenfolge und die Dateien, die Spieldateien überlagern (docs/modding.md). Eigene
// Festlegung der Engine, das Original kennt keine Mods. Dieser Teil liest nur Dateien (core, assets) und wird vom
// Launcher und von der Engine gleich benutzt; die Lua-Skripte der Mods stehen in mods/mod_scripts.h.
//
// Aufbau eines Mod-Ordners (unter mods/<ordner>/):
//   mod.ini        Beschreibung (name, version, author, description, min_engine; script, api für Lua)
//   <script>       Lua-Einstieg laut mod.ini
//   silver/...     Dateien, die die Datei gleichen Pfads unter <Spielordner>/silver/ ersetzen
//   fixed.pal, options.pal   ersetzen die gleichnamigen Dateien im Spielordner
// Alles andere im Ordner (readme, weitere Lua-Dateien) ist für die Überlagerung ohne Bedeutung. Die Überlagerung
// ändert nie etwas im Spielordner: sie ist eine Nachschlagetabelle (FileOverlay in assets/game_data.h).
//
// mods/load_order.txt: eine Zeile je Mod-Ordner, die oberste Zeile gewinnt; "# <ordner>" ist ausgeschaltet (der
// Launcher schreibt es so). Ohne Datei oder ohne aktive Zeile läuft das Spiel ohne Mods.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_data.h"

namespace silver::mods {

// Stand der Engine für "min_engine" in mod.ini (die Version, in der die Mod-Schnittstelle zuletzt gewachsen ist) und
// der Lua-Schnittstelle für "api". Die Zahl der Lua-Schnittstelle wächst nur, wenn etwas wegfällt oder sich ändert.
constexpr const char* kEngineVersion = "0.8";
constexpr const char* kLuaApiVersion = "1";
constexpr const char* kLoadOrderFile = "load_order.txt";
constexpr const char* kModIniFile = "mod.ini";

// <exe>/mods, der Ordner der Installation (nicht der des Spiels).
std::string default_mods_dir();

// Ein Mod aus mods/ mit seiner Beschreibung.
struct ModInfo {
    std::string folder;  // Name des Ordners unter mods/
    std::string dir;     // voller Pfad
    bool has_ini = false;
    std::string name;  // aus mod.ini, sonst der Ordnername
    std::string version, author, description, min_engine;
    std::string script;        // Lua-Datei im Mod-Ordner, leer: reiner Datenmod
    std::string api;           // Version der Lua-Schnittstelle, für die der Mod geschrieben ist
    bool enabled = false;      // Zeile in load_order.txt ohne '#'
    bool participates = true;  // false: min_engine oder api sind neuer als diese Engine, der ganze Mod fällt weg
    bool script_ok = false;    // script und api passen, das Skript darf laufen
    std::string note;          // englischer Kurztext für Launcher und Log, wenn etwas nicht passt, sonst leer
};

// Eine Zeile der Ladereihenfolge.
struct LoadLine {
    std::string folder;
    bool enabled = true;
};

// Zwei aktive Mods liefern dieselbe Datei: der obere gewinnt.
struct ModConflict {
    std::string file;           // Pfad relativ zum Spielordner, klein, mit '/'
    std::string winner, loser;  // Namen der Mods
};

// Nur beim Laden für den normalen Start: im Original-Modus (Settings::original_mode) lädt nichts.
enum class LoadMode { Normal, Original };

class ModSet {
public:
    // Liest mods_dir/load_order.txt, die mod.ini der aktiven Mods und ihre Dateien. LoadMode::Original liefert eine
    // leere Menge (die Engine lädt dann weder Dateien noch Lua). Meldet Mods, Konflikte und Übersprungenes im Log.
    static std::shared_ptr<const ModSet> load(const std::string& mods_dir, LoadMode mode);
    // Wie load, mit den Zeilen statt der Datei (der Launcher prüft so die noch nicht gespeicherte Auswahl).
    static std::shared_ptr<const ModSet> build(const std::string& mods_dir, const std::vector<LoadLine>& lines);

    bool empty() const { return mods_.empty(); }
    // Die aktiven Mods, der wichtigste zuerst.
    const std::vector<ModInfo>& mods() const { return mods_; }
    const std::vector<ModConflict>& conflicts() const { return conflicts_; }
    // Zeilen, die nicht geladen wurden, mit Grund ("name: needs engine 9 (this is 0.8)").
    const std::vector<std::string>& skipped() const { return skipped_; }
    // Alle Mod-Dateien, die Spieldateien ersetzen; der wichtigste Mod gewinnt je Pfad.
    const FileOverlay& overlay() const { return overlay_; }
    // Eine Zeile für das Log: "2 mods: 14 files, 1 conflict".
    std::string describe() const;
    // Schreibt die aktiven Mods (Name, Version, Ordner), Konflikte und übersprungene Zeilen ins Log. Ohne Mods und ohne
    // Übersprungenes schweigt es. Läufe mit Mods sind so im Log (silver.log) erkennbar.
    void log_summary() const;

private:
    void scan(const ModInfo& mod);

    std::vector<ModInfo> mods_;
    std::vector<ModConflict> conflicts_;
    std::vector<std::string> skipped_;
    FileOverlay overlay_;
    std::map<std::string, std::string> owners_;  // Schlüssel -> Name des Mods, der ihn liefert (für Konflikte)
};

// ---- Dateiformate ----
// load_order.txt: eine Zeile je Ordner (nur ein Ordnername, kein Pfad), "# <ordner>" aus, leere Zeilen übergangen.
// Doppelte Ordner zählen einmal (die erste Zeile). Kommentare mit '#' sind dasselbe wie ausgeschaltete Zeilen; wer
// sie braucht, filtert gegen vorhandene Ordner (scan_mods).
std::vector<LoadLine> parse_load_order(const std::string& text);
std::string format_load_order(const std::vector<LoadLine>& lines);
// Ordnername erlaubt (ein Pfadteil, keine Laufwerks-, Geräte- oder ..-Namen).
bool valid_folder_name(const std::string& name);

// ---- Für den Launcher ----
// Alle Mods in mods_dir: zuerst die Zeilen aus load_order.txt (mit Haken, soweit der Ordner da ist), dann alle
// übrigen Ordner nach Namen, ausgeschaltet. Ein neuer Ordner erscheint so ohne Änderung der Engine.
std::vector<ModInfo> scan_mods(const std::string& mods_dir);
std::vector<LoadLine> to_lines(const std::vector<ModInfo>& mods);
// Schreibt mods_dir/load_order.txt (legt mods_dir an). false, wenn es nicht ging.
bool save_load_order(const std::string& mods_dir, const std::vector<ModInfo>& mods);
// Verschiebt den Eintrag um delta Plätze (negativ: nach oben), liefert den neuen Index.
size_t move_mod(std::vector<ModInfo>& mods, size_t index, int delta);
// Beschreibung eines Ordners aus seiner mod.ini (ohne Datei: Name = Ordnername).
ModInfo read_mod_info(const std::string& mods_dir, const std::string& folder);

}  // namespace silver::mods

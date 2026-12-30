#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <utility>

namespace silver {

// Spielvariablen der Raumskripte (Operand `0 2 a b 4` und `0 4 a b 4`, docs/module-script.md).
//
// Art 2 (a immer 0): globale Variable Nummer b. Belegt kommen b = 0 bis 101 vor. Namen nach silver-reversing-sct
// sct/game/gamevar.c und docs/catalog/gamevars.md (nur gelesen): der Katalogeintrag mit drittem Versatz b, also
// Katalognummer b + 1 (Gegenprobe: die Aufrufzahlen je b in allen Dateien passen zu den Katalogzahlen, zum Beispiel
// b = 91 script_time 583 zu 581, b = 37 script_object 803 zu 770, b = 83 chronicler_variation 426 zu 426).
// b = 101 ist dort unbenannt (unknown_02_00_65, nur cld_rd_3 und wizard, setzen es nach dem Floß auf 1).
//
// Art 4: Feld mit Byteversatz b in einer Struktur, auf die Zeiger a zeigt (silver-sct: "Doppelzeiger"). Belegt
// kommen a = 2, 3, 4, 5, 6, 7, 9, 11, 12 vor. Namen der Zeiger nach gamevar.c (3 character_stats_p, 9 scene_info_p,
// ...). Vermutet aus den Übersetzungen (out/*.tsct): die Zeiger außer 8 und 9 beziehen sich auf das Objekt in
// script_object (Skripte setzen "gamevar script_object = var X" direkt vor "*smack_object_p+2", Figurenskripte
// setzen die Werte ihrer Figur), scene_info_p (9) auf den laufenden Raum (room_state, is_room_cleared, laut
// gamevar.c "saved after leaving room"), level_info_p (8) auf das Gebiet.
//
// Hier liegen alle Werte in Tabellen: globale in einem Feld, Objektfelder je (Objekt, Zeiger, Versatz), Raumfelder
// je (Raum, Versatz), Gebietsfelder je (Gebiet, Versatz). Die Engine kann Werte wie Lebenspunkte über object_field()
// lesen und schreiben, bis die Figuren eigene Strukturen haben.
class GameVars {
public:
    static constexpr uint32_t kGlobalCount = 102;  // b = 0 bis 101

    // Bekannte globale Nummern (b).
    static constexpr uint32_t kCurrentLevel = 0;      // Zeiger auf den Gebietsnamen (vermutet: Argument wie "gno")
    static constexpr uint32_t kCurrentScene = 1;      // Zeiger auf den Raumnamen
    static constexpr uint32_t kGlobalInventory = 18;  // global_inventory_p: Inhalt der nächsten angelegten Figur
    static constexpr uint32_t kClickedDoor = 31;
    static constexpr uint32_t kClickedCharacter = 32;
    // open_all_doors (Exe 0x7f6d30): ungleich 0 hält die Türregel an (game/doors.cpp), jeder Raumwechsel setzt es
    // zurück (0x4fe1d0).
    static constexpr uint32_t kOpenAllDoors = 77;
    static constexpr uint32_t kScriptObject = 37;  // Bezugsobjekt der Art-4-Variablen
    static constexpr uint32_t kControlChar = 68;
    static constexpr uint32_t kSavedGames = 81;   // saved_games_count, Zähler der Spielstände (Exe 0x7f084c)
    static constexpr uint32_t kOutroActive = 89;  // end sequence runs, set by palace/nether (exe 0x6e5124)
    static constexpr uint32_t kScriptTime = 91;   // laut gamevar.c Zeit seit Betreten des Raums

    // Bekannte Zeiger (a) und Felder (b) der Art 4.
    // Zeiger 2: Vorgabe zum Anlegen einer Figur, eine feste Struktur der Exe (0x829380, unabhängig von script_object):
    // +0 Anfangszustand, +16/+20/+24 Lage als 16.16, +28 Richtung. create_char füllt sie selbst, 161 liest sie.
    static constexpr uint32_t kCreatePreset = 2;
    static constexpr uint32_t kCharacterStats = 3;
    static constexpr uint32_t kCharacterMisc = 6;  // Wort 0 einer Truhe: Schlüssel
    static constexpr uint32_t kObject = 7;         // die Figur selbst (belegt an der Exe, 0x4cee50)
    static constexpr uint32_t kObjectState = 20;   // object_p + 20: Zustand (Anfangszustand von create_char)
    static constexpr uint32_t kObjectFlags = 24;   // object_p + 24: Merker, Bit 12 = Truhe verschlossen
    // Set by the rings while worn (exe 0x511870): foes do not perceive the figure; spells do no damage to it.
    static constexpr int32_t kObjectUnseen = 0x40;
    static constexpr int32_t kObjectSpellProof = 0x80;
    static constexpr int32_t kStateDead = 27;           // object_p + 20 einer toten Figur (0x47e490)
    static constexpr uint32_t kObjectMarks = 28;        // object_p + 28: zweite Merker
    static constexpr uint32_t kObjectLook = 0x104;      // Figurnummer, deren Aussehen die Figur trägt (141), 0 eigenes
    static constexpr int32_t kObjectHidden = 0x400000;  // Bit 22: unsichtbar (170, Exe 0x48f690)
    static constexpr uint32_t kLevelInfo = 8;
    static constexpr uint32_t kSceneInfo = 9;
    static constexpr uint32_t kRoomState = 8;     // scene_info_p + 8
    static constexpr uint32_t kRoomCleared = 44;  // scene_info_p + 44
    // scene_info_p + 12 + 4 * Ausgang: Türmerker (belegt, 0x500390 und 0x4aa560, Regel in game/doors.cpp).
    static constexpr uint32_t door_field(int exit) { return 12u + 4u * uint32_t(exit); }
    static constexpr int kDoorCount = 8;
    static constexpr int32_t kDoorLocked = 1;     // verschlossen
    static constexpr int32_t kDoorOpen = 2;       // führt; setzt die Engine, wenn kein Gegner mehr zu erreichen ist
    static constexpr int32_t kDoorBlocked = 4;    // tot, auch der Klick zählt nicht
    static constexpr int32_t kDoorStayShut = 16;  // die Engine setzt kDoorOpen hier nicht
    static constexpr uint32_t kSmackObject = 11;  // smack_object_p: Raumanimation in script_object
    static constexpr uint32_t kSmackFlags = 8;    // smack_object_p + 8: zweites Argument von play_2d_anim

    int32_t global(uint32_t b) const { return b < kGlobalCount ? globals_[b] : 0; }
    void set_global(uint32_t b, int32_t v) {
        if (b < kGlobalCount) globals_[b] = v;
    }

    int32_t object_field(int32_t object, uint32_t ptr, uint32_t offset) const;
    void set_object_field(int32_t object, uint32_t ptr, uint32_t offset, int32_t v);
    int32_t scene_field(const std::string& room, uint32_t offset) const;
    void set_scene_field(const std::string& room, uint32_t offset, int32_t v);
    int32_t level_field(const std::string& level, uint32_t offset) const;
    void set_level_field(const std::string& level, uint32_t offset, int32_t v);

    // Zugriff wie im Skript: Art 2 oder 4, Felder a und b. room ist "gebiet/raum", level "gebiet".
    // Gibt false zurück, wenn die Art unbekannt ist oder b außerhalb der globalen Tabelle liegt (Wert dann 0).
    bool get(uint32_t kind, uint32_t a, uint32_t b, const std::string& room, const std::string& level,
             int32_t& out) const;
    bool set(uint32_t kind, uint32_t a, uint32_t b, const std::string& room, const std::string& level, int32_t v);

    // Alle Raumfelder löschen (Neues Spiel).
    void clear();

    // Ganze Tabellen für Spielstände (engine/game/savegame): lesen und ersetzen.
    using ObjectKey = std::tuple<int32_t, uint32_t, uint32_t>;
    using NamedKey = std::pair<std::string, uint32_t>;
    const std::map<ObjectKey, int32_t>& object_fields() const { return objects_; }
    const std::map<NamedKey, int32_t>& scene_fields() const { return scenes_; }
    const std::map<NamedKey, int32_t>& level_fields() const { return levels_; }
    void replace_fields(std::map<ObjectKey, int32_t> objects, std::map<NamedKey, int32_t> scenes,
                        std::map<NamedKey, int32_t> levels) {
        objects_ = std::move(objects);
        scenes_ = std::move(scenes);
        levels_ = std::move(levels);
    }

private:
    int32_t globals_[kGlobalCount] = {};
    std::map<std::tuple<int32_t, uint32_t, uint32_t>, int32_t> objects_;
    std::map<std::pair<std::string, uint32_t>, int32_t> scenes_;
    std::map<std::pair<std::string, uint32_t>, int32_t> levels_;
};

// Name einer globalen Variable (b) nach dem Katalog, nullptr außerhalb und für das unbenannte b = 101.
const char* global_var_name(uint32_t b);
// b of the global with this name, GameVars::kGlobalCount when there is none.
uint32_t global_index(const char* name);
// Name eines Zeigers der Art 4 nach gamevar.c, nullptr wenn unbekannt (a = 2 ist unbenannt).
const char* object_pointer_name(uint32_t a);
// Lesbarer Name wie in silver-sct: "script_time", "room_state", "STRENGTH", "*character_stats_p+27",
// "unknown_04_02_10".
std::string game_var_label(uint32_t kind, uint32_t a, uint32_t b);

}  // namespace silver

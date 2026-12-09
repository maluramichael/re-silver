#pragma once
// Lua-Skripte der aktiven Mods (docs/modding.md, Abschnitt "Lua API"). Je Mod mit "script" und passender "api" in der
// mod.ini eine eigene Lua-Maschine (re::LuaHost aus anvil): abgeschottet, mit Grenzen für Befehle und Speicher, mit
// eigenem Zufall statt math.random. Ein Mod, der einen Fehler wirft oder eine Grenze verletzt, wird gestoppt und im
// Log gemeldet; die anderen Mods und das Spiel laufen weiter.
//
// Dieser Teil kennt das Spiel nur über ModState (einfache Werte, nie Adressen): so lassen sich Ereignisse, Sandbox und
// Fehlerbehandlung ohne Spieldaten prüfen (tests/test_mods_lua.cpp). Die Anbindung an GameSession steht in
// mods/session_mods.h.
//
// Mods laufen bei jedem Ereignis in umgekehrter Ladereihenfolge (der unterste zuerst, der oberste zuletzt): wer bei den
// Dateien gewinnt, hat auch bei den Ereignissen das letzte Wort.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mods/mod_set.h"

namespace silver::mods {

// Was ein Lua-Mod vom Spiel sehen und ändern darf. Heldennummern zählen ab 1 (Reihenfolge der Gruppe). Ungültige
// Nummern: lesen liefert -1 bzw. leeren Text, ändern tut nichts und liefert 0.
class ModState {
public:
    ModState() = default;
    ModState(const ModState&) = delete;
    ModState& operator=(const ModState&) = delete;
    ModState(ModState&&) = delete;
    ModState& operator=(ModState&&) = delete;
    virtual ~ModState() = default;
    virtual int64_t tick() const = 0;
    virtual std::string room() const = 0;
    virtual int var(int number) const = 0;
    virtual bool set_var(int number, int value) = 0;
    virtual int party_size() const = 0;
    virtual std::string hero_id(int index) const = 0;
    virtual int hero_hp(int index) const = 0;
    virtual int hero_max_hp(int index) const = 0;
    virtual int heal_hero(int index, int amount) = 0;  // geheilte Punkte
    virtual int hurt_hero(int index, int amount) = 0;  // abgezogene Punkte
    virtual int gold() const = 0;
    virtual int add_gold(int amount) = 0;  // neuer Stand
};

// Ein Text der Überlagerung (ui.text) in Bildkoordinaten 640x480.
struct ModText {
    int x = 0, y = 0;
    std::string text;  // Windows-1252 (die Schrift des Spiels)
};

// Namen der Ereignisse, für die sich ein Mod anmelden kann (engine.register_handler).
constexpr const char* kModEvents[] = {"on_game_start", "on_room_enter", "on_tick", "on_enemy_killed",
                                      "on_hero_hit",   "on_hero_died",  "on_key"};
constexpr size_t kModEventCount = sizeof(kModEvents) / sizeof(kModEvents[0]);

class ModScripts {
public:
    // Lädt die Skripte aller Mods in `set`, die laufen dürfen. seed: Startwert der Zufallsfolgen (je Mod eine eigene).
    // keys: Tastennamen, für die on_key aufgerufen wird. state muss die Lebenszeit von ModScripts überdauern.
    ModScripts(const ModSet& set, ModState& state, uint32_t seed, std::vector<std::string> keys);
    ~ModScripts();
    ModScripts(const ModScripts&) = delete;
    ModScripts& operator=(const ModScripts&) = delete;
    ModScripts(ModScripts&&) = delete;
    ModScripts& operator=(ModScripts&&) = delete;

    // Beginn eines Schritts (Takt): die Texte des letzten Schritts verfallen.
    void begin_step();
    void game_start();
    void room_enter(const std::string& room);
    void enemy_killed(const std::string& enemy_id);
    void hero_hit(const std::string& hero_id, int damage);
    void hero_died(const std::string& hero_id);
    void tick(int64_t tick);
    // Eine Taste (Name wie in key_names.h); Namen außerhalb der Liste aus dem Konstruktor sind kein Ereignis.
    void key(const std::string& name);

    // Texte der Überlagerung, gültig bis zum nächsten begin_step.
    const std::vector<ModText>& texts() const;
    size_t running() const;  // Mods mit Skript, die noch laufen
    size_t stopped() const;  // Mods mit Skript, die gestoppt wurden oder nicht laden konnten
    // Meldungen (Fehler, Grenzen, nicht ladbare Skripte), eine je Zeile, auch im Log.
    const std::vector<std::string>& messages() const;
    // Ausgaben der Mods (print, engine.log), eine je Zeile, auch im Log, höchstens 1000.
    const std::vector<std::string>& output() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace silver::mods

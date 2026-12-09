#pragma once
// Die Lua-Mods an einer laufenden Spielsitzung (docs/modding.md). Verbindet ModScripts mit GameSession, ItemSystem
// und CombatSystem: macht aus dem Zustand nach einem Takt die Ereignisse der Mods und gibt den Mods den Zugriff auf
// Lebenspunkte, Gold und Spielvariablen über die vorhandenen Schnittstellen der Sitzung (apply_heal, apply_damage,
// ItemSystem::give), nie am Spielstand vorbei.
//
// Die Sitzung selbst weiß nichts von Mods und ruft nie Lua: die Ansicht (app/game_view.cpp) ruft nach jedem Takt
// after_tick. Ohne Mods gibt es kein SessionMods, die Takte der Sitzung bleiben dieselben (Durchspiel-Lauf, Startwert
// 1: 347330). Lua-Ereignisse kommen nach dem Takt, nie mitten im Kampf oder im Skript: Ein Mod verändert den Zustand
// nur zwischen zwei Takten, und die Reihenfolge der Ereignisse hängt nur vom Spielablauf ab, nicht vom Bildtakt.
#include <cstdint>
#include <memory>
#include <vector>

#include "mods/mod_scripts.h"

namespace silver::game {
class GameSession;
class ItemSystem;
}  // namespace silver::game

namespace silver::mods {

class SessionMods {
public:
    // items darf nullptr sein (dann gibt es kein Gold für Mods). menu_key: die Taste des internen Menüs, sie geht nie
    // an Mods (game/key_names.h). session, items und set müssen SessionMods überdauern.
    SessionMods(std::shared_ptr<const ModSet> set, game::GameSession& session, game::ItemSystem* items, int menu_key);
    ~SessionMods();
    SessionMods(const SessionMods&) = delete;
    SessionMods& operator=(const SessionMods&) = delete;
    SessionMods(SessionMods&&) = delete;
    SessionMods& operator=(SessionMods&&) = delete;

    // Die Sitzung beginnt (neues Spiel, Spielstand geladen, Start in einem Raum): on_game_start, dann on_room_enter für
    // den Raum. Setzt die Ereigniszähler auf den Stand der Sitzung.
    void start();
    // Nach jedem Logiktakt: on_room_enter bei Raumwechsel, on_enemy_killed, on_hero_hit, on_hero_died aus den
    // Kampfereignissen des Takts, dann on_tick. Mehrfacher Aufruf im selben Takt tut nichts.
    void after_tick();
    // Tasten dieses Bilds (Virtual-Key-Codes, wie ui::UiInput::key_pressed): die freien Tasten gehen als on_key an die
    // Mods, vor dem ersten Takt des Bilds.
    void keys(const bool pressed[256]);

    const std::vector<ModText>& texts() const;
    const ModScripts& scripts() const;
    const ModSet& set() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Tasten, die ein Mod belegen darf: die Auswahl für das interne Menü (game/key_names.h) ohne die gerade gewählte.
std::vector<int> mod_key_codes(int menu_key);

}  // namespace silver::mods

#pragma once
#include <functional>
#include <string>
#include <vector>

#include "game/command.h"
#include "game/sinks.h"
#include "scene/room_scene.h"

namespace silver {

class Surface;
struct ItemInfo;
struct Model;

namespace game {
class GameSession;
class ItemSystem;
struct Actor;
}  // namespace game

// Kampf in der Ansicht -game (docs/module-kampf.md): Waffe und Schild an der Figur, Lebensbalken über Gegnern im
// Kampf, Rückrufe für Heldentod und Tod der Gruppe, Zusammenfassung für das Log, Autopilot.

// Node of a figure that carries an item: word 6 of the item table, 19 (right hand) for weapons, 23 (left hand) for bows
// and shields (docs/module-gegenstaende.md).
int attach_node(const ItemInfo* item, size_t node_count);

// Weapon and shield of a fighter, only for figures with the human skeleton.
void combat_attachments(const game::GameSession& g, const game::Actor& a, size_t node_count,
                        const std::function<const Model*(const std::string&)>& load, std::vector<SceneAttachment>& out);

// Lebensbalken über Gegnern, die kämpfen oder verletzt sind (eigene Darstellung; das Original zeigt nur die Balken
// der Helden unter den Porträts, Handbuch S. 8).
void draw_combat_overlay(Surface& s, const game::GameSession& g);

// Rückrufe für Heldentod und Tod der Gruppe: schreiben ins Log; `party_dead` wird gesetzt, wenn alle Helden tot sind
// (-game beendet sich nicht, der Spielablauf app/game_shell geht über GameView::party_dead nach Game Over).
void install_combat_signals(game::GameSession& g, bool* party_dead);

// Eine Zeile für das Log: Schläge, Treffer, Tote.
std::string combat_summary(const game::GameSession& g);

// Autopilot für unbeaufsichtigte Läufe und Bildbelege (-combat-bot, auch im Spielablauf -shell): spielt David wie
// tests/test_combat.cpp den Übungskampf in verdante/davhouse (klickt Dialogzeilen nach kReadTicks weiter, geht nach
// dem ersten Gespräch ins Haus, rüstet dort Schwert und Schild aus dem Rucksack aus, geht zurück, antwortet auf die
// Hinweise SYSTEM/<übung> mit der verlangten Aktion) und schlägt sonst den nächsten Feind. Hört die Dialoge als
// DialogSink.
class CombatBot : public game::DialogSink {
public:
    static constexpr int kReadTicks = 30;  // Lesezeit je Dialogzeile (eigene Wahl, 1,5 s)
    void dialog_started(const std::string& event, const std::string& trigger, const std::string& topic) override;
    void update(game::GameSession& g, std::vector<game::Command>& out);
    // Gegenstände der Session (Schwert ausrüsten im Haus); ohne sie kämpft David mit der Grundwaffe aus fn_84.
    void set_items(game::ItemSystem* items) { items_ = items; }

private:
    game::ItemSystem* items_ = nullptr;
    std::string pending_;
    bool talked_ = false;
    int64_t talked_at_ = 0, entered_at_ = -1, done_at_ = 0;
    std::string room_;
    int shield_ = 0;
};

}  // namespace silver

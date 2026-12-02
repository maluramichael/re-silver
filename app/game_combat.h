#pragma once
#include <functional>
#include <string>
#include <vector>

#include "game/command.h"
#include "game/sinks.h"
#include "scene/room_scene.h"

namespace silver {

class Surface;
struct Model;

namespace game {
class GameSession;
struct Actor;
}  // namespace game

// Kampf in der Ansicht -game (docs/module-kampf.md): Waffe und Schild an der Figur, Lebensbalken über Gegnern im
// Kampf, Signale an den Spielablauf (Platzhalter: Protokoll), Zusammenfassung für das Log.

// Waffe an Knoten 39, Schild an Knoten 41 (docs/module-szene.md: vermutet), nur wenn das Skelett so viele Knoten hat.
void combat_attachments(const game::GameSession& g, const game::Actor& a, size_t node_count,
                        const std::function<const Model*(const std::string&)>& load,
                        std::vector<SceneAttachment>& out);

// Lebensbalken über Gegnern, die kämpfen oder verletzt sind (eigene Darstellung; das Original zeigt nur die Balken
// der Helden unter den Porträts, Handbuch S. 8).
void draw_combat_overlay(Surface& s, const game::GameSession& g);

// Rückrufe für Heldentod und Tod der Gruppe. Platzhalter bis zum Spielablauf (app/game_shell): schreibt ins Log;
// `party_dead` wird gesetzt, wenn alle Helden tot sind.
void install_combat_signals(game::GameSession& g, bool* party_dead);

// Eine Zeile für das Log: Schläge, Treffer, Tote.
std::string combat_summary(const game::GameSession& g);

// Autopilot für unbeaufsichtigte Läufe und Bildbelege (-combat-bot): spielt David wie tests/test_combat.cpp den
// Übungskampf in verdante/davhouse (geht nach dem ersten Gespräch ins Haus und zurück, antwortet auf die Hinweise
// SYSTEM/<übung> mit der verlangten Aktion) und schlägt sonst den nächsten Feind. Hört die Dialoge als DialogSink.
class CombatBot : public game::DialogSink {
public:
    void start_dialog(const std::string& event, const std::string& trigger) override;
    void update(game::GameSession& g, std::vector<game::Command>& out);

private:
    std::string pending_;
    bool talked_ = false;
    int64_t talked_at_ = 0, entered_at_ = -1, done_at_ = 0;
    std::string room_;
    int shield_ = 0;
};

}  // namespace silver

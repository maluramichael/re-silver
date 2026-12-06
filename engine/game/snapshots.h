#pragma once
#include <string>
#include <vector>

namespace silver::game {

class GameSession;

// Schnappschüsse für den Speed-Modus (docs/module-ablauf.md): Spielstände der Engine (game/savegame.h) an beliebigen
// Takten, außerhalb der 20 Plätze. -snapshot, -snapshot-tick, "snapshot,datei" in der Eingabefolge und je
// Raumwechsel in einen Ordner (-snapshot-dir). Gespeichert wird nur, wo das Spiel speichern kann (can_save): eine
// Anforderung mitten in einem Dialog, Film oder wartenden Skript wird im ersten möglichen Takt erfüllt.
class Snapshots {
public:
    // room_dir: je betretenem Raum eine Datei <nummer>-<gebiet>_<raum>.sav in diesem Ordner; leer: keine.
    explicit Snapshots(std::string room_dir = std::string()) : dir_(std::move(room_dir)) {}

    void request(const std::string& path) { pending_.push_back(path); }
    // Nach jedem Spieltakt: schreibt, was fällig ist und jetzt geht.
    void step(const GameSession& s);
    // Angefordert, aber noch nicht geschrieben.
    size_t waiting() const { return pending_.size(); }

private:
    std::string dir_;
    std::vector<std::string> pending_;
    int rooms_ = -1;       // room_changes des zuletzt gesehenen Raums
    bool room_due_ = false;
};

}  // namespace silver::game

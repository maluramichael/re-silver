#pragma once
#include <cstdint>
#include <map>

namespace silver::game {
class GameSession;
}

namespace silver {

// Ausgänge, Klickflächen und Figuren mit Lage im Bild (für Eingabeskripte: wohin klicken).
void log_room(const game::GameSession& g);
// Skriptfunktionen nach Häufigkeit.
void log_counts(const char* title, const std::map<uint32_t, uint64_t>& m);

}  // namespace silver

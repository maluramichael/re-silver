#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace silver::game {

class GameSession;

// The picture of a running game for a co-op guest (docs/coop.md): the state of a savegame, also in the middle of
// a dialog or a movie, plus what only the display needs. The guest puts it into a session of his own that never ticks.
std::vector<uint8_t> mirror_session(const GameSession& s);
// Shows the state as player `player` sees it: his hero is the primary one and the view follows him. Reads
// from the bytes with checks and throws on broken data, after that the session is no longer good for anything.
void show_mirror(GameSession& s, ByteView state, int player);
// Music and looped sounds, for a guest who has just come in. From then on he hears them as events.
void start_mirror_loops(const GameSession& s);

}  // namespace silver::game

#pragma once
#include <cstdint>

namespace silver {
struct GolemLevel;
}

namespace silver::game {

struct Actor;
class GameSession;

// What the rings and the golem scroll do to the figures (docs/module-gegenstaende.md, "Rings", "Golem scroll"). The
// charge lies with the item (ItemSystem), the charged shots of the magic weapons in combat_charged.cpp.
namespace magic_items {

// Word 13 of the item table: item 76 (foes lose sight of the wearer) and 78 (spells do him no damage).
constexpr int kRingUnseen = 54, kRingSpellProof = 58;

// Once per tick for each hero of the party: the ring he wears, 0 = none.
void wear_ring(GameSession& s, const Actor& hero, int ring);
bool unseen(const GameSession& s, int32_t actor);
bool spell_proof(const GameSession& s, int32_t actor);

// The golem of the scroll appears beside the hero, an earlier one goes. false: no room or no such figure.
bool summon_golem(GameSession& s, const Actor& hero, const GolemLevel& level);

}  // namespace magic_items
}  // namespace silver::game

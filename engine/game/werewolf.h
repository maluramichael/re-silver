#pragma once
#include <cstdint>

namespace silver::game {

struct Actor;
struct AnimationSet;
class GameSession;

// The hero as a werewolf (amulet LYCAN, exe 0x50f570 to 0x513d70, docs/module-gegenstaende.md "Amulet LYCAN").
// Actor::set stays the hero (items, portrait, dialogs, base stats), only Actor::look becomes the wolf. The state lies
// in the stats fields of the figure, so saves and heroes who leave and come back carry it along.
namespace werewolf {

enum class Phase : int32_t {
    Human,
    Changing,   // the hero plays slot 143, with smoke
    WolfRises,  // the wolf plays slot 140
    Wolf,
    Reverting,   // the wolf plays slot 143, with smoke
    HumanRises,  // the hero plays slot 140
};

Phase phase(const GameSession& s, const Actor& hero);
// While one of the four animations runs the hero obeys nobody (flag 0x8000000 of the original).
bool changing(const GameSession& s, const Actor& hero);
// Once per tick: `worn` says whether the hero wears the amulet, `shape` is the number of the figure (item word 23).
void tick(GameSession& s, Actor& hero, bool worn, int32_t shape);
// Back to the hero at once, without animations (he falls).
void end(GameSession& s, Actor& hero);
// Sets Actor::look again from the saved state.
void restore(GameSession& s, Actor& hero);

}  // namespace werewolf
}  // namespace silver::game

// Attack round of the original (docs/module-kampf.md, "Attack round"): the attackers of one target stand in a line,
// only the first one strikes and then goes to the end. Rebuilt from the behaviour of 0x4724f0, 0x483aa0 and 0x47fc70
// (GOG 1.23), no code taken over. The line is Fighter::turn: the lowest number among the attackers of a target is
// first.
#include <algorithm>

#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {

// 0x4724f0: a new attacker goes to the end of the line. Who changes the target leaves the old line (think).
void CombatSystem::join_round(Fighter& f) {
    if (!f.turn && !own_ai(f)) f.turn = next_turn_++;
}

// 0x47fc70: the swing is over, the figure goes to the end. A swing that a hit broke off keeps its place.
void CombatSystem::end_turn(Fighter& f) {
    if (f.turn) f.turn = next_turn_++;
}

// Whether a figure in the line can strike at all. Own rule: who is out of reach or held up keeps its place but lets the
// others strike. In the original the AI of the foes sends such a figure out of the line (0x45fd30).
bool CombatSystem::holds_turn(const Fighter& f, int32_t target) const {
    const Actor* a = actor(f.handle);
    const Actor* t = actor(target);
    return a && t && can_strike(f, target) && in_reach(*a, *t);
}

// In the line of this target and free to act, near or still on the way.
bool CombatSystem::can_strike(const Fighter& f, int32_t target) const {
    const Actor* a = actor(f.handle);
    if (!a || !f.turn || f.target != target || a->dead || a->gone || is_primary(f.handle)) return false;
    if (f.halted || !(f.forced || f.ai) || (s_->enemies_paused() && !f.forced) || a->pending_exit >= 0) return false;
    if (s_->held(*a) || frozen(f) || lying(f.handle) || f.tele_state >= 6 || s_->tick_ < f.retreat_until) return false;
    return !own_ai(f);
}

bool CombatSystem::first_in_round(const Fighter& f, int32_t target) const {
    return std::none_of(fighters_.begin(), fighters_.end(),
                        [&](const auto& kv) { return kv.second.turn < f.turn && holds_turn(kv.second, target); });
}

// 0x483aa0: only the first in line strikes, and not at a target that is in its own swing. While he waits for that swing
// he rolls once for his own blow; if the target would parry that one, he answers the next blow at him whatever its dice
// say (flags 0x2000 and 0x4000). The running swing is out of it: 0x47de80 rolls it out in the call that starts it. So
// this helps against a second attacker.
bool CombatSystem::waits_for_turn(Fighter& f, const Actor& a, int32_t target) {
    if (!own_ai(f) && !first_in_round(f, target)) return true;
    const Fighter* t = fighter(target);
    const Actor* ta = actor(target);
    if (!t || !ta || t->phase != Phase::Attack || t->hit_done || in_special(*t) || own_ai(f)) {
        f.asked = f.guard = false;
        return false;
    }
    if (!f.asked && std::find(t->rolled.begin(), t->rolled.end(), a.handle) != t->rolled.end()) {
        f.asked = true;
        f.guard = roll_parry(a, *ta);
    }
    return true;
}

}  // namespace silver::game

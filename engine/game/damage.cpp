#include "game/damage.h"

#include <algorithm>

#include "core/log.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {

DamageResult apply_damage(GameSession& s, int32_t target, const DamageInfo& d) {
    DamageResult r;
    Actor* a = s.actor_mut(target);
    if (!a || a->gone || is_defeated(s, target)) return r;
    r.valid = true;
    if (a->hp_max <= 0 && a->hp <= 0) a->hp = a->hp_max = 1;
    const int amount = std::max(0, d.amount);
    r.dealt = std::min(amount, int(a->hp));
    a->hp -= r.dealt;
    if (a->hp <= 0) {
        a->hp = 0;
        r.killed = true;
        log_line("Takt %lld: %s besiegt (Schaden %d von %d)", (long long)s.ticks(), a->id.c_str(), r.dealt,
                 int(d.source));
        s.magic().note_defeat(target);
    }
    return r;
}

int apply_heal(GameSession& s, int32_t target, int amount) {
    Actor* a = s.actor_mut(target);
    if (!a || a->gone || amount <= 0 || is_defeated(s, target)) return 0;
    const int before = a->hp;
    a->hp = std::min(a->hp_max > 0 ? a->hp_max : a->hp + amount, a->hp + amount);
    return a->hp - before;
}

bool is_defeated(const GameSession& s, int32_t target) { return s.magic().defeated(target); }

}  // namespace silver::game

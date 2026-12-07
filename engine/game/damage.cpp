#include "game/damage.h"

#include <algorithm>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {

// Ein Weg für Leben und Tod (docs/module-kampf.md, Abschnitt Schaden und Heilung): mit CombatSystem (der Regelfall,
// GameSession legt es selbst an) bucht der Kampf den Schaden wie einen Treffer (Lebenspunkte in Actor::hp und im
// Objektfeld, Merker "getroffen", Gegner werden aufmerksam, Trefferanimation, Tod über CombatSystem::kill). Nur mit
// einem fremden CombatSink gilt die einfache Buchung der Magie von vorher.

DamageResult apply_damage(GameSession& s, int32_t target, const DamageInfo& d) {
    if (CombatSystem* c = s.combat()) {
        const DamageResult r = c->take_damage(target, d);
        if (r.killed) s.magic().note_defeat(target, false);
        return r;
    }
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
        s.magic().note_defeat(target, true);
    }
    return r;
}

int apply_heal(GameSession& s, int32_t target, int amount) {
    if (CombatSystem* c = s.combat()) return c->heal(target, amount);
    Actor* a = s.actor_mut(target);
    if (!a || a->gone || amount <= 0 || is_defeated(s, target)) return 0;
    const int before = a->hp;
    a->hp = std::min(a->hp_max > 0 ? a->hp_max : a->hp + amount, a->hp + amount);
    return a->hp - before;
}

bool is_defeated(const GameSession& s, int32_t target) {
    return s.magic().defeated(target);
}

}  // namespace silver::game

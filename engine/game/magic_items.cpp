#include "game/magic_items.h"

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"

namespace silver::game::magic_items {

namespace {

constexpr int kGolemType = 213;                      // "nsumgol" in chartemp.sct
constexpr float kGolemBeside = 20, kGolemYaw = 125;  // 0x50fca0
constexpr int kTicksPerSecond = 60;                  // the exe multiplies by 60 and counts one per tick
constexpr int kSmokeTicks = 120;

int32_t flags(const GameSession& s, int32_t actor) {
    return s.vars().object_field(actor, GameVars::kObject, GameVars::kObjectFlags);
}

}  // namespace

bool unseen(const GameSession& s, int32_t actor) {
    return (flags(s, actor) & GameVars::kObjectUnseen) != 0;
}

bool spell_proof(const GameSession& s, int32_t actor) {
    return (flags(s, actor) & GameVars::kObjectSpellProof) != 0;
}

void wear_ring(GameSession& s, const Actor& hero, int ring) {
    const int32_t before = flags(s, hero.handle);
    int32_t now = before & ~(GameVars::kObjectUnseen | GameVars::kObjectSpellProof);
    if (ring == kRingUnseen) now |= GameVars::kObjectUnseen;
    if (ring == kRingSpellProof) now |= GameVars::kObjectSpellProof;
    if (now == before) return;
    s.vars().set_object_field(hero.handle, GameVars::kObject, GameVars::kObjectFlags, now);
    if (ring == kRingUnseen && s.combat()) s.combat()->lose_sight(hero.handle);
}

bool summon_golem(GameSession& s, const Actor& hero, const GolemLevel& level) {
    CombatSystem* c = s.combat();
    if (!c || !s.has_room()) return false;
    const Vec3 at = hero.position + Vec3{kGolemBeside, 0, kGolemBeside};
    const int32_t golem = c->spawn_golem({kGolemType, at, kGolemYaw, level.level, level.seconds * kTicksPerSecond});
    const Actor* a = s.actor(golem);
    if (!a) return false;
    s.magic().play_3d_fx("PANTOSMOKE", {a->position}, {0, 1, 0}, kSmokeTicks);
    log_line("Takt %lld: %s calls a golem of level %d", (long long)s.ticks(), hero.id.c_str(), level.level);
    return true;
}

}  // namespace silver::game::magic_items

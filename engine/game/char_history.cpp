#include "game/char_history.h"

#include "game/game_session.h"
#include "game/magic.h"
#include "game/werewolf.h"

namespace silver::game {

void CharHistory::stay_behind(const Actor& a) {
    if (a.dead || a.prefix('b')) return;  // Raumobjekte bleiben ohnehin
    if (a.hero) keep_hero(a);
    for (const Entry& e : staying_)
        if (e.handle == a.handle) return;
    staying_.push_back({a.handle, a.handle_id, a.id, a.position, a.yaw, a.hero});
}

void CharHistory::leave(const std::string& room) {
    std::vector<Entry> kept;
    // Ein Gefährte, der trotzdem mitgeht (noch in der Gruppe), wartet nicht.
    for (const Entry& e : staying_) {
        const Actor* a = s_.actor(e.handle);
        if (!a || a->gone || !a->hero) kept.push_back(e);
    }
    staying_.clear();
    for (const auto& kv : s_.actors()) {
        const Actor& a = kv.second;
        if (a.hero || a.dead || a.gone || !a.prefix('b')) continue;
        kept.push_back({a.handle, a.handle_id, a.id, a.position, a.yaw});
    }
    if (kept.empty())
        rooms_.erase(room);
    else
        rooms_[room] = std::move(kept);
}

void CharHistory::enter(const std::string& room) {
    const auto it = rooms_.find(room);
    if (it == rooms_.end()) return;
    for (const Entry& e : it->second) {
        if (s_.actor(e.handle)) continue;  // inzwischen anderswo (Gefährtenwahl im Lager)
        Actor& a = s_.create_actor(e.id, e.position, e.yaw, -1, e.handle);
        a.handle_id = e.handle_id;
        if (e.hero && s_.party_.size() < s_.party_limit_) {
            a.hero = true;
            s_.party_.push_back({a.handle, false});
            restore_hero(a);
        }
    }
    rooms_.erase(it);
}

// Manche Skripte legen ihre Truhe bei jedem Betreten neu an, solange der Raum nicht geräumt ist (lmetalon/metleft
// Zustand 1). Im Original stünden dann zwei deckungsgleich da (kein Test in create_char, 0x4cbe00 merkt je Nummer
// und Raum nur eine); hier gilt die neue (eigene Regel).
void CharHistory::replaced(const Actor& created) {
    for (auto it = s_.actors_.begin(); it != s_.actors_.end();) {
        const Actor& a = it->second;
        const Vec3 d = a.position - created.position;
        if (a.handle != created.handle && a.prefix('b') && a.handle_id == created.handle_id &&
            d.x * d.x + d.y * d.y + d.z * d.z < 1.0f)
            it = s_.actors_.erase(it);
        else
            ++it;
    }
}

bool CharHistory::holds(int32_t actor) const {
    for (const auto& kv : rooms_)
        for (const Entry& e : kv.second)
            if (e.handle == actor) return true;
    return false;
}

void CharHistory::keep_hero(const Actor& a) {
    heroes_[a.handle_id] = {a.handle, a.hp_max, a.mp, a.mp_max, s_.magic_->equipped(a.handle)};
}

void CharHistory::restore_hero(Actor& a) {
    const auto it = heroes_.find(a.handle_id);
    if (it == heroes_.end()) return;
    Hero& h = it->second;
    std::map<uint32_t, int32_t> stats;
    for (const auto& kv : s_.vars_.object_fields())
        if (std::get<0>(kv.first) == h.handle && std::get<1>(kv.first) == GameVars::kCharacterStats)
            stats[std::get<2>(kv.first)] = kv.second;
    for (const auto& kv : stats) s_.vars_.set_object_field(a.handle, GameVars::kCharacterStats, kv.first, kv.second);
    const auto hp = stats.find(28);  // character_stats_p + 28: Lebenspunkte
    if (hp != stats.end()) a.hp = hp->second;
    a.hp_max = h.hp_max;
    a.mp = h.mp;
    a.mp_max = h.mp_max;
    // Die Kugel nur, wenn sie inzwischen niemand in der Gruppe trägt.
    bool taken = false;
    for (const PartyMember& m : s_.party_)
        taken = taken || (m.handle != a.handle && s_.magic_->equipped(m.handle) == h.orb);
    if (h.orb >= 0 && !taken) s_.magic_->equip(a.handle, h.orb);
    h.handle = a.handle;
    werewolf::restore(s_, a);
}

}  // namespace silver::game

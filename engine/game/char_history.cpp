#include "game/char_history.h"

#include "game/game_session.h"

namespace silver::game {

void CharHistory::leave(const std::string& room) {
    std::vector<Entry> kept;
    for (const auto& kv : s_.actors()) {
        const Actor& a = kv.second;
        if (a.hero || a.dead || a.gone || !a.prefix('b')) continue;
        kept.push_back({a.handle, a.handle_id, a.id, a.position, a.yaw});
    }
    if (kept.empty()) rooms_.erase(room);
    else rooms_[room] = std::move(kept);
}

void CharHistory::enter(const std::string& room) {
    const auto it = rooms_.find(room);
    if (it == rooms_.end()) return;
    for (const Entry& e : it->second) {
        Actor& a = s_.create_actor(e.id, e.position, e.yaw, -1, e.handle);
        a.handle_id = e.handle_id;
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

}  // namespace silver::game

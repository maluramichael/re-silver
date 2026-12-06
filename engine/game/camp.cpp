#include "game/camp.h"

#include <string>

#include "core/log.h"
#include "game/game_session.h"
#include "gamedata/game_database.h"

namespace silver::game {

namespace {

// Schlüssel im Raumgedächtnis des Lagers; die Skripte benutzen nur Kennungen ab 0.
std::pair<std::string, int32_t> key(int32_t handle_id) { return {Camp::kRoom, -handle_id}; }

}  // namespace

void Camp::chosen(const std::vector<int32_t>& selected, const std::vector<int32_t>& deselected) {
    for (int32_t h : selected)
        if (const Actor* a = s_.actor(h)) s_.room_memory_.erase(key(a->handle_id));
    leaving_ = deselected;
}

void Camp::send(int door) {
    const GameDatabase* db = s_.characters().database();
    for (int32_t h : leaving_) {
        Actor* a = s_.find(h);
        if (!a || !s_.room_) continue;
        s_.room_memory_[key(a->handle_id)] = {1, 0, 0};
        if (door >= 0) {
            const RoomExit* e = s_.room_->exit(door);
            if (!e) continue;
            if (!s_.walk_to(*a, e->walk_to)) s_.walk_to(*a, e->walk_to, true);
            a->pending_exit = door;  // Nicht-Helden verlassen dort den Raum
        } else if (db) {
            for (const CampSpot& p : db->camp_spots)
                if (p.handle == a->handle_id) s_.walk_to(*a, {float(p.x), float(p.y), float(p.z)});
        }
        log_line("Takt %lld: %s geht ins Lager", (long long)s_.ticks(), a->id.c_str());
    }
    leaving_.clear();
}

void Camp::populate() {
    const GameDatabase* db = s_.characters().database();
    if (!db || !s_.room_ || s_.room_->name != kRoom) return;
    for (const CampSpot& p : db->camp_spots) {
        if (!s_.room_memory_.count(key(p.handle))) continue;
        bool there = false;
        for (const auto& kv : s_.actors()) there = there || kv.second.handle_id == p.handle;
        if (there) continue;  // in der Gruppe oder vom Raumskript angelegt (Zustand 1: nsekune)
        for (const CharacterInfo& c : db->characters) {
            if (c.handle != p.handle) continue;
            Actor& a = s_.create_actor("n" + c.name, {float(p.x), float(p.y), float(p.z)}, float(p.yaw));
            a.handle_id = p.handle;
            break;
        }
    }
}

}  // namespace silver::game

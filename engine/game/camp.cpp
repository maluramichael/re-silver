#include "game/camp.h"

#include <string>

#include "core/log.h"
#include "game/char_history.h"
#include "game/game_session.h"
#include "game/story.h"
#include "gamedata/game_database.h"

namespace silver::game {

void Camp::chosen(const std::vector<int32_t>& selected, const std::vector<int32_t>& deselected) {
    for (int32_t h : selected)
        if (const Actor* a = s_.actor(h)) s_.story().leave_camp(a->handle_id);
    leaving_ = deselected;
}

void Camp::send(int door) {
    const GameDatabase* db = s_.characters().database();
    for (int32_t h : leaving_) {
        Actor* a = s_.find(h);
        if (!a || !s_.room_) continue;
        s_.story().leave_camp(a->handle_id);
        s_.story().keep_char(a->id, a->handle_id);
        s_.history_->keep_hero(*a);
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
        if (!s_.story().in_camp(p.handle)) continue;
        const Actor* there = nullptr;
        for (const auto& kv : s_.actors())
            if (kv.second.handle_id == p.handle) there = &kv.second;
        if (there) {  // in der Gruppe oder vom Raumskript angelegt (Zustand 1: nsekune)
            if (!there->hero) s_.history_->restore_hero(*s_.find(there->handle));
            continue;
        }
        for (const CharacterInfo& c : db->characters) {
            if (c.handle != p.handle) continue;
            Actor& a = s_.create_actor("n" + c.name, {float(p.x), float(p.y), float(p.z)}, float(p.yaw));
            a.handle_id = p.handle;
            s_.history_->restore_hero(a);
            break;
        }
    }
}

}  // namespace silver::game

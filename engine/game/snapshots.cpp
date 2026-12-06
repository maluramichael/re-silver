#include "game/snapshots.h"

#include <algorithm>
#include <cstdio>
#include <exception>

#include "core/file.h"
#include "core/log.h"
#include "game/game_session.h"
#include "game/savegame.h"

namespace silver::game {

namespace {

void write(const GameSession& s, const std::string& path) {
    try {
        write_save_file(path, capture_save(s, "Schnappschuss " + s.room().name));
        log_line("Takt %lld: Schnappschuss %s (%s)", (long long)s.ticks(), path.c_str(), s.room().name.c_str());
    } catch (const std::exception& e) {
        log_line("Schnappschuss %s: %s", path.c_str(), e.what());
    }
}

}  // namespace

void Snapshots::step(const GameSession& s) {
    if (!s.has_room()) return;
    if (!dir_.empty() && s.room_changes() != rooms_) {
        rooms_ = s.room_changes();
        room_due_ = true;
    }
    if (!can_save(s)) return;
    for (const std::string& path : pending_) write(s, path);
    pending_.clear();
    if (room_due_) {
        room_due_ = false;
        std::string room = s.room().name;
        std::replace(room.begin(), room.end(), '/', '_');
        char number[16];
        std::snprintf(number, sizeof(number), "%03d-", rooms_);
        write(s, path_join(dir_, number + room + ".sav"));
    }
}

}  // namespace silver::game

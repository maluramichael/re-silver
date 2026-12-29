#include "room_log.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "core/log.h"
#include "game/game_session.h"

namespace silver {

void log_room(const game::GameSession& g) {
    for (const RoomExit& e : g.room().exits) {
        float x = 0, y = 0, d = 0;
        g.room().projection.project(e.center, x, y, d);
        log_line("  Ausgang %d -> %s (Ankunft %d)%s, Mitte im Bild %d,%d", e.exit, e.target.c_str(), e.target_exit,
                 g.exit_blocked(e.exit) ? " gesperrt" : "", int(x) - g.scroll_x(), int(y) - g.scroll_y());
    }
    for (const game::RoomZone& z : g.room().zones) {
        float x = 0, y = 0, d = 0;
        g.room().projection.project(z.center, x, y, d);
        log_line("  Klickfläche Art %d bei %.0f %.0f %.0f, Mitte im Bild %d,%d", z.type, z.center.x, z.center.y,
                 z.center.z, int(x) - g.scroll_x(), int(y) - g.scroll_y());
    }
    for (const auto& kv : g.actors()) {
        const game::Actor& a = kv.second;
        float x = 0, y = 0, d = 0;
        g.room().projection.project(a.position, x, y, d);
        log_line("  Figur %s (%s) bei %.0f %.0f %.0f, im Bild %d,%d", a.id.c_str(),
                 a.set && !a.set->model.empty() ? a.set->model.c_str() : "unsichtbar", a.position.x, a.position.y,
                 a.position.z, int(x) - g.scroll_x(), int(y) - g.scroll_y());
    }
}

void log_counts(const char* title, const std::map<uint32_t, uint64_t>& m) {
    std::vector<std::pair<uint64_t, uint32_t>> v;
    v.reserve(m.size());
    for (const auto& kv : m) v.push_back({kv.second, kv.first});
    std::sort(v.rbegin(), v.rend());
    std::string line;
    for (size_t i = 0; i < v.size() && i < 25; ++i)
        line += " " + std::to_string(v[i].second) + ":" + std::to_string(v[i].first);
    log_line("%s (%zu Funktionen):%s", title, m.size(), line.c_str());
}

}  // namespace silver

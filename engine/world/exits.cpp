#include "world/exits.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>

#include "assets/game_data.h"
#include "assets/script.h"
#include "core/file.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool is_pointer(const ScriptFile& f, uint32_t word) {
    return std::binary_search(f.data_links.begin(), f.data_links.end(), word);
}

// Prüft, ob ab Datenwort w eine Gebietstabelle steht, und liest sie.
bool read_zone_table(const ScriptFile& f, uint32_t w, LevelTable& out) {
    LevelTable t;
    for (uint32_t k = w;; k += 4) {
        if (k >= f.data_words()) return false;
        if (f.data_word(k) == 0) break;
        if (!is_pointer(f, k) || !is_pointer(f, k + 1)) return false;
        LevelZone z;
        z.name = f.data_string(uint32_t(f.data_word(k)));
        z.folder = lower(z.name);
        for (uint32_t r = uint32_t(f.data_word(k + 1));; r += 16) {
            if (r >= f.data_words()) return false;
            if (f.data_word(r) == 0) break;
            if (!is_pointer(f, r) || r + 16 > f.data_words()) return false;
            LevelRoom room;
            room.name = f.data_string(uint32_t(f.data_word(r)));
            room.folder = lower(room.name);
            for (uint32_t i = 0; i < 15; ++i) room.words[i] = uint32_t(f.data_word(r + 1 + i));
            z.rooms.push_back(room);
        }
        t.zones.push_back(z);
    }
    if (t.zones.empty()) return false;
    out = t;
    return true;
}

}  // namespace

bool LevelTable::find(const std::string& room_path, int& zone, int& room) const {
    const std::string p = lower(room_path);
    const size_t slash = p.find('/');
    if (slash == std::string::npos) return false;
    const std::string zf = p.substr(0, slash), rf = p.substr(slash + 1);
    for (size_t z = 0; z < zones.size(); ++z) {
        if (zones[z].folder != zf) continue;
        for (size_t r = 0; r < zones[z].rooms.size(); ++r)
            if (zones[z].rooms[r].folder == rf) {
                zone = int(z);
                room = int(r);
                return true;
            }
    }
    return false;
}

std::string LevelTable::room_path(int zone, int room) const {
    if (zone < 0 || size_t(zone) >= zones.size()) return {};
    const LevelZone& z = zones[size_t(zone)];
    if (room < 0 || size_t(room) >= z.rooms.size()) return {};
    return z.folder + "/" + z.rooms[size_t(room)].folder;
}

LevelTable parse_level_table(const ScriptFile& f) {
    // Skript 0 weist die Adresse der Gebietstabelle einer Spielvariable zu (silver-sct: level_scene_names_pp).
    LevelTable t;
    for (const Script& s : f.scripts)
        for (const ScriptStmt& st : s.body) {
            if (st.kind != ScriptStmtKind::Assign || st.target.kind != ScriptOperandKind::GameVar) continue;
            if (st.expr.items.size() != 1 || st.expr.items[0].kind != ScriptItemKind::Operand) continue;
            const ScriptOperand& op = st.expr.items[0].operand;
            if (op.kind == ScriptOperandKind::AddrOf && read_zone_table(f, op.value, t)) return t;
        }
    throw std::runtime_error("levels.sct: keine Gebietstabelle gefunden");
}

LevelTable load_level_table(const GameData& data) {
    std::vector<uint8_t> file = read_file(data.path("levels/levels.sct"));
    return parse_level_table(parse_script({file.data(), file.size()}));
}

std::vector<RoomExit> room_exits(const RoomGeometry& g, const RoomWalkData& w, const LevelTable& levels) {
    std::vector<RoomExit> out;
    for (const DoorFace& df : w.door_faces) {
        RoomExit e;
        e.exit = df.exit;
        e.record = df.record < w.doors.size() ? int(df.record) : -1;
        e.face = df.face;
        e.target_zone = df.target_zone;
        e.target_room = df.target_room;
        e.target_exit = df.target_exit;
        e.target = levels.room_path(df.target_zone, df.target_room);
        const RoomFace& f = g.faces[df.face];
        Vec3 c;
        for (uint32_t i = 0; i < f.vertex_count; ++i) {
            const Vec3& v = g.vertices[g.indices[f.first_index + i]];
            e.polygon.push_back(v);
            c.x += v.x, c.y += v.y, c.z += v.z;
        }
        if (f.vertex_count) c = {c.x / f.vertex_count, c.y / f.vertex_count, c.z / f.vertex_count};
        e.center = c;
        e.walk_to = c;
        e.beyond = c;
        if (e.record >= 0 && !w.doors[size_t(e.record)].empty()) {
            e.walk_to = w.doors[size_t(e.record)].center();
            e.beyond = w.doors[size_t(e.record)].point_b();
        }
        out.push_back(e);
    }
    return out;
}

bool find_arrival(const RoomWalkData& w, int exit_number, Arrival& out) {
    for (const DoorFace& df : w.door_faces) {
        if (df.exit != exit_number || df.record >= w.doors.size()) continue;
        const DoorRecord& d = w.doors[df.record];
        if (d.empty()) continue;
        out.start = d.point_b();
        out.arrive = d.point_c();
        // Blickrichtung = Laufrichtung von B nach C in der Draufsicht (die Normalen im Satz zeigen uneinheitlich).
        const float dx = out.arrive.x - out.start.x, dz = out.arrive.z - out.start.z;
        const float l = std::sqrt(dx * dx + dz * dz);
        out.facing = l > 0 ? Vec3{dx / l, 0, dz / l} : Vec3{0, 0, 1};
        out.record = df.record;
        return true;
    }
    return false;
}

}  // namespace silver

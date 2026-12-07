#include "game/room.h"

#include <cmath>
#include <stdexcept>

#include "assets/game_data.h"
#include "core/file.h"

namespace silver::game {

const RoomExit* Room::exit(int number) const {
    for (const RoomExit& e : exits)
        if (e.exit == number) return &e;
    return nullptr;
}

std::unique_ptr<Room> load_room(const GameData& data, const LevelTable& levels, const std::string& name, int variant) {
    const size_t slash = name.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= name.size())
        throw std::runtime_error("Raum als gebiet/raum erwartet: " + name);
    std::unique_ptr<Room> r(new Room);
    r->name = name;
    r->zone = name.substr(0, slash);
    r->pak_path = data.room_variant_pak(name, variant);
    r->variant = r->pak_path == data.room_pak(name) ? 0 : variant;
    r->pak_file = read_file(r->pak_path);
    r->pak = parse_room_pak({r->pak_file.data(), r->pak_file.size()});
    r->data = parse_room_data(r->pak);
    r->walk = parse_room_walk(r->data.geometry);
    r->mesh = NavMesh(r->data.geometry, r->walk);
    r->width = r->pak.background.image.width;
    r->height = r->pak.background.image.height;
    r->projection = make_projection(r->data.camera, r->width, r->height);
    r->exits = room_exits(r->data.geometry, r->walk, levels);
    const RoomGeometry& g = r->data.geometry;
    for (const RoomFace& f : g.faces) {
        if ((f.flags & 0xff) != 4) continue;
        RoomZone z;
        z.type = int((f.flags >> 8) & 0xff);
        for (uint16_t i = 0; i < f.vertex_count; ++i) {
            const size_t k = size_t(f.first_index) + i;
            if (k < g.indices.size() && g.indices[k] < g.vertices.size()) z.polygon.push_back(g.vertices[g.indices[k]]);
        }
        for (const Vec3& v : z.polygon) z.center = z.center + v * (1.0f / float(z.polygon.size()));
        if (!z.polygon.empty()) r->zones.push_back(z);
    }
    const std::string room_name = name.substr(slash + 1);
    const std::string sct = data.path("levels/" + name + "/" + room_name + ".sct");
    if (file_exists(sct)) {
        r->script_file = read_file(sct);
        r->script = parse_script({r->script_file.data(), r->script_file.size()});
        r->has_script = true;
    }
    return r;
}

const RoomZone* strike_zone(const std::vector<RoomZone>& zones, const Vec3& from, const Vec3& to, Vec3* at) {
    const Vec3 d = to - from;
    const RoomZone* best = nullptr;
    float best_t = 2;
    for (const RoomZone& z : zones) {
        if (z.type < 18 || z.type > 25 || z.polygon.size() < 3) continue;
        const Vec3 u = z.polygon[1] - z.polygon[0], v = z.polygon[2] - z.polygon[0];
        const Vec3 n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const float along = n.x * d.x + n.y * d.y + n.z * d.z;
        if (std::fabs(along) < 1e-6f) continue;
        const Vec3 o = z.polygon[0] - from;
        const float t = (n.x * o.x + n.y * o.y + n.z * o.z) / along;
        if (t < 0 || t > 1 || t >= best_t) continue;
        const Vec3 p = from + d * t;
        // Punkt im Vieleck: gerade/ungerade in der Ebene, in der die Fläche am größten ist.
        const float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
        const bool drop_x = ax >= ay && ax >= az, drop_y = !drop_x && ay >= az;
        auto first = [&](const Vec3& q) { return drop_x ? q.y : q.x; };
        auto second = [&](const Vec3& q) { return drop_x || drop_y ? q.z : q.y; };
        bool inside = false;
        for (size_t i = 0, j = z.polygon.size() - 1; i < z.polygon.size(); j = i++) {
            const Vec3 &a = z.polygon[i], &b = z.polygon[j];
            if ((second(a) > second(p)) == (second(b) > second(p))) continue;
            if (first(p) < (first(b) - first(a)) * (second(p) - second(a)) / (second(b) - second(a)) + first(a))
                inside = !inside;
        }
        if (!inside) continue;
        best = &z, best_t = t;
        if (at) *at = p;
    }
    return best;
}

}  // namespace silver::game

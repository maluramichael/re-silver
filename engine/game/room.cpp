#include "game/room.h"

#include <algorithm>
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
    // Nicht über den Pfadvergleich: bei Räumen nur mit rep1.pak (rain/scaledn1) ist die Variante zugleich die erste
    // PAK.
    r->variant = data.has_variant(name, variant) ? variant : 0;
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

namespace {
// Punkt im Vieleck: gerade/ungerade in der Ebene, in der die Fläche mit Normale n am größten ist.
bool inside_polygon(const std::vector<Vec3>& polygon, const Vec3& n, const Vec3& p) {
    const float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
    const bool drop_x = ax >= ay && ax >= az, drop_y = !drop_x && ay >= az;
    auto first = [&](const Vec3& q) { return drop_x ? q.y : q.x; };
    auto second = [&](const Vec3& q) { return drop_x || drop_y ? q.z : q.y; };
    bool inside = false;
    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const Vec3 &a = polygon[i], &b = polygon[j];
        if ((second(a) > second(p)) == (second(b) > second(p))) continue;
        if (first(p) < (first(b) - first(a)) * (second(p) - second(a)) / (second(b) - second(a)) + first(a))
            inside = !inside;
    }
    return inside;
}
}  // namespace

ShotHit shot_hit(const RoomGeometry& g, const std::vector<Vec3>& normals, const Vec3& from, const Vec3& to,
                 const std::function<bool(int exit)>& door_solid) {
    ShotHit best;
    float best_t = 2;
    const Vec3 d = to - from;
    const float lo[3] = {std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z)};
    const float hi[3] = {std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z)};
    std::vector<Vec3> polygon;
    for (const RoomFace& f : g.faces) {
        if (lo[0] > f.max[0] || hi[0] < f.min[0] || lo[1] > f.max[1] || hi[1] < f.min[1] || lo[2] > f.max[2] ||
            hi[2] < f.min[2] || f.group >= normals.size())
            continue;
        const Vec3& n = normals[f.group];
        const float along = n.x * d.x + n.y * d.y + n.z * d.z;
        if (along >= 0) continue;  // von hinten oder entlang der Fläche
        const float t = -(n.x * from.x + n.y * from.y + n.z * from.z + f.plane_d) / along;
        if (t < 0 || t > 1 || t >= best_t) continue;
        if ((f.flags & 0xff) == 3 && !door_solid(int((f.flags >> 24) & 0xf))) continue;
        polygon.clear();
        for (uint16_t i = 0; i < f.vertex_count; ++i) {
            const size_t k = size_t(f.first_index) + i;
            if (k < g.indices.size() && g.indices[k] < g.vertices.size()) polygon.push_back(g.vertices[g.indices[k]]);
        }
        const Vec3 at = from + d * t;
        if (polygon.size() < 3 || !inside_polygon(polygon, n, at)) continue;
        best_t = t;
        best.hit = true;
        best.kind = int((f.flags >> 8) & 0xff);
        best.at = at;
    }
    return best;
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
        if (!inside_polygon(z.polygon, n, p)) continue;
        best = &z, best_t = t;
        if (at) *at = p;
    }
    return best;
}

}  // namespace silver::game

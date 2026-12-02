#include "game/room.h"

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

}  // namespace silver::game

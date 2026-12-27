#include "world/room_walk.h"

#include <stdexcept>
#include <string>

namespace silver {
namespace {

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error("Laufdaten: " + what);
}

Vec3 read_vec(ByteReader& r) {
    Vec3 v;
    v.x = r.read<float>();
    v.y = r.read<float>();
    v.z = r.read<float>();
    return v;
}

}  // namespace

RoomWalkData parse_room_walk(const RoomGeometry& g) {
    RoomWalkData w;
    for (uint32_t i = 0; i < g.faces.size(); ++i)
        if (g.faces[i].is_floor()) w.floor_faces.push_back(i);

    // Türsätze im Kopf: header_rest beginnt bei 0x2c, dort die erste Türfläche, ab 0x30 acht Plätze zu 128 Byte.
    ByteView h = g.header_rest;
    w.first_door_face = h.read<uint32_t>(0);
    const uint32_t slots = (uint32_t(h.size) - 4) / 128;
    const uint32_t k = g.special_count < slots ? g.special_count : slots;
    for (uint32_t i = 0; i < k; ++i) {
        DoorRecord d;
        const size_t o = 4 + 128 * size_t(i);
        d.kind = h.read<uint32_t>(o);
        for (int j = 0; j < 31; ++j) d.raw[j] = h.read<float>(o + 4 + 4 * size_t(j));
        w.doors.push_back(d);
    }

    for (uint32_t i = 0; i < g.faces.size(); ++i) {
        const RoomFace& f = g.faces[i];
        if ((f.flags & 0xff) != 3) continue;
        DoorFace df;
        df.face = i;
        df.target_zone = uint8_t(f.unknown);
        df.target_room = uint8_t(f.unknown >> 8);
        df.target_exit = uint8_t(f.unknown >> 16);
        df.exit = uint8_t((f.unknown >> 24) & 0x0f);
        df.record = uint8_t(f.unknown >> 28);
        w.door_faces.push_back(df);
    }

    // Rest nach den Ecken.
    ByteReader r(g.tail);
    if (g.count_d > r.remaining() / 12) fail("Zahl der Ebenen unplausibel");
    w.plane_normals.resize(g.count_d);
    for (Vec3& n : w.plane_normals) n = read_vec(r);
    for (const RoomFace& f : g.faces)
        if (f.group >= w.plane_normals.size()) fail("Gruppe ohne Ebene");
    if (g.count_e > 10000) fail("Zahl E unplausibel");
    r.skip(60 * size_t(g.count_e));  // Inhalt offen (Punkt, Richtung, Zahlen)

    const uint32_t floors = r.u32();
    const uint32_t boundary_count = r.u32();
    const uint32_t step_count = r.u32();
    const uint32_t portal_count = r.u32();
    r.skip(7 * 4);  // 0 und Zeiger
    if (floors != w.floor_faces.size()) fail("Bodenzahl im Kopf passt nicht zu den Bodenflächen");
    if (portal_count > 100000 || boundary_count > 100000 || step_count > 100000) fail("Zähler unplausibel");

    const size_t vcount = g.vertices.size();
    w.portals.resize(portal_count);
    for (WalkPortal& p : w.portals) {
        p.v0 = r.u32();
        p.v1 = r.u32();
        p.normal = read_vec(r);
        p.floor_a = r.u32();
        p.floor_b = r.u32();
        p.length = r.u32();
        p.flag = r.u32();
        if (p.v0 >= vcount || p.v1 >= vcount || p.floor_a >= floors || p.floor_b >= floors)
            fail("Übergang zeigt außerhalb");
    }
    w.boundaries.resize(boundary_count);
    for (WalkBoundary& b : w.boundaries) {
        b.v0 = r.u32();
        b.v1 = r.u32();
        b.normal = read_vec(r);
        b.tangent = read_vec(r);
        b.length = r.u32();
        b.kind = r.u32();
        if (b.v0 >= vcount || b.v1 >= vcount) fail("Randkante zeigt außerhalb");
    }
    w.steps.resize(step_count);
    for (WalkStep& s : w.steps) {
        s.floor_a = r.u32();
        s.floor_b = r.u32();
        s.edge_a = r.u32();
        s.edge_b = r.u32();
        s.normal_a = read_vec(r);
        s.normal_b = read_vec(r);
        s.unknown = r.u32();
        s.kind = r.u32();
        if (s.floor_a >= floors || s.floor_b >= floors || s.edge_a >= boundary_count || s.edge_b >= boundary_count)
            fail("Stufe zeigt außerhalb");
    }
    return w;
}

}  // namespace silver

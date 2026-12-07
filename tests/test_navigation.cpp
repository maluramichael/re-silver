// Navigation und Ausgänge (world/room_walk.h, world/navigation.h, world/exits.h) gegen alle 308 PAK und
// levels/levels.sct. Hält die Befunde aus docs/module-navigation.md fest.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include "assets/game_data.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "world/exits.h"
#include "world/navigation.h"
#include "world/room_walk.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

float dist(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Liegt p (Draufsicht) auf einer Kante des Polygons (Abstand <= eps)?
bool on_boundary(const std::vector<Vec3>& poly, const Vec3& p, float eps) {
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const float ax = poly[j].x, az = poly[j].z, bx = poly[i].x, bz = poly[i].z;
        const float dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz;
        float t = l2 > 0 ? ((p.x - ax) * dx + (p.z - az) * dz) / l2 : 0;
        t = std::max(0.0f, std::min(1.0f, t));
        const float ex = ax + dx * t - p.x, ez = az + dz * t - p.z;
        if (ex * ex + ez * ez <= eps * eps) return true;
    }
    return false;
}

// "levels/gebiet/raum/datei.pak" → gebiet, raum, datei (klein)
void split_pak(const std::string& path, std::string& zone, std::string& room, std::string& file) {
    std::string p = path;
    for (char& c : p) c = char(c == '\\' ? '/' : std::tolower(static_cast<unsigned char>(c)));
    const size_t a = p.rfind("/levels/");
    const std::string rel = p.substr(a + 8);
    const size_t s1 = rel.find('/'), s2 = rel.find('/', s1 + 1);
    zone = rel.substr(0, s1);
    room = rel.substr(s1 + 1, s2 - s1 - 1);
    file = rel.substr(s2 + 1, rel.size() - s2 - 5);
}

// Feste Zahl in einem Ausdruck (genau ein Glied der Art Int)?
bool const_int(const ScriptExpr& e, int32_t& v) {
    if (e.items.size() != 1 || e.items[0].kind != ScriptItemKind::Int) return false;
    v = e.items[0].value;
    return true;
}

// Sammelt Punkte aus Aufrufen von Funktion func (silver-sct: 24 char_walk_to(figur, x, y, z), 8 create_waypoint(x,
// y, z)), deren Koordinaten feste Zahlen sind; first = Index des x-Arguments.
void collect_points(const std::vector<ScriptStmt>& body, uint32_t func, size_t first, std::vector<Vec3>& out) {
    for (const ScriptStmt& s : body) {
        if (s.kind == ScriptStmtKind::Call && s.target.kind == ScriptOperandKind::Call && s.target.value == func &&
            s.target.args.size() >= first + 3) {
            int32_t x, y, z;
            if (const_int(s.target.args[first], x) && const_int(s.target.args[first + 1], y) &&
                const_int(s.target.args[first + 2], z))
                out.push_back({float(x), float(y), float(z)});
        }
        collect_points(s.body, func, first, out);
    }
}

struct RoomInfo {
    RoomWalkData walk;
    NavMesh mesh;
    std::vector<RoomExit> exits;
};

}  // namespace

SILVER_TEST_DATA(navigation_room_list) {
    GameData data(game_dir);
    const std::vector<std::string> rooms = list_rooms(data);
    std::set<std::string> unique(rooms.begin(), rooms.end());
    check(unique.size() == rooms.size(), "Raumliste ohne Doppel (" + std::to_string(rooms.size()) + " Räume)");
    check(rooms.size() == 280, "308 PAK liegen in 280 Raumordnern");
    check(unique.count("rain/scaledn1") == 1, "rain/scaledn1 (nur rep1.pak) steht in der Raumliste");
    check(file_exists(data.room_pak("rain/scaledn1")), "room_pak(rain/scaledn1) findet rep1.pak");
    size_t paks = 0, multi = 0;
    for (const std::string& r : rooms) {
        const size_t n = data.room_paks(r).size();
        paks += n;
        multi += n > 1;
    }
    check(paks == 308 && multi == 26, "PAK je Ordner: " + std::to_string(paks) + " PAK, " + std::to_string(multi) +
                                          " Ordner mit mehreren (erwartet 308, 26)");
}

SILVER_TEST_DATA(navigation_levels_table) {
    GameData data(game_dir);
    LevelTable t = load_level_table(data);
    check(t.zones.size() == 13, "levels.sct: 13 Gebiete (" + std::to_string(t.zones.size()) + ")");
    if (t.zones.size() < 13) return;
    check(t.zones[0].name == "ATRO" && t.zones[3].name == "GNO" && t.zones[12].name == "OUTRO",
          "Gebietsreihenfolge ATRO, ..., GNO (3), ..., OUTRO (12) wie silver-sct levels.md");
    check(t.zones[3].rooms.size() == 31 && t.zones[3].rooms[0].folder == "boilarea" &&
              t.zones[3].rooms[1].folder == "boilintr",
          "GNO: 31 Räume, 0 = BOILAREA, 1 = BOILINTR");
    int z = -1, r = -1;
    check(t.find("gno/screen1", z, r) && z == 3 && r == 16, "gno/screen1 ist Gebiet 3, Raum 16");
    size_t total = 0;
    for (const LevelZone& zone : t.zones) total += zone.rooms.size();
    std::printf("     %zu Räume in der Tabelle\n", total);
}

SILVER_TEST_DATA(navigation_boilarea) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    std::vector<uint8_t> file = read_file(data.room_pak("gno/boilarea"));
    RoomPak pak = parse_room_pak(view(file));
    RoomData rd = parse_room_data(pak);
    RoomWalkData w = parse_room_walk(rd.geometry);
    check(w.floor_faces.size() == 23 && w.portals.size() == 21 && w.boundaries.size() == 72 && w.steps.empty(),
          "gno/boilarea: 23 Böden, 21 Übergänge, 72 Randkanten, keine Stufen");
    check(w.doors.size() == 3 && w.door_faces.size() == 3 && w.first_door_face == 1638,
          "gno/boilarea: 3 Türsätze, Türflächen ab 1638");
    std::vector<RoomExit> ex = room_exits(rd.geometry, w, levels);
    std::map<int, RoomExit> by_exit;
    for (const RoomExit& e : ex) by_exit[e.exit] = e;
    // Fläche 1638: 0x11000103, 1639: 0x00001003, 1640: 0x22010a03
    check(by_exit.count(1) && by_exit[1].target == "gno/boilintr" && by_exit[1].target_exit == 0 &&
              by_exit[1].record == 1,
          "Ausgang 1 führt nach gno/boilintr, Ankunft dort Ausgang 0 (Skript: set_scene_overwrite_act(gno, boilintr, "
          "1))");
    check(by_exit.count(0) && by_exit[0].target == "gno/screen1" && by_exit[2].target == "gno/goingdwn" &&
              by_exit[2].target_exit == 1,
          "Ausgang 0 nach gno/screen1, Ausgang 2 nach gno/goingdwn (Ausgang 1)");

    NavMesh mesh(rd.geometry, w);
    const CameraProjection proj = make_projection(rd.camera, pak.background.image.width, pak.background.image.height);
    FloorHit hit = pick_floor(mesh, proj, 120, 250, 0, 0);  // Boden links vorn (Bild nav-gno-boilarea-weg.png)
    check(hit.hit && hit.floor == 6, "Klick (120, 250) trifft Boden 6");
    check(!pick_floor(mesh, proj, 320, 240, 0, 0).hit, "Klick auf den Kessel (Bildmitte) trifft keinen Boden");
    if (hit.hit) {
        float sx, sy, depth;
        proj.project(hit.point, sx, sy, depth);
        check(std::fabs(sx - 120.5f) < 0.5f && std::fabs(sy - 250.5f) < 0.5f,
              "Trefferpunkt projiziert zurück auf den Pixel");
        check(std::fabs(mesh.height_at(hit.floor, hit.point.x, hit.point.z) - hit.point.y) < 0.5f,
              "Bodenhöhe am Treffer = Treffer-y");
    }
}

// Skriptkoordinaten sind Weltkoordinaten der Raumgeometrie: feste Ziele von char_walk_to und create_waypoint
// liegen auf einem Boden des Raums (y = Bodenhöhe).
SILVER_TEST_DATA(navigation_script_points) {
    GameData data(game_dir);
    size_t points = 0, on_floor = 0, near_floor = 0, rooms_with = 0;
    for (const std::string& room : list_rooms(data)) {
        const std::string name = room.substr(room.find('/') + 1);
        std::string rel = "levels/";
        rel += room;
        rel += "/";
        rel += name;
        const std::string sct = data.path(rel + ".sct");
        if (!file_exists(sct)) continue;
        std::vector<uint8_t> sfile = read_file(sct);
        ScriptFile sf = parse_script(view(sfile));
        std::vector<Vec3> pts;
        for (const Script& s : sf.scripts) {
            if (s.parent >= 0) continue;
            collect_points(s.body, 24, 1, pts);
            collect_points(s.body, 8, 0, pts);
        }
        if (pts.empty()) continue;
        ++rooms_with;
        std::vector<uint8_t> file = read_file(data.room_pak(room));
        RoomPak pak = parse_room_pak(view(file));
        RoomData rd = parse_room_data(pak);
        RoomWalkData w = parse_room_walk(rd.geometry);
        NavMesh mesh(rd.geometry, w);
        for (const Vec3& p : pts) {
            ++points;
            const int f = mesh.floor_at(p.x, p.z, p.y);
            if (f >= 0 && std::fabs(mesh.height_at(f, p.x, p.z) - p.y) < 30) ++on_floor;
            Vec3 g;
            if (mesh.ground(p, g) && dist(g, p) < 100)
                ++near_floor;
            else if (points - near_floor <= 40)
                std::printf("     %s: Ziel %.0f %.0f %.0f, nächster Boden %.0f entfernt\n", room.c_str(), p.x, p.y, p.z,
                            dist(g, p));
        }
    }
    std::printf("     %zu feste Punkte in %zu Räumen: auf einem Boden (Höhe auf 30 genau) %zu, näher als 100 %zu\n",
                points, rooms_with, on_floor, near_floor);
    check(points > 100 && on_floor * 100 >= points * 80,
          "char_walk_to/create_waypoint: mindestens 80 % der festen Ziele liegen auf einem Boden");
    check(near_floor * 100 >= points * 85,
          "85 % der festen Ziele liegen höchstens 100 Einheiten neben einem Boden (Rest meist verdante/dockside: "
          "Wegpunkte 1000 bis 2100 über dem Boden, vermutet Flugwege)");
}

SILVER_TEST_DATA(navigation_all_rooms) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    const std::vector<std::string> room_list = list_rooms(data);
    const std::set<std::string> room_set(room_list.begin(), room_list.end());
    std::vector<std::string> files = data.find("pak");

    size_t rooms = 0, parse_fail = 0, no_floor = 0, faces = 0, plane_ok = 0, plane_d_ok = 0;
    size_t portals = 0, portal_ok = 0, steps = 0, step_ok = 0, boundary_len_ok = 0, boundaries = 0;
    size_t record_unique = 0, single_component = 0;
    size_t ray_rooms = 0, ray_center_hit = 0, ray_grid = 0, ray_grid_hit = 0, roundtrip_bad = 0;
    size_t pick_tests = 0, pick_ok = 0, pick_rooms = 0;
    size_t path_tests = 0, path_found = 0, path_valid = 0, path_bad_samples = 0;
    size_t exits = 0, exit_room_ok = 0, exit_door_ok = 0, reciprocal = 0, reciprocal_tested = 0;
    size_t arrive_on_floor = 0, arrive_reachable = 0;
    std::set<std::string> missing_targets;
    std::map<std::string, RoomInfo> infos;  // "gebiet/raum/datei"

    for (const std::string& f : files) {
        std::string zone, room, name;
        split_pak(f, zone, room, name);
        ++rooms;
        try {
            std::vector<uint8_t> file = read_file(f);
            RoomPak pak = parse_room_pak(view(file));
            RoomData rd = parse_room_data(pak);
            const RoomGeometry& g = rd.geometry;
            RoomWalkData w = parse_room_walk(g);
            if (w.floor_faces.empty()) {
                ++no_floor;
                continue;
            }

            // Ebenen: Flächennormale (Newell) parallel zur Ebene ihrer Gruppe, n . v + d = 0.
            for (const RoomFace& face : g.faces) {
                ++faces;
                Vec3 n;
                for (uint32_t i = 0; i < face.vertex_count; ++i) {
                    const Vec3& a = g.vertices[g.indices[face.first_index + i]];
                    const Vec3& b = g.vertices[g.indices[face.first_index + (i + 1) % face.vertex_count]];
                    n.x += (a.y - b.y) * (a.z + b.z);
                    n.y += (a.z - b.z) * (a.x + b.x);
                    n.z += (a.x - b.x) * (a.y + b.y);
                }
                const float l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
                const Vec3& pn = w.plane_normals[face.group];
                if (l > 0 && std::fabs((n.x * pn.x + n.y * pn.y + n.z * pn.z) / l) > 0.99f) {
                    ++plane_ok;
                    const Vec3& v = g.vertices[g.indices[face.first_index]];
                    if (std::fabs(pn.x * v.x + pn.y * v.y + pn.z * v.z + face.plane_d) < 2) ++plane_d_ok;
                }
            }

            NavMesh mesh(g, w);
            // Übergänge auf beiden Böden, Stufenkanten auf ihren Böden.
            for (const WalkPortal& p : w.portals) {
                ++portals;
                const Vec3 a = g.vertices[p.v0], b = g.vertices[p.v1];
                const auto& fa = mesh.floors()[p.floor_a].poly;
                const auto& fb = mesh.floors()[p.floor_b].poly;
                if (on_boundary(fa, a, 2) && on_boundary(fa, b, 2) && on_boundary(fb, a, 2) && on_boundary(fb, b, 2))
                    ++portal_ok;
            }
            for (const WalkBoundary& b : w.boundaries) {
                ++boundaries;
                if (std::fabs(dist(g.vertices[b.v0], g.vertices[b.v1]) - float(b.length)) < 2) ++boundary_len_ok;
            }
            for (const WalkStep& s : w.steps) {
                ++steps;
                const WalkBoundary& ea = w.boundaries[s.edge_a];
                const WalkBoundary& eb = w.boundaries[s.edge_b];
                const auto& fa = mesh.floors()[s.floor_a].poly;
                const auto& fb = mesh.floors()[s.floor_b].poly;
                if (on_boundary(fa, g.vertices[ea.v0], 2) && on_boundary(fa, g.vertices[ea.v1], 2) &&
                    on_boundary(fb, g.vertices[eb.v0], 2) && on_boundary(fb, g.vertices[eb.v1], 2))
                    ++step_ok;
            }
            std::set<int> recs;
            for (const DoorFace& df : w.door_faces) recs.insert(df.record);
            if (recs.size() == w.door_faces.size()) ++record_unique;
            if (mesh.component_count() == 1) ++single_component;

            // Strahl durch die Bildmitte und ein 5 x 5-Raster des Hintergrunds.
            const int bw = pak.background.image.width, bh = pak.background.image.height;
            const CameraProjection proj = make_projection(rd.camera, bw, bh);
            ++ray_rooms;
            Vec3 o, d;
            camera_ray(proj, bw * 0.5f, bh * 0.5f, o, d);
            if (mesh.raycast(o, d).hit) ++ray_center_hit;
            // Bodenpunkte, die im Bild liegen: Strahl durch ihren Pixel trifft einen Boden, nicht weiter weg.
            bool room_pick = false;
            for (size_t k = 0; k < mesh.floors().size(); ++k) {
                const NavFloor& nf = mesh.floors()[k];
                if (std::fabs(nf.normal.y) < 0.5f) continue;
                Vec3 p;
                int on = -1;
                if (!mesh.ground(nf.centroid, p, &on) || on != int(k)) continue;
                float sx, sy, depth;
                if (!proj.project(p, sx, sy, depth, 10.0f) || sx < 0 || sy < 0 || sx >= bw || sy >= bh) continue;
                ++pick_tests;
                camera_ray(proj, sx, sy, o, d);
                const FloorHit h = mesh.raycast(o, d);
                if (h.hit && h.distance <= dist(o, p) + 1.0f) ++pick_ok, room_pick = true;
            }
            pick_rooms += room_pick;
            for (int gy = 1; gy <= 5; ++gy)
                for (int gx = 1; gx <= 5; ++gx) {
                    const float px = bw * gx / 6.0f, py = bh * gy / 6.0f;
                    camera_ray(proj, px, py, o, d);
                    FloorHit h = mesh.raycast(o, d);
                    ++ray_grid;
                    if (!h.hit) continue;
                    ++ray_grid_hit;
                    float sx, sy, depth;
                    if (!proj.project(h.point, sx, sy, depth) || std::fabs(sx - px) > 0.5f || std::fabs(sy - py) > 0.5f)
                        ++roundtrip_bad;
                }

            // Weg zwischen zwei weit auseinanderliegenden Böden des größten Gebiets.
            std::map<int, int> comp_size;
            for (const NavFloor& nf : mesh.floors()) ++comp_size[nf.component];
            int big = 0;
            for (const auto& c : comp_size)
                if (c.second > comp_size[big]) big = c.first;
            int fa = -1, fb = -1;
            for (size_t k = 0; k < mesh.floors().size(); ++k)
                if (mesh.floors()[k].component == big && std::fabs(mesh.floors()[k].normal.y) > 0.5f) {
                    fa = int(k);
                    break;
                }
            float farthest = -1;
            for (size_t k = 0; fa >= 0 && k < mesh.floors().size(); ++k) {
                const NavFloor& nf = mesh.floors()[k];
                if (nf.component != big || std::fabs(nf.normal.y) < 0.5f) continue;
                const float dd = dist(nf.centroid, mesh.floors()[size_t(fa)].centroid);
                if (dd > farthest) farthest = dd, fb = int(k);
            }
            // Dazu bis zu 40 weitere Paare aus dem größten Gebiet (feste Pseudozufallsfolge).
            std::vector<int> walkable;
            for (size_t k = 0; k < mesh.floors().size(); ++k)
                if (mesh.floors()[k].component == big && std::fabs(mesh.floors()[k].normal.y) > 0.5f)
                    walkable.push_back(int(k));
            std::vector<std::pair<int, int>> pairs;
            if (fa >= 0 && fb >= 0) pairs.push_back({fa, fb});
            uint32_t seed = uint32_t(rooms) * 2654435761u;
            for (int i = 0; i < 40 && walkable.size() > 1; ++i) {
                seed = seed * 1664525u + 1013904223u;
                const int x = walkable[(seed >> 8) % walkable.size()];
                seed = seed * 1664525u + 1013904223u;
                const int y = walkable[(seed >> 8) % walkable.size()];
                if (x != y) pairs.push_back({x, y});
            }
            for (const auto& pr : pairs) {
                ++path_tests;
                Vec3 a, b;
                mesh.ground(mesh.floors()[size_t(pr.first)].centroid, a);
                mesh.ground(mesh.floors()[size_t(pr.second)].centroid, b);
                NavPath path = mesh.find_path(a, b);
                if (path.found) {
                    ++path_found;
                    // Jede Strecke des Pfads liegt in der Draufsicht auf Böden des Korridors.
                    size_t bad = 0;
                    for (size_t i = 1; i < path.points.size(); ++i) {
                        const Vec3 p = path.points[i - 1], q = path.points[i];
                        const int n = 1 + int(dist(p, q) / 10);
                        for (int s = 0; s <= n; ++s) {
                            const float t = float(s) / n;
                            const float x = p.x + (q.x - p.x) * t, z = p.z + (q.z - p.z) * t;
                            bool in = false;
                            for (uint32_t c : path.corridor) in = in || mesh.contains_xz(int(c), x, z, 3.0f);
                            if (!in) ++bad;
                        }
                    }
                    const bool ends = dist(path.points.front(), a) < 1 && dist(path.points.back(), b) < 1;
                    if (bad == 0 && ends)
                        ++path_valid;
                    else if (path_bad_samples < 5)
                        std::printf("     Pfad %s/%s/%s: %zu Proben neben dem Korridor, Enden %s\n", zone.c_str(),
                                    room.c_str(), name.c_str(), bad, ends ? "ok" : "falsch");
                    path_bad_samples += bad;
                } else {
                    std::printf("     kein Pfad in %s/%s/%s\n", zone.c_str(), room.c_str(), name.c_str());
                }
            }

            RoomInfo info;
            info.exits = room_exits(g, w, levels);
            info.mesh = mesh;
            info.walk = std::move(w);
            std::string key = zone;
            key += "/";
            key += room;
            key += "/";
            key += name;
            infos[key] = std::move(info);
        } catch (const std::exception& e) {
            ++parse_fail;
            std::printf("     %s/%s/%s: %s\n", zone.c_str(), room.c_str(), name.c_str(), e.what());
        }
    }

    // Ausgänge: Ziel existiert, Zielausgang existiert, Gegenrichtung.
    for (const auto& it : infos) {
        for (const RoomExit& e : it.second.exits) {
            ++exits;
            if (e.target.empty() || !room_set.count(e.target)) {
                missing_targets.insert(it.first + " -> " + (e.target.empty() ? "?" : e.target));
                continue;
            }
            ++exit_room_ok;
            const std::string tname = e.target.substr(e.target.find('/') + 1);
            auto t = infos.find(e.target + "/" + tname);
            if (t == infos.end()) t = infos.find(e.target + "/rep1");
            if (t == infos.end()) continue;
            Arrival arr;
            if (find_arrival(t->second.walk, e.target_exit, arr)) {
                ++exit_door_ok;
                // Ankunftspunkt (Türsatz C) liegt auf einem Boden des Zielraums, der Weg von B nach C ist begehbar.
                Vec3 gc, gb;
                int fc = -1, fb = -1;
                if (t->second.mesh.ground(arr.arrive, gc, &fc) && dist(gc, arr.arrive) < 20) ++arrive_on_floor;
                if (t->second.mesh.ground(arr.start, gb, &fb) && fc >= 0 && dist(gb, arr.start) < 20 &&
                    t->second.mesh.floors()[size_t(fb)].component == t->second.mesh.floors()[size_t(fc)].component)
                    ++arrive_reachable;
            }
            // Gegenrichtung: führt der Zielausgang zurück in diesen Raum und auf diese Ausgangsnummer?
            const std::string here = it.first.substr(0, it.first.rfind('/'));
            for (const RoomExit& back : t->second.exits)
                if (back.exit == e.target_exit) {
                    ++reciprocal_tested;
                    if (back.target == here && back.target_exit == e.exit) ++reciprocal;
                    break;
                }
        }
    }
    for (const std::string& m : missing_targets) std::printf("     Ziel fehlt: %s\n", m.c_str());

    std::printf("     %zu PAK, Flächen %zu (Ebene passt %zu, n.v+d=0 %zu)\n", rooms, faces, plane_ok, plane_d_ok);
    std::printf(
        "     Übergänge %zu (auf beiden Böden %zu), Stufen %zu (Kanten auf den Böden %zu), Randkanten %zu "
        "(Länge passt %zu)\n",
        portals, portal_ok, steps, step_ok, boundaries, boundary_len_ok);
    std::printf(
        "     zusammenhängend %zu, Strahl Bildmitte %zu von %zu, Raster %zu von %zu (Rückprojektion falsch %zu)\n",
        single_component, ray_center_hit, ray_rooms, ray_grid_hit, ray_grid, roundtrip_bad);
    std::printf("     Klick auf sichtbare Bodenmitten: %zu von %zu treffen, Räume mit Treffer %zu\n", pick_ok,
                pick_tests, pick_rooms);
    std::printf("     Wege %zu, gefunden %zu, gültig %zu\n", path_tests, path_found, path_valid);
    std::printf("     Ausgänge %zu, Zielraum vorhanden %zu, Zielausgang vorhanden %zu, Gegenrichtung %zu von %zu\n",
                exits, exit_room_ok, exit_door_ok, reciprocal, reciprocal_tested);
    std::printf("     Ankunft: Punkt C auf dem Boden %zu, B und C im selben Gebiet %zu (von %zu)\n", arrive_on_floor,
                arrive_reachable, exit_door_ok);

    check(parse_fail == 0, "Laufdaten aller 308 PAK lesbar (" + std::to_string(parse_fail) + " Fehler)");
    check(rooms == 308 && no_floor == 0, "jeder Raum hat Bodenflächen");
    check(faces > 0 && plane_ok * 1000 >= faces * 998 && plane_d_ok + 100 >= plane_ok,
          "Ebenennormalen je Gruppe passen zu den Flächen (n . v + d = 0)");
    check(portals > 0 && portal_ok + 1 >= portals, "Übergänge liegen auf Kanten beider Böden (höchstens 1 Ausnahme)");
    check(steps > 0 && step_ok == steps, "Stufen: Randkanten liegen auf ihren Böden");
    check(boundary_len_ok * 100 >= boundaries * 99, "Randkanten: Längenfeld = Kantenlänge (99 %)");
    check(record_unique == rooms, "Türsatz-Index der Türflächen je Raum eindeutig");
    // Die Bildmitte liegt oft auf Möbeln oder Wänden: Böden sind dort ausgespart (Bilder in docs/module-navigation.md).
    check(ray_center_hit * 100 >= ray_rooms * 35,
          "Strahl durch die Bildmitte trifft in mindestens 35 % der Räume den Boden");
    check(pick_tests > 0 && pick_ok == pick_tests && pick_rooms == ray_rooms,
          "Strahl durch den Pixel jeder sichtbaren Bodenmitte trifft einen Boden (nicht dahinter), in allen Räumen");
    check(roundtrip_bad == 0, "Bodentreffer projizieren auf ihren Pixel zurück");
    check(path_found == path_tests && path_valid == path_tests,
          "Wegsuche: verbundene Pfade in jedem Raum (weitestes Paar und bis zu 40 Zufallspaare)");
    check(exits > 700 && missing_targets.size() <= 1,
          "Ausgänge zeigen auf existierende Räume (Ausnahme winter/turt -> inturt)");
    check(exit_door_ok * 100 >= exit_room_ok * 95, "Zielausgang existiert im Zielraum (95 %)");
    check(reciprocal * 100 >= reciprocal_tested * 85, "Ausgänge führen meist zurück (85 %)");
    check(arrive_on_floor * 100 >= exit_door_ok * 95, "Ankunftspunkt liegt auf einem Boden des Zielraums (95 %)");
}

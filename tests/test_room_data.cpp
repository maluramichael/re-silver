// Abschnitte 3 bis 6 der Raumarchive (assets/room_data.h) gegen alle 308 PAK. Hält die belegten Eigenschaften
// fest, die docs/module-room.md nennt.
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>

#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "check.h"
#include "core/file.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

std::string short_name(const std::string& path) {
    size_t a = path.find("levels");
    return a == std::string::npos ? path : path.substr(a + 7);
}

// Quadrierter Abstand der Farbe (r, g, b) zum nächsten Eintrag der Palette (euklidisch).
int nearest(const Palette& pal, int r, int g, int b) {
    int best_d = 1 << 30;
    for (int i = 0; i < 256; ++i) {
        const int dr = pal.rgb[3 * i] - r, dg = pal.rgb[3 * i + 1] - g, db = pal.rgb[3 * i + 2] - b;
        const int d = dr * dr + dg * dg + db * db;
        if (d < best_d) best_d = d;
    }
    return best_d;
}

int dist2(const Palette& pal, int i, int r, int g, int b) {
    const int dr = pal.rgb[3 * i] - r, dg = pal.rgb[3 * i + 1] - g, db = pal.rgb[3 * i + 2] - b;
    return dr * dr + dg * dg + db * db;
}

}  // namespace

SILVER_TEST_DATA(room_data_all) {
    GameData data(game_dir);
    std::vector<std::string> files = data.find("pak");
    size_t ok = 0, bad = 0;
    // Abschnitt 3
    size_t layers = 0, layer_pairs = 0, nested = 0, rooms_with_sets = 0, rooms_without_layers = 0, unknown256 = 0;
    size_t tiles_match = 0;
    // Abschnitt 4
    size_t faces = 0, floor_faces = 0, bbox_exact = 0, bbox_near = 0, count_exact = 0;
    size_t floor_slope[5] = {}, group_ok = 0, group_exact = 0;
    float floor_bbox_err = 0;
    // Abschnitt 5
    size_t camera_rest_zero = 0;
    // Abschnitt 6
    size_t cube_cells = 0, cube_best = 0;
    // Kamera gegen Verdeckung: Bodenecken, deren Kameratiefe zur Tiefe der Verdeckung passt
    size_t z_n = 0, z_hit = 0, zm_n = 0, zm_hit = 0;

    for (const std::string& f : files) {
        try {
            std::vector<uint8_t> file = read_file(f);
            RoomPak pak = parse_room_pak(view(file));
            RoomData rd = parse_room_data(pak);
            const int w = pak.background.image.width, h = pak.background.image.height;

            const RoomOcclusion& occ = rd.occlusion;
            if (occ.tiles_x == (w + 31) / 32 && occ.tiles_y == (h + 31) / 32) ++tiles_match;
            unknown256 += occ.header_unknown == 256;
            rooms_with_sets += !occ.sets.empty();
            size_t room_layers = 0;
            for (const OcclusionTile& t : occ.tiles) {
                room_layers += t.layers.size();
                for (size_t j = 1; j < t.layers.size(); ++j) {
                    ++layer_pairs;
                    bool sub = true;
                    for (int y = 0; y < 32; ++y)
                        if (t.layers[j - 1].rows[y] & ~t.layers[j].rows[y]) sub = false;
                    nested += sub;
                }
            }
            for (const OcclusionSet& s : occ.sets)
                for (const OcclusionTile& t : s.tiles) room_layers += t.layers.size();
            layers += room_layers;
            rooms_without_layers += room_layers == 0;

            const RoomGeometry& g = rd.geometry;
            uint32_t max_index = 0;
            for (uint16_t i : g.indices) max_index = i > max_index ? i : max_index;
            count_exact += max_index + 1 == g.vertices.size();
            uint32_t max_group = 0;
            for (const RoomFace& face : g.faces) max_group = face.group > max_group ? face.group : max_group;
            group_ok += g.faces.empty() || max_group < g.count_d;
            group_exact += !g.faces.empty() && max_group + 1 == g.count_d;
            for (const RoomFace& face : g.faces) {
                ++faces;
                float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
                for (uint32_t k = 0; k < face.vertex_count; ++k) {
                    const Vec3& v = g.vertices[g.indices[face.first_index + k]];
                    const float c[3] = {v.x, v.y, v.z};
                    for (int a = 0; a < 3; ++a) mn[a] = std::fmin(mn[a], c[a]), mx[a] = std::fmax(mx[a], c[a]);
                }
                float err = 0;
                for (int a = 0; a < 3; ++a)
                    err = std::fmax(err, std::fmax(std::fabs(mn[a] - face.min[a]), std::fabs(mx[a] - face.max[a])));
                if (!face.is_floor()) {
                    bbox_exact += err < 0.01f;
                    bbox_near += err < 1.0f;
                } else {
                    ++floor_faces;
                    floor_bbox_err = std::fmax(floor_bbox_err, err);
                    // Normale nach Newell: Anteil der Senkrechten (|ny|) zeigt die Neigung
                    double n[3] = {0, 0, 0};
                    for (uint32_t k = 0; k < face.vertex_count; ++k) {
                        const Vec3& a = g.vertices[g.indices[face.first_index + k]];
                        const Vec3& b = g.vertices[g.indices[face.first_index + (k + 1) % face.vertex_count]];
                        n[0] += (a.y - b.y) * (a.z + b.z);
                        n[1] += (a.z - b.z) * (a.x + b.x);
                        n[2] += (a.x - b.x) * (a.y + b.y);
                    }
                    const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                    const double ny = len > 0 ? std::fabs(n[1]) / len : 0;
                    floor_slope[ny > 0.999 ? 0 : ny > 0.9 ? 1 : ny > 0.7 ? 2 : ny > 0.5 ? 3 : 4]++;
                }
            }

            bool rest_zero = true;
            for (int i = 11; i < 28; ++i) rest_zero = rest_zero && rd.camera.raw[i] == 0.0f;
            camera_rest_zero += rest_zero;

            const Palette& pal = pak.background.palette;
            for (size_t cell = 0; cell < rd.colors.table.size(); cell += 509) {
                const int r = int(cell >> 12) * 4 + 2, gg = int((cell >> 6) & 63) * 4 + 2, b = int(cell & 63) * 4 + 2;
                ++cube_cells;
                cube_best += dist2(pal, rd.colors.table[cell], r, gg, b) == nearest(pal, r, gg, b);
            }

            const CameraProjection proj = make_projection(rd.camera, w, h);
            for (const RoomFace& face : g.faces) {
                if (!face.is_floor()) continue;
                for (uint32_t k = 0; k < face.vertex_count; ++k) {
                    float sx, sy, z;
                    if (!proj.project(g.vertices[g.indices[face.first_index + k]], sx, sy, z)) continue;
                    const float mx_ = 2 * proj.cx - sx;  // Gegenprobe: ungespiegelt
                    const int x = int(sx), y = int(sy), xm = int(mx_);
                    if (x >= 0 && y >= 0 && x < w && y < h) {
                        const float est = occ.depth_estimate(x, y);
                        if (est > 0) ++z_n, z_hit += std::fabs(est - z) < 48;
                    }
                    if (xm >= 0 && y >= 0 && xm < w && y < h) {
                        const float est = occ.depth_estimate(xm, y);
                        if (est > 0) ++zm_n, zm_hit += std::fabs(est - z) < 48;
                    }
                }
            }
            ++ok;
        } catch (const std::exception& e) {
            if (++bad <= 12) std::printf("     %s: %s\n", short_name(f).c_str(), e.what());
        }
    }
    const double z_rate = z_n ? double(z_hit) / z_n : 0, zm_rate = zm_n ? double(zm_hit) / zm_n : 0;
    std::printf("     Lagen %zu, Paare %zu, Räume mit Zusatzsätzen %zu, ohne Lagen %zu\n", layers, layer_pairs,
                rooms_with_sets, rooms_without_layers);
    std::printf(
        "     Flächen %zu, davon Boden %zu (Hülle weicht bis %.1f ab); übrige: Hülle genau %zu, auf 1 genau %zu\n",
        faces, floor_faces, floor_bbox_err, bbox_exact, bbox_near);
    std::printf(
        "     Bodenflächen nach |ny|: >0,999 %zu, >0,9 %zu, >0,7 %zu, >0,5 %zu, Rest %zu; Räume mit Eckenzahl = Index "
        "+ 1: %zu\n",
        floor_slope[0], floor_slope[1], floor_slope[2], floor_slope[3], floor_slope[4], count_exact);
    std::printf("     Bodenecken: Tiefe passt %zu von %zu (%.2f), ungespiegelt %zu von %zu (%.2f)\n", z_hit, z_n,
                z_rate, zm_hit, zm_n, zm_rate);
    std::printf("     Farbwürfel: %zu von %zu Stichproben nächste Palettenfarbe\n", cube_best, cube_cells);

    check(files.size() == 308 && bad == 0,
          "Raumdaten: alle " + std::to_string(files.size()) + " PAK lesbar (" + std::to_string(bad) + " Fehler)");
    check(tiles_match == ok, "Verdeckung: Kachelraster = Hintergrund / 32 aufgerundet");
    check(unknown256 == ok, "Verdeckung: viertes Kopffeld immer 256");
    check(nested == layer_pairs && layer_pairs > 1000000,
          "Verdeckung: Masken von fern nach nah ineinander enthalten (" + std::to_string(nested) + ")");
    check(rooms_with_sets == 12, "Verdeckung: 12 Räume mit Zusatzsätzen");
    check(rooms_without_layers == 7, "Verdeckung: 7 Räume ohne Lagen (" + std::to_string(rooms_without_layers) + ")");
    // Eckenzahl bei 0x430: alle Indizes liegen darunter (Leser prüft), in 304 Räumen ist sie genau größter Index + 1,
    // in 4 Räumen bleiben Ecken am Ende unbenutzt.
    check(count_exact == 304,
          "Geometrie: Eckenzahl = größter Eckindex + 1 in 304 Räumen (" + std::to_string(count_exact) + ")");
    check(bbox_near + 3 == faces - floor_faces && bbox_exact > (faces - floor_faces) * 99 / 100,
          "Geometrie: Hülle der Nicht-Bodenflächen passt bis auf 3 auf 1 genau zu ihren Ecken");
    // Bodenflächen: fast alle waagrecht, 4 steiler als 60 Grad (Rampen, Treppen, vermutet).
    check(floor_slope[0] + floor_slope[1] + floor_slope[2] + floor_slope[3] == floor_faces - 4 &&
              floor_slope[0] > floor_faces * 95 / 100,
          "Geometrie: Bodenflächen (Flags-Low-Byte 1) zu 95 % waagrecht, nur 4 steiler als 60 Grad");
    std::printf("     Gruppe (oberes u16 der Fläche) < Zahl D: %zu Räume, größte Gruppe + 1 = D: %zu\n", group_ok,
                group_exact);
    check(group_ok == ok, "Geometrie: Gruppe jeder Fläche kleiner als Zahl D bei 0x438");
    check(camera_rest_zero == ok, "Kamera: Felder 11 bis 27 immer 0");
    check(cube_best == cube_cells, "Farbwürfel: Eintrag = nächste Palettenfarbe der Zellmitte");
    check(z_rate > 0.3 && z_rate > 2 * zm_rate,
          "Kamera: Bodenecken treffen die Tiefe der Verdeckung (gespiegelt besser)");
}

// Ein Raum genauer: gno/boilarea (640x480).
SILVER_TEST_DATA(room_data_boilarea) {
    GameData data(game_dir);
    std::vector<uint8_t> file = read_file(data.room_pak("gno/boilarea"));
    RoomPak pak = parse_room_pak(view(file));
    RoomData rd = parse_room_data(pak);
    check(rd.occlusion.tiles_x == 20 && rd.occlusion.tiles_y == 15, "boilarea: 20 x 15 Kacheln");
    check(rd.geometry.faces.size() == 1664 && rd.geometry.vertices.size() == 1820 && rd.geometry.indices.size() == 5960,
          "boilarea: 1664 Flächen, 1820 Ecken, 5960 Indizes");
    check(rd.geometry.grid[0] == 13 && rd.geometry.grid[1] == 13 && rd.geometry.grid[2] == 13, "boilarea: Raster 13^3");
    check(std::fabs(rd.camera.lens_mm - 38.283f) < 0.01f && std::fabs(rd.camera.film_mm - 43.566f) < 0.01f,
          "boilarea: Brennweite 38,28 mm, Filmbreite 43,57 mm");
}

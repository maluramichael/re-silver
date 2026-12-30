// Meilenstein 3: Rasterer an synthetischen Dreiecken, CHR-Deutung (Texturkoordinaten, Farbleitern, Skelett)
// und ANM-Leser gegen alle Dateien. Zahlen in docs/module-figuren.md stammen aus diesen Fällen.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/model.h"
#include "assets/room_pak.h"
#include "check.h"
#include "core/file.h"
#include "gfx/model_draw.h"
#include "gfx/rasterizer.h"
#include "gfx/surface.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

std::string rel(const GameData& data, const std::string& path) {
    std::string base = data.path("chars/");
    std::string r = path.size() > base.size() ? path.substr(base.size()) : path;
    for (char& c : r)
        if (c == '\\') c = '/';
    return r;
}

std::string dir_of(const std::string& path) {
    size_t s = path.find_last_of("\\/");
    return s == std::string::npos ? "" : path.substr(0, s);
}

size_t count_color(const Surface& s, uint32_t color) {
    size_t n = 0;
    for (int i = 0; i < s.width() * s.height(); ++i) n += s.pixels()[i] == color ? 1 : 0;
    return n;
}

}  // namespace

SILVER_TEST(rasterizer_synthetic) {
    // Quadrat x, y in [-1, 1] bei z = 10, Brennweite 100, Mitte (16, 16): auf dem Bild 6..26, also genau
    // 20 x 20 Bildpunktmitten. Als Fächer aus zwei Dreiecken: die Füllregel muss die Diagonale genau einmal
    // vergeben.
    Surface s(32, 32);
    s.clear(0);
    Rasterizer r(s);
    r.set_projection(100, 16, 16, 1);
    RasterVertex quad[4] = {{-1, -1, 10}, {1, -1, 10}, {1, 1, 10}, {-1, 1, 10}};
    r.draw_flat(quad, 4, 0xff0000);
    check(r.pixels_written() == 400,
          "Fächer-Quadrat: 400 Bildpunkte geschrieben (" + std::to_string(r.pixels_written()) + ")");
    check(count_color(s, 0xff0000) == 400, "Fächer-Quadrat: 400 rote Bildpunkte");
    check(s.pixels()[6 * 32 + 6] == 0xff0000 && s.pixels()[25 * 32 + 25] == 0xff0000 && s.pixels()[5 * 32 + 6] == 0 &&
              s.pixels()[26 * 32 + 26] == 0,
          "Fächer-Quadrat: Ränder bei 6 und 25");
    check(std::fabs(r.depth()[16 * 32 + 16] - 0.1f) < 1e-6f, "Z-Puffer hält 1/z");

    // Ein Dreieck dahinter (z = 20) darf nichts überschreiben, eines davor (z = 5) schon.
    RasterVertex back[3] = {{-4, -4, 20}, {4, -4, 20}, {0, 4, 20}};
    size_t before = r.pixels_written();
    r.draw_flat(back, 3, 0x00ff00);
    check(count_color(s, 0xff0000) == 400, "Dreieck dahinter verdeckt nichts");
    check(r.pixels_written() > before, "Dreieck dahinter füllt den freien Rand");
    RasterVertex front[3] = {{-0.2f, -0.2f, 5}, {0.2f, -0.2f, 5}, {0, 0.2f, 5}};
    r.draw_flat(front, 3, 0x0000ff);
    check(s.pixels()[16 * 32 + 16] == 0x0000ff, "Dreieck davor gewinnt");

    // Umlaufsinn egal (keine Rückseitenentfernung).
    Surface s2(32, 32);
    s2.clear(0);
    Rasterizer r2(s2);
    r2.set_projection(100, 16, 16, 1);
    RasterVertex rev[4] = {quad[3], quad[2], quad[1], quad[0]};
    r2.draw_flat(rev, 4, 0xffffff);
    check(r2.pixels_written() == 400, "Quadrat andersherum: ebenfalls 400");

    // Textur 2 x 2 mit Palette: jede Ecke des Quadrats bekommt ihren Texel. Perspektivisch: bei schräger
    // Fläche liegt die Texturmitte nicht in der Bildmitte.
    Surface s3(32, 32);
    s3.clear(0);
    Rasterizer r3(s3);
    r3.set_projection(100, 16, 16, 1);
    const uint8_t texels[4] = {1, 2, 3, 4};
    uint32_t pal[256] = {};
    pal[1] = 0x110000;
    pal[2] = 0x002200;
    pal[3] = 0x000033;
    pal[4] = 0x444444;
    RasterTexture tex{2, 2, texels, pal};
    RasterVertex tq[4] = {{-1, 1, 10, 0, 0}, {1, 1, 10, 2, 0}, {1, -1, 10, 2, 2}, {-1, -1, 10, 0, 2}};
    r3.draw_textured(tq, 4, tex);
    check(s3.pixels()[7 * 32 + 7] == 0x110000 && s3.pixels()[7 * 32 + 24] == 0x002200 &&
              s3.pixels()[24 * 32 + 7] == 0x000033 && s3.pixels()[24 * 32 + 24] == 0x444444,
          "Textur: vier Quadranten mit den Farben der Texel");
    Surface s4(64, 32);
    s4.clear(0);
    Rasterizer r4(s4);
    r4.set_projection(100, 32, 16, 1);
    // Linke Kante nah (z = 5), rechte fern (z = 15). Bei z(x) = 10 + 5x liegt x auf Bildspalte
    // 32 + 100 x / (10 + 5 x); die Texelgrenze u = 1 (x = 0) also bei 32. Linear im Bild interpoliert läge sie
    // in der Mitte von 12 und 38,7, bei 25,3.
    RasterVertex sk[4] = {{-1, 1, 5, 0, 0}, {1, 1, 15, 2, 0}, {1, -1, 15, 2, 2}, {-1, -1, 5, 0, 2}};
    r4.draw_textured(sk, 4, tex);
    // Zeile 16 liegt knapp unter der Mitte (v > 1): links Texel 3, rechts Texel 4.
    check(s4.pixels()[16 * 64 + 30] == 0x000033 && s4.pixels()[16 * 64 + 33] == 0x444444,
          "Textur perspektivisch: Texelgrenze bei Bildspalte 32");

    // Schnitt an der nahen Ebene: Dreieck mit einer Ecke hinter der Kamera stürzt nicht ab und zeichnet.
    Surface s5(32, 32);
    s5.clear(0);
    Rasterizer r5(s5);
    r5.set_projection(100, 16, 16, 1);
    RasterVertex cl[3] = {{-1, -1, 10}, {1, -1, 10}, {0, 0, -5}};
    r5.draw_flat(cl, 3, 0xabcdef);
    check(r5.pixels_written() > 0, "Dreieck durch die nahe Ebene wird geschnitten und gezeichnet");
}

// Figuren nutzen fixed.pal: die Farbindizes der Farbflächen liegen in 1..119, und genau diese Indizes (plus
// 255) sind in allen Raumpaletten gleich fixed.pal.
SILVER_TEST_DATA(figure_palette) {
    GameData data(game_dir);
    std::vector<uint8_t> fixed = read_file(data.fixed_palette());
    std::vector<bool> same(256, true);
    size_t rooms = 0;
    for (const std::string& f : data.find("pak")) {
        std::vector<uint8_t> file = read_file(f);
        RoomPak pak = parse_room_pak(view(file));
        const uint8_t* p = pak.background.palette.rgb;
        for (int i = 0; i < 256; ++i)
            if (p[3 * i] != fixed[3 * i] || p[3 * i + 1] != fixed[3 * i + 1] || p[3 * i + 2] != fixed[3 * i + 2])
                same[i] = false;
        ++rooms;
    }
    int first_diff = -1;
    for (int i = 1; i < 256 && first_diff < 0; ++i)
        if (!same[i]) first_diff = i;
    bool tail = true;
    for (int i = 120; i < 255; ++i) tail = tail && !same[i];
    check(rooms == 308 && first_diff == 120 && !same[0] && same[255] && tail,
          "Indizes 1..119 und 255 in allen " + std::to_string(rooms) +
              " Raumpaletten gleich fixed.pal, 0 und 120..254 nicht");

    size_t color_max = 0, tex_total = 0, tex_in = 0;
    for (const std::string& f : data.find("chr")) {
        std::vector<uint8_t> file = read_file(f);
        Model m = parse_model(view(file));
        for (const ModelMesh& mesh : m.meshes)
            for (const ModelFace& face : mesh.faces)
                if (face.flags & 0x08)
                    for (const ModelFaceVertex& v : face.vertices) color_max = std::max<size_t>(color_max, v.color);
        for (size_t i = 0; i + 8 < m.texture.pixels.size(); ++i) {
            ++tex_total;
            tex_in += (m.texture.pixels[i] >= 1 && m.texture.pixels[i] <= 119) ? 1 : 0;
        }
    }
    check(color_max <= 119, "Farbindizes der Farbflächen höchstens 119 (" + std::to_string(color_max) + ")");
    std::printf("     Texturpixel in 1..119: %zu von %zu\n", tex_in, tex_total);
    check(tex_in * 1000 >= tex_total * 997, "über 99,7 % der Texturpixel in 1..119");
}

// Deutung der Flächenfelder an allen CHR.
SILVER_TEST_DATA(model_face_coords) {
    GameData data(game_dir);
    size_t tex_inside = 0, tex_outside = 0, ramp_found = 0, ramp_missing = 0, bad_material = 0;
    size_t origin_center = 0, origin_other = 0, matrix_zero = 0, matrix_plausible = 0, meshes_without_node = 0;
    size_t files = 0, origin_nan = 0, nan_with_extra = 0;
    std::map<int, size_t> flags;
    for (const std::string& f : data.find("chr")) {
        std::vector<uint8_t> file = read_file(f);
        Model m = parse_model(view(file));
        ++files;
        const ModelTexture& t = m.texture;
        std::set<uint32_t> in_group;
        for (const ModelGroup& g : m.groups)
            for (uint32_t id : g.mesh_ids) in_group.insert(id);
        for (const ModelMesh& mesh : m.meshes) {
            if (!m.nodes.empty() && !in_group.count(mesh.resolved_id)) ++meshes_without_node;
            bool zero = true;
            for (float v : mesh.matrix) zero = zero && v == 0;
            matrix_zero += zero ? 1 : 0;
            // Eine echte Lagematrix hätte unten rechts 1 oder Einsen auf der Diagonale.
            if (mesh.matrix[15] == 1 || (mesh.matrix[0] == 1 && mesh.matrix[5] == 1)) ++matrix_plausible;
            if (!mesh.vertices.empty()) {
                float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
                for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                    lo[i % 3] = std::min(lo[i % 3], mesh.vertices[i]);
                    hi[i % 3] = std::max(hi[i % 3], mesh.vertices[i]);
                }
                bool c = true;
                for (int k = 0; k < 3; ++k)
                    c = c &&
                        std::fabs((lo[k] + hi[k]) * 0.5f - mesh.origin[k]) < 0.01f + 1e-4f * std::fabs(mesh.origin[k]);
                // NaN im Ursprung (und in Ecken) nur in Netzen der Dateien mit Zusatz (item, bipen, mouse, r_david
                // ...).
                bool nan =
                    !(std::isfinite(mesh.origin[0]) && std::isfinite(mesh.origin[1]) && std::isfinite(mesh.origin[2]));
                if (nan) {
                    ++origin_nan;
                    nan_with_extra += mesh.extra.empty() ? 0 : 1;
                } else {
                    (c ? origin_center : origin_other)++;
                }
            }
            for (const ModelFace& face : mesh.faces) {
                ++flags[face.flags];
                if (face.material >= m.material_offsets.size() || t.width == 0) {
                    ++bad_material;
                    continue;
                }
                uint32_t off = m.material_offsets[face.material];
                int ou = int(off % uint32_t(t.width)), ov = int(off / uint32_t(t.width));
                for (const ModelFaceVertex& v : face.vertices) {
                    if (face.flags & 0x08) {
                        bool found = false;
                        for (int y = 0; ov + y < t.height && !found; ++y)
                            found = t.pixels[size_t(ov + y) * size_t(t.width) + size_t(ou)] == v.color;
                        (found ? ramp_found : ramp_missing)++;
                    } else if (face.flags & 0x02) {
                        double u = ((uint32_t(v.u) << 16) | v.color) / 65536.0 + ou;
                        double vv = ((uint32_t(v.v) << 16) | uint16_t(v.unknown1)) / 65536.0 + ov;
                        (u >= 0 && u <= t.width && vv >= 0 && vv <= t.height ? tex_inside : tex_outside)++;
                    }
                }
            }
        }
    }
    for (const auto& f : flags) std::printf("     Flags 0x%02x: %zu Flächen\n", f.first, f.second);
    std::printf("     Farbleiter: %zu Ecken gefunden, %zu nicht; Material außerhalb: %zu Flächen\n", ramp_found,
                ramp_missing, bad_material);
    check(files == 388, "388 CHR");
    check(tex_inside == 70463 && tex_outside == 0,
          "Texturecken (Flag 0x02) mit 16.16-Koordinaten plus Materialversatz alle in der Textur (" +
              std::to_string(tex_inside) + "/" + std::to_string(tex_outside) + ")");
    check(ramp_found * 100 >= (ramp_found + ramp_missing) * 97, "Farbindizes zu über 97 % in der Materialspalte");
    check(matrix_plausible == 0,
          "Netzmatrix nie eine Lagematrix (" + std::to_string(matrix_zero) + " nur Nullen, die übrigen Speicherreste)");
    check(origin_other == 0, "Netzursprung = Mitte der Hüllbox (" + std::to_string(origin_center) + " ja, " +
                                 std::to_string(origin_other) + " nein, " + std::to_string(origin_nan) +
                                 " NaN, davon " + std::to_string(nan_with_extra) + " in Netzen mit Zusatz)");
    std::printf("     Netze ohne Knoten (bei Modellen mit Skelett): %zu\n", meshes_without_node);
}

// Ruhelage von David: Füße auf y = 0, Kopf oben, Figur im Bild.
SILVER_TEST_DATA(model_david_rest_pose) {
    GameData data(game_dir);
    std::vector<uint8_t> file = read_file(data.path("chars/david/david.chr"));
    Model m = parse_model(view(file));
    Pose pose = model_rest_pose(m);
    Vec3 lo, hi;
    model_bounds(m, pose, lo, hi);
    std::printf("     Hülle x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n", lo.x, hi.x, lo.y, hi.y, lo.z, hi.z);
    check(std::fabs(lo.y) < 1.0f && hi.y > 200 && hi.y < 250, "David steht auf y = 0 und ist gut 220 Einheiten groß");

    std::vector<uint8_t> pal_file = read_file(data.fixed_palette());
    Palette pal = parse_palette(view(pal_file));
    uint32_t pal32[256];
    for (int i = 0; i < 256; ++i) pal32[i] = pal.color(uint8_t(i));
    Surface s(320, 240);
    s.clear(0);
    Rasterizer r(s);
    r.set_projection(300, 160, 120, 1);
    Mat4 flip;
    flip.m[10] = -1;
    Mat4 cam = Mat4::translation({0, 0, 600}) * flip * Mat4::translation({0, -115, 0});
    ModelDrawStats st = draw_model(r, m, pose, cam, pal32);
    std::printf("     %zu Flächen: %zu Textur, %zu Farbleiter, %zu einfarbig; %zu Bildpunkte\n", st.polygons,
                st.textured, st.ramp, st.flat, r.pixels_written());
    check(st.polygons == 176 && st.textured == 36 && st.flat == 0,
          "david.chr: 176 Flächen, 36 mit Textur, alle Farbflächen über die Farbleiter");
    check(r.pixels_written() > 3000, "David bedeckt Bildpunkte");
}

namespace {

// One node, one key each for position, rotation and scale.
std::vector<uint8_t> small_animation(bool fixed_point) {
    std::vector<uint8_t> out;
    const auto u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
    };
    const auto number = [&](float f) {
        uint32_t v = uint32_t(int32_t(f * 65536));
        if (!fixed_point) std::memcpy(&v, &f, 4);
        u32(v);
    };
    for (const uint32_t h : {0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}) u32(h);
    for (const uint32_t offset : {0, 20, 60}) u32(offset);
    const auto track = [&](uint8_t kind) {
        for (const uint8_t b : {kind, uint8_t(0), uint8_t(1), uint8_t(0)}) out.push_back(b);
        u32(0);  // frame
    };
    track(0);
    for (const float f : {12.5f, -300.0f, 0.25f}) number(f);
    track(1);
    for (const float f : {0.0f, 1.0f, 0.0f}) number(f);
    u32(90 * 256);
    for (const float f : {0.0f, 0.6f, 0.0f, -0.8f}) number(f);
    track(2);
    for (const float f : {1.0f, 0.5f, 2.0f}) number(f);
    return out;
}

}  // namespace

SILVER_TEST(animation_fixed_point) {
    for (const bool fixed_point : {false, true}) {
        const std::vector<uint8_t> file = small_animation(fixed_point);
        const Animation a = parse_animation(view(file));
        const std::string name = fixed_point ? "16.16: " : "float: ";
        check(a.fixed_point == fixed_point && a.dropped_keys == 0, name + "recognised, no key dropped");
        const AnimSample s = sample_animation(a, 1, 0).at(0);
        check(s.has_pos && s.pos[0] == 12.5f && s.pos[1] == -300.0f && s.pos[2] == 0.25f, name + "position");
        check(s.has_scale && s.scale[0] == 1.0f && s.scale[1] == 0.5f && s.scale[2] == 2.0f, name + "scale");
        check(s.has_rot && std::fabs(a.rotations.at(0).keys.at(0).q[1] - 0.6f) < 0.0001f, name + "rotation");
    }
}

// Alle ANM und AN2.
SILVER_TEST_DATA(animations) {
    GameData data(game_dir);
    std::vector<std::string> files = data.find("anm");
    for (const std::string& f : data.find("an2")) files.push_back(f);
    size_t ok = 0, bad = 0, other = 0, empty = 0, dropped = 0, keys_after_last = 0, fixed_point = 0;
    size_t delta_match = 0, delta_other = 0, rot_keys = 0;
    size_t node_beyond_chr = 0, with_chr = 0, same_nodes = 0;
    std::set<std::string> other_files, byte3_files;
    std::map<uint32_t, size_t> kinds;
    std::map<std::string, size_t> chr_nodes;
    for (const std::string& f : files) {
        Animation a;
        try {
            std::vector<uint8_t> file = read_file(f);
            a = parse_animation(view(file));
        } catch (const std::exception& e) {
            if (++bad <= 12) std::printf("     %s: %s\n", rel(data, f).c_str(), e.what());
            continue;
        }
        ++ok;
        ++kinds[a.kind];
        if (a.other_layout) {
            ++other;
            other_files.insert(rel(data, f));
            continue;
        }
        if (a.positions.empty() && a.rotations.empty() && a.scales.empty()) ++empty;
        if (a.tracks_with_byte3) byte3_files.insert(rel(data, f));
        dropped += a.dropped_keys;
        fixed_point += a.fixed_point ? 1 : 0;
        uint32_t max_node = 0;
        auto scan = [&](const AnimVecTrack& t) {
            max_node = std::max<uint32_t>(max_node, t.node);
            for (const AnimVecKey& k : t.keys) keys_after_last += k.frame > a.last_frame ? 1 : 0;
        };
        for (const AnimVecTrack& t : a.positions) scan(t);
        for (const AnimVecTrack& t : a.scales) scan(t);
        for (const AnimRotTrack& t : a.rotations) {
            max_node = std::max<uint32_t>(max_node, t.node);
            for (size_t i = 0; i < t.keys.size(); ++i) {
                const AnimRotKey& k = t.keys[i];
                ++rot_keys;
                keys_after_last += k.frame > a.last_frame ? 1 : 0;
                if (i == 0 || k.delta_angle == 0) continue;
                // Delta = Kehrwert(vorher) * jetzt; Achse und Winkel (1/256 Grad) müssen dazu passen.
                const float* p = t.keys[i - 1].q;
                const float* q = k.q;
                float d[4] = {p[3] * q[0] - p[0] * q[3] - p[1] * q[2] + p[2] * q[1],
                              p[3] * q[1] + p[0] * q[2] - p[1] * q[3] - p[2] * q[0],
                              p[3] * q[2] - p[0] * q[1] + p[1] * q[0] - p[2] * q[3],
                              p[3] * q[3] + p[0] * q[0] + p[1] * q[1] + p[2] * q[2]};
                if (d[3] < 0)
                    for (float& x : d) x = -x;
                float vn = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                float angle_deg = 2 * std::atan2(vn, d[3]) * 57.29578f;
                bool same = vn > 1e-6f && std::fabs(angle_deg - k.delta_angle / 256.0f) < 0.05f;
                for (int j = 0; j < 3 && same; ++j) same = std::fabs(d[j] / vn - k.axis[j]) < 0.02f;
                (same ? delta_match : delta_other)++;
            }
        }
        // Skelett der Figur im selben Ordner (chars/<name>/<name>.chr).
        std::string dir = dir_of(f);
        std::string chr = join_path(dir, dir.substr(dir.find_last_of("\\/") + 1) + ".chr");
        if (!chr_nodes.count(chr)) {
            size_t n = 0;
            if (file_exists(chr)) {
                std::vector<uint8_t> cf = read_file(chr);
                n = parse_model(view(cf)).nodes.size();
            }
            chr_nodes[chr] = n;
        }
        if (chr_nodes[chr] > 0) {
            ++with_chr;
            if (max_node >= chr_nodes[chr]) ++node_beyond_chr;
            if (a.node_count == chr_nodes[chr]) ++same_nodes;
        }
    }
    for (const auto& k : kinds) std::printf("     Kopffeld 0 = %u: %zu Dateien\n", k.first, k.second);
    std::printf("     Drehschlüssel %zu, davon nach dem ersten mit Winkel: Delta passt %zu, passt nicht %zu\n",
                rot_keys, delta_match, delta_other);
    std::printf("     mit CHR im Ordner: %zu, Kopf-Knotenzahl gleich CHR: %zu, Knoten jenseits des CHR: %zu\n",
                with_chr, same_nodes, node_beyond_chr);
    check(files.size() == 1591 + 14, "1.591 ANM und 14 AN2 (" + std::to_string(files.size()) + ")");
    check(bad == 0, "alle ANM/AN2 lesbar (" + std::to_string(bad) + " Fehler)");
    check(dropped == 0, "every rotation has length 1 (" + std::to_string(dropped) + " keys dropped)");
    check(fixed_point == 86, "86 files in 16.16 (" + std::to_string(fixed_point) + ")");
    check(other_files == std::set<std::string>{"pig/runf.anm", "pig/sitdown.anm", "pig/standup.anm", "pig/walkf.anm"},
          "anderer Aufbau nur in chars/pig (" + std::to_string(other) + ")");
    check(byte3_files == std::set<std::string>{"cagen/knockdwn.anm", "chiaro/knockdwn.anm", "fastmonk/knockdwn.anm"},
          "Byte 3 der Spurköpfe nur in den drei knockdwn.anm ungleich 0 (" + std::to_string(byte3_files.size()) + ")");
    check(empty == 11, "11 Dateien nur Kopf (" + std::to_string(empty) + ")");
    check(keys_after_last == 0, "kein Schlüssel hinter der letzten Bildnummer");
    check(delta_match * 100 >= (delta_match + delta_other) * 95,
          "Achse und Winkel (1/256 Grad) = Drehung seit dem vorigen Schlüssel, über 95 %");

    // stdstill.anm von David: 46 Knoten wie david.chr, Atmen über Größenspuren an Knoten 2 und 3.
    std::vector<uint8_t> sf = read_file(data.path("chars/david/stdstill.anm"));
    Animation s = parse_animation(view(sf));
    check(s.last_frame == 29 && s.loop == 1 && s.node_count == 46 && s.positions.size() == 44 &&
              s.rotations.size() == 46 && s.scales.size() == 6,
          "stdstill.anm: Bild 0..29, Schleife, 44 Lage-, 46 Dreh-, 6 Größenspuren");
    std::vector<AnimSample> smp = sample_animation(s, 46, 14);
    check(smp[2].has_scale && std::fabs(smp[2].scale[0] - 1.1f) < 1e-3f && std::fabs(smp[3].scale[0] - 0.9f) < 1e-3f,
          "stdstill.anm Bild 14: Knoten 2 auf 1,1, Knoten 3 auf 0,9 skaliert");
    // Achsenwechsel der Drehung: Datei (x, y, z, w) -> Engine (-x, z, -y, w), am ersten Schlüssel von Knoten 2.
    const AnimRotTrack* chest = nullptr;
    for (const AnimRotTrack& t : s.rotations)
        if (t.node == 2) chest = &t;
    std::vector<AnimSample> s0 = sample_animation(s, 46, float(chest ? chest->keys.front().frame : 0));
    const float* fq = chest ? chest->keys.front().q : s0[2].rot;
    check(chest && std::fabs(s0[2].rot[0] + fq[0]) < 1e-5f && std::fabs(s0[2].rot[1] - fq[2]) < 1e-5f &&
              std::fabs(s0[2].rot[2] + fq[1]) < 1e-5f && std::fabs(s0[2].rot[3] - fq[3]) < 1e-5f,
          "Drehung in Engine-Achsen = (-x, z, -y, w) der Datei");

    // David mit seinen Animationen: der tiefste Punkt bleibt nahe dem Boden (y = 0 in der Ruhelage).
    std::vector<uint8_t> cf = read_file(data.path("chars/david/david.chr"));
    Model david = parse_model(view(cf));
    for (const char* name : {"chars/david/stdstill.anm", "chars/anims/walk.anm", "chars/anims/run.anm"}) {
        std::vector<uint8_t> af = read_file(data.path(name));
        Animation an = parse_animation(view(af));
        float lo_min = 1e9f, lo_max = -1e9f;
        for (uint32_t fr = 0; fr <= an.last_frame; ++fr) {
            Vec3 lo, hi;
            model_bounds(david, model_anim_pose(david, sample_animation(an, david.nodes.size(), float(fr))), lo, hi);
            lo_min = std::min(lo_min, lo.y);
            lo_max = std::max(lo_max, lo.y);
        }
        std::printf("     %s: tiefster Punkt je Bild zwischen %.1f und %.1f\n", name, lo_min, lo_max);
        // Beim Rennen sind beide Füße zeitweise in der Luft, dort wird nur ausgegeben.
        if (std::string(name).find("run") == std::string::npos)
            check(lo_min > -15 && lo_max < 15, std::string(name) + ": Füße bleiben in jedem Bild nahe y = 0");
    }
}

// Every human figure (46 nodes) stands with its feet apart: LFoot (node 31) at +x, RFoot (node 34) at -x, as in
// the rest pose. With the rotations mirrored (before SIL-6205) the feet of most figures crossed.
SILVER_TEST_DATA(model_anim_feet_apart) {
    const GameData data(game_dir);
    int figures = 0;
    float sum = 0;
    std::string crossed;
    for (const std::string& f : data.find("anm")) {
        const std::string name = rel(data, f), figure = name.substr(0, name.find('/'));
        const std::string chr = data.path("chars/" + figure + "/" + figure + ".chr");
        if (name != figure + "/stdstill.anm" || !file_exists(chr)) continue;
        const std::vector<uint8_t> model_file = read_file(chr), anim_file = read_file(f);
        const Model m = parse_model(view(model_file));
        if (m.nodes.size() != 46) continue;
        const Pose pose = model_anim_pose(m, sample_animation(parse_animation(view(anim_file)), m.nodes.size(), 0));
        const float width = pose[31].m[3] - pose[34].m[3];
        std::printf("     %-12s LFoot %.0f, RFoot %.0f\n", figure.c_str(), pose[31].m[3], pose[34].m[3]);
        ++figures;
        sum += width;
        if (width < 20) crossed += " " + figure;
    }
    std::printf("     %d figures, mean stance %.0f\n", figures, figures ? sum / float(figures) : 0.0f);
    check(figures > 0 && crossed.empty(), "LFoot beside RFoot as in the rest pose, crossed or together:" + crossed);
}

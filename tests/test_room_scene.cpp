// Raumszene (scene/room_scene.h): Projektion der Figuren mit der Raumkamera, Verdeckung durch den Hintergrund,
// Bodenflächen, Schatten aus sprites/shadow.spr, Figur in 20 Räumen. Befunde: docs/module-szene.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "check.h"
#include "core/file.h"
#include "gfx/model_draw.h"
#include "gfx/rasterizer.h"
#include "gfx/surface.h"
#include "scene/room_scene.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

std::string fmt(const char* f, double a, double b = 0, double c = 0, double d = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c, d);
    return buf;
}

struct LoadedRoom {
    std::vector<uint8_t> file;
    RoomPak pak;
    RoomData data;
};

void load_room(const GameData& gd, const std::string& room, LoadedRoom& out) {
    out.file = read_file(gd.room_pak(room));
    out.pak = parse_room_pak(view(out.file));
    out.data = parse_room_data(out.pak);
}

struct LoadedModel {
    std::vector<uint8_t> file;
    Model model;
};

void load_model(const GameData& gd, const std::string& rel, LoadedModel& out) {
    out.file = read_file(gd.path(rel));
    out.model = parse_model(view(out.file));
}

// Kleines Quadrat (Kantenlänge 2 x half) um einen Weltpunkt in der Ebene senkrecht zur Blickrichtung zeichnen und
// den Schwerpunkt der geschriebenen Pixel liefern: prüft den ganzen Weg Welt -> Kameraraum -> Rasterer.
bool raster_centroid(const RoomScene& scene, Vec3 p, int scroll_x, int scroll_y, float half, float& cx, float& cy) {
    Surface s(640, 480);
    Rasterizer r(s);
    r.set_projection(scene.projection().focal_px, scene.projection().cx - float(scroll_x),
                     scene.projection().cy - float(scroll_y), 10.0f);
    const Vec3 c = scene.world_to_camera().transform(p);
    RasterVertex v[4];
    const float dx[4] = {-half, half, half, -half}, dy[4] = {-half, -half, half, half};
    for (int k = 0; k < 4; ++k) v[k].x = c.x + dx[k], v[k].y = c.y + dy[k], v[k].z = c.z;
    r.draw_flat(v, 4, 0xffffff);
    double sx = 0, sy = 0, n = 0;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 640; ++x)
            if (s.pixels()[size_t(y) * 640 + x]) sx += x + 0.5, sy += y + 0.5, ++n;
    if (n == 0) return false;
    cx = float(sx / n) + float(scroll_x);
    cy = float(sy / n) + float(scroll_y);
    return true;
}

// Künstlicher Raum: Hintergrund w x h, Kamera auf der z-Achse, Brennweite = Filmbreite (f = Breite in Pixeln).
void synthetic_room(RoomPak& pak, RoomData& rd, int w, int h) {
    pak.background.image.width = w;
    pak.background.image.height = h;
    pak.background.image.pixels.assign(size_t(w) * h, 0);
    rd.camera.lens_mm = 40;
    rd.camera.film_mm = 40;
    rd.camera.eye = {0, 0, -1000};
    rd.camera.target = {0, 0, 0};
    rd.colors.table.assign(64 * 64 * 64, 0);
}

}  // namespace

SILVER_TEST(scene_projection_synthetic) {
    RoomPak pak;
    RoomData rd;
    synthetic_room(pak, rd, 640, 480);
    RoomScene scene(pak, rd);
    // Blick nach +z, rechts = Blick x oben = (0,0,1) x (0,1,0) = (-1,0,0); Bild gespiegelt: x = 320 - f * (q.rechts)/z.
    // Punkt (100, 50, 0): q.rechts = -100, Tiefe 1000, f = 640 -> x = 320 + 64 = 384, y = 240 - 32 = 208.
    float px = 0, py = 0, d = 0;
    const bool projected = scene.project({100, 50, 0}, px, py, d);
    check(projected && std::fabs(px - 384) < 1e-3f && std::fabs(py - 208) < 1e-3f && std::fabs(d - 1000) < 1e-3f,
          fmt("künstliche Kamera: (100,50,0) -> Pixel %.2f,%.2f Tiefe %.0f (erwartet 384,208, 1000)", px, py, d));
    const Vec3 c = scene.world_to_camera().transform({100, 50, 0});
    check(std::fabs(c.z - 1000) < 1e-3f && std::fabs(320 + 640 * c.x / c.z - 384) < 1e-3f &&
              std::fabs(240 - 640 * c.y / c.z - 208) < 1e-3f,
          "Kameraraum des Rasterers ergibt dieselbe Abbildung");
    float rx = 0, ry = 0;
    const bool rastered = raster_centroid(scene, {100, 50, 0}, 0, 0, 5, rx, ry);
    check(rastered && std::fabs(rx - 384) < 0.6f && std::fabs(ry - 208) < 0.6f,
          fmt("Rasterer zeichnet den Punkt bei %.2f,%.2f (erwartet 384,208)", rx, ry));
    // Figurenraum -> Welt: Fußpunkt (10,20,30), Blick 90 Grad: +z der Figur zeigt nach +x der Welt, +x der Figur
    // (ihre linke Seite) wird gespiegelt nach +z.
    const Mat4 a2w = RoomScene::actor_to_world({10, 20, 30}, 90);
    const Vec3 fwd = a2w.transform({0, 0, 1}) - Vec3{10, 20, 30};
    const Vec3 side = a2w.transform({1, 0, 0}) - Vec3{10, 20, 30};
    const Vec3 up = a2w.transform({0, 1, 0}) - Vec3{10, 20, 30};
    check(std::fabs(fwd.x - 1) < 1e-5f && std::fabs(side.z - 1) < 1e-5f && std::fabs(up.y - 1) < 1e-5f,
          fmt("Figurenraum -> Welt bei 90 Grad: vorn %.2f %.2f %.2f, links z %.2f", fwd.x, fwd.y, fwd.z, side.z));
}

SILVER_TEST_DATA(scene_projection_room) {
    GameData gd(game_dir);
    LoadedRoom room;
    load_room(gd, "gno/boilarea", room);
    RoomScene scene(room.pak, room.data);
    // Eine Bodenecke der größten Fläche am Fuß des Kessels. Erwartetes Pixel: Rechnung nach docs/module-room.md
    // (f = 640 x 38,28 / 43,57 = 562,4), am Drahtgitter (m2-overlay-gno-boilarea.png) liegt die Ecke auf der Kante des
    // Bodens. Jede Bodenecke muss über Kameraraum und Rasterer auf dasselbe Pixel kommen wie über project().
    const RoomGeometry& g = room.data.geometry;
    size_t n = 0, same = 0, raster_n = 0, raster_ok = 0;
    float worst = 0;
    for (const RoomFace& f : g.faces) {
        if (!f.is_floor()) continue;
        for (uint32_t k = 0; k < f.vertex_count; ++k) {
            const Vec3 p = g.vertices[g.indices[f.first_index + k]];
            float px = 0, py = 0, d = 0;
            if (!scene.project(p, px, py, d) || px < 8 || py < 8 || px > 632 || py > 472) continue;
            ++n;
            const Vec3 c = scene.world_to_camera().transform(p);
            const float qx = scene.projection().cx + scene.projection().focal_px * c.x / c.z;
            const float qy = scene.projection().cy - scene.projection().focal_px * c.y / c.z;
            const float e = std::max(std::fabs(qx - px), std::fabs(qy - py));
            worst = std::max(worst, e);
            same += e < 0.01f && std::fabs(c.z - d) < 0.05f;
            if (n % 25 == 1) {
                float rx = 0, ry = 0;
                ++raster_n;
                raster_ok += raster_centroid(scene, p, 0, 0, 4.0f * d / scene.projection().focal_px, rx, ry) &&
                             std::fabs(rx - px) < 0.6f && std::fabs(ry - py) < 0.6f;
            }
        }
    }
    check(n > 100 && same == n, fmt("gno/boilarea: %.0f Bodenecken im Bild, %.0f gleich über Kameraraum (größte "
                                    "Abweichung %.4f Pixel)",
                                    double(n), double(same), worst));
    check(raster_n > 0 && raster_ok == raster_n,
          fmt("Rasterer trifft %.0f von %.0f Stichproben auf 0,6 Pixel", double(raster_ok), double(raster_n)));

    // Absolut: Bodenecke der Fläche unter dem Fußpunkt aus dem Raumskript (position = -939, -481, 1068, Datenvariable
    // in boilarea.sct, Werte wie silver-sct out/boilarea.tsct). Bild 640 x 480, Mitte 320, 240.
    float px = 0, py = 0, d = 0;
    scene.project({-939, -481, 1068}, px, py, d);
    check(std::fabs(px - 293.5f) < 1.0f && std::fabs(py - 293.7f) < 1.0f && std::fabs(d - 3114) < 2,
          fmt("Fußpunkt aus dem Skript -> Pixel %.1f,%.1f Tiefe %.0f (erwartet rund 293,5, 293,7, 3114)", px, py, d));

    // Großer Raum mit Ausschnitt: die Rasterer-Mitte wird um den Ausschnitt verschoben.
    LoadedRoom big;
    load_room(gd, "chains/wozroom", big);
    RoomScene bs(big.pak, big.data);
    Vec3 c;
    largest_floor_center(big.data.geometry, c);
    float bx = 0, by = 0, bd = 0, rx = 0, ry = 0;
    const bool ok = bs.project(c, bx, by, bd);
    const int sx = std::max(0, int(bx) - 320), sy = std::max(0, int(by) - 240);
    const bool big_rastered = ok && raster_centroid(bs, c, sx, sy, 4.0f * bd / bs.projection().focal_px, rx, ry);
    check(big_rastered && std::fabs(rx - bx) < 0.6f && std::fabs(ry - by) < 0.6f,
          fmt("chains/wozroom (960 x 1280) mit Ausschnitt: Pixel %.1f,%.1f, Rasterer %.1f,%.1f", bx, by, rx, ry));
}

SILVER_TEST_DATA(scene_occlusion) {
    // Künstliche Verdeckung: eine Kachel, zwei Lagen, wie in den Dateien von fern nach nah ineinander enthalten
    // (docs/module-room.md). Nah (Tiefe 1000): alles gesetzt, der Hintergrund liegt überall hinter 1000. Fern
    // (Tiefe 2000): nur die linke Hälfte gesetzt, rechts steht also eine Säule zwischen 1000 und 2000.
    RoomPak pak;
    RoomData rd;
    synthetic_room(pak, rd, 32, 32);
    RoomOcclusion& occ = rd.occlusion;
    occ.tiles_x = occ.tiles_y = 1;
    occ.tiles.resize(1);
    OcclusionLayer far_l, near_l;
    far_l.depth_fixed = 2000 << 16;
    near_l.depth_fixed = 1000 << 16;
    for (int y = 0; y < 32; ++y) far_l.rows[y] = 0x0000ffffu, near_l.rows[y] = 0xffffffffu;
    occ.tiles[0].layers = {far_l, near_l};
    RoomScene scene(pak, rd);
    check(scene.visible(5, 5, 900) && scene.visible(25, 5, 900), "vor allen Lagen: links und rechts sichtbar");
    check(scene.visible(5, 5, 1800) && !scene.visible(25, 5, 1800), "hinter der Säule (1800): rechts verdeckt");
    check(scene.visible(5, 5, 2500) && !scene.visible(25, 5, 2500), "hinter allen Lagen gilt die fernste");
    // Grenzfall der Regel (Lage mit der kleinsten Tiefe >= Figur): in 1200 steht die Figur vor der Säule, die Regel
    // nimmt aber die Lage 2000 und verdeckt. Fehler höchstens bis zur nächsten Lage (docs/module-szene.md).
    check(!scene.visible(25, 5, 1200),
          "Grenzfall ohne Raumgeometrie: zwischen zwei Lagen gilt die fernere (Regel festgehalten, mit Boden: #3363)");
    check(scene.visible(40, 5, 1800), "außerhalb des Hintergrunds nie verdeckt");
    // Vor allen Lagen einer Kachel ist die Figur sichtbar, auch wo die nächste Lage frei ist (RoomScene::visible;
    // RoomOcclusion::hides verdeckt dort). Kachel mit einer einzigen, ganz freien Lage in Tiefe 1000.
    RoomData rd2;
    synthetic_room(pak, rd2, 32, 32);
    rd2.occlusion.tiles_x = rd2.occlusion.tiles_y = 1;
    rd2.occlusion.tiles.resize(1);
    OcclusionLayer empty_l;
    empty_l.depth_fixed = 1000 << 16;
    rd2.occlusion.tiles[0].layers = {empty_l};
    RoomScene scene2(pak, rd2);
    check(scene2.visible(5, 5, 900) && rd2.occlusion.hides(5, 5, 900),
          "vor der einzigen Lage: sichtbar (hides() allein würde verdecken)");
    check(!scene2.visible(5, 5, 1100), "hinter der freien Lage: verdeckt");

    // Echter Raum: David hinter dem Kessel in gno/boilarea (Lage von "nimp", init_position in boilarea.sct:
    // -740, -480, 775) ist ganz verdeckt, David auf freiem Boden (position: -939, -481, 1068) kaum.
    GameData gd(game_dir);
    LoadedRoom room;
    load_room(gd, "gno/boilarea", room);
    LoadedModel david;
    load_model(gd, "chars/david/david.chr", david);
    RoomScene rs(room.pak, room.data);
    Surface s(640, 480);
    SceneActor a;
    a.model = &david.model;
    a.pose = model_rest_pose(david.model);
    a.position = {-740, -481, 775};
    SceneStats behind = rs.draw(s, 0, 0, {a});
    a.position = {-939, -481, 1068};
    SceneStats free_st = rs.draw(s, 0, 0, {a});
    SceneOptions off;
    off.occlusion = false;
    SceneStats no_occ = rs.draw(s, 0, 0, {a}, off);
    check(behind.figure_pixels > 200 && behind.hidden_pixels == behind.figure_pixels,
          fmt("hinter dem Kessel: %.0f von %.0f Figurenpixeln verdeckt", double(behind.hidden_pixels),
              double(behind.figure_pixels)));
    check(
        free_st.figure_pixels > 200 && free_st.hidden_pixels * 20 < free_st.figure_pixels,
        fmt("auf freiem Boden: %.0f von %.0f verdeckt", double(free_st.hidden_pixels), double(free_st.figure_pixels)));
    check(no_occ.hidden_pixels == 0, "ohne Verdeckung wird nichts verdeckt");

    // #3363: verdante/davhouse vor der Haustür. Die Kachel hat Lagen bei 8942 ("Hintergrund näher") und erst wieder
    // bei 7983 ("ferner"); David steht bei 8821 auf den Steinplatten, also in der Lücke. Vorher verlor er die Füße an
    // die Platten (30 von 1660 Pixeln bei drei Davids), jetzt entscheidet der Boden aus Abschnitt 4.
    LoadedRoom house;
    load_room(gd, "verdante/davhouse", house);
    RoomScene hs(house.pak, house.data);
    SceneStats door;
    for (const Vec3 p : {Vec3{1787, 785, -5950}, Vec3{1550, 784, -6150}, Vec3{2050, 785, -6150}}) {
        a.position = p;
        const SceneStats st = hs.draw(s, 360, 0, {a});
        door.figure_pixels += st.figure_pixels;
        door.hidden_pixels += st.hidden_pixels;
    }
    check(door.figure_pixels > 1000 && door.hidden_pixels * 100 < door.figure_pixels,
          fmt("davhouse: Füße auf den Steinplatten sichtbar, %.0f von %.0f verdeckt", double(door.hidden_pixels),
              double(door.figure_pixels)));
    check(hs.geometry_depth(678, 290) > 8700 && hs.geometry_depth(678, 290) < 9000,
          fmt("davhouse: Boden unter der Tür in Tiefe %.0f (nur Bodenflächen, nicht die Fläche bei 4548)",
              double(hs.geometry_depth(678, 290))));
}

SILVER_TEST_DATA(scene_floor) {
    GameData gd(game_dir);
    LoadedRoom room;
    load_room(gd, "gno/boilarea", room);
    const RoomGeometry& g = room.data.geometry;
    // Fußpunkte aus dem Raumskript boilarea.sct (y dort -480 und -481): die Bodenfläche darunter liegt auf -481.
    const float pts[4][3] = {{-939, -481, 1068}, {-740, -480, 775}, {-1496, -481, -527}, {1947, -481, 679}};
    int ok = 0;
    for (const auto& p : pts) {
        float y = 0;
        ok += floor_height_at(g, p[0], p[2], 0, y) && std::fabs(y - p[1]) <= 1.5f;
    }
    check(ok == 4, fmt("Skriptlagen in gno/boilarea liegen auf einer Bodenfläche mit passender Höhe: %.0f von 4", ok));
    float y = 0;
    check(!floor_height_at(g, 100000, 100000, 0, y), "außerhalb aller Bodenflächen: kein Boden");
    Vec3 c;
    const bool center_ok = largest_floor_center(g, c) && floor_height_at(g, c.x, c.z, c.y, y);
    check(center_ok && std::fabs(y - c.y) < 1,
          fmt("Mitte der größten Bodenfläche %.0f %.0f %.0f liegt auf ihr", c.x, c.y, c.z));
    // Jede Bodenfläche: ihr Schwerpunkt liegt (bei konvexen Flächen) in ihr, und mit ihrer Höhe als Hinweis liefert
    // floor_height_at genau diese Höhe, auch wo Flächen übereinander liegen (Treppe in chains/wozroom: Stufen zu 25
    // Einheiten, Bodenflächen y 0, -25, ..., -225, belegt an der Datei).
    for (const char* name : {"gno/boilarea", "chains/wozroom"}) {
        LoadedRoom r2;
        load_room(gd, name, r2);
        size_t n = 0, hit = 0;
        for (const RoomFace& f : r2.data.geometry.faces) {
            if (!f.is_floor() || f.vertex_count < 3) continue;
            Vec3 fc;
            if (floor_area(r2.data.geometry, f, &fc) < 100) continue;
            ++n;
            float fy = 0;
            hit += floor_height_at(r2.data.geometry, fc.x, fc.z, fc.y, fy) && std::fabs(fy - fc.y) < 2;
        }
        check(n > 0 && hit * 100 >= n * 95,
              std::string(name) + fmt(": %.0f von %.0f Bodenflächen finden sich über ihren Schwerpunkt wieder",
                                      double(hit), double(n)));
    }
}

SILVER_TEST_DATA(scene_shadow_sprite) {
    GameData gd(game_dir);
    std::vector<uint8_t> f = read_file(gd.path("sprites/shadow.spr"));
    SpriteSheet sheet = parse_sprite_sheet(view(f));
    check(sheet.format == SpriteFormat::Plain && sheet.frames.size() == 1, "shadow.spr: ein rohes Bild");
    SpriteImage img = decode_sprite(sheet, 0);
    check(
        img.image.width == 256 && img.image.height == 128 && sheet.frames[0].left == -127 && sheet.frames[0].top == -63,
        fmt("shadow.spr: %.0f x %.0f, links %.0f, oben %.0f", img.image.width, img.image.height, sheet.frames[0].left,
            sheet.frames[0].top));
    int other = 0;
    for (uint8_t p : img.image.pixels) other += p != 0 && (p < 40 || p > 47);
    check(other == 0, "shadow.spr: nur Werte 0 und 40 bis 47");
    bool centers = true;
    for (int b = 0; b < 8; ++b) {
        const int cx = (b % 4) * 64 + 32, cy = (b / 4) * 64 + 32;
        centers = centers && img.image.pixels[size_t(cy) * 256 + cx] == 47 - b;
        // Ränder der 64er-Felder sind leer: die Flecken überlappen nicht.
        centers = centers && img.image.pixels[size_t(cy - 32) * 256 + (b % 4) * 64] == 0;
    }
    check(centers, "shadow.spr: 8 Flecken zu 64 x 64, Mitte von Fleck i = 47 - i");
    ShadowBlob blob = make_shadow_blob(img.image, 0);
    check(blob.size == 64 && blob.level[32 * 64 + 32] == 8 && blob.level[0] == 0, "Fleck 0: Mitte Stufe 8, Ecke 0");
}

SILVER_TEST_DATA(scene_rooms) {
    // David (stdstill.anm, Bild 0, mit Schwert und Schatten) in 20 über die Raumliste verteilten Räumen, jeweils am
    // Standplatz ohne Angabe (Mitte der größten sichtbaren Bodenfläche), Ausschnitt um die Figur. Keine Ausnahme,
    // Flächen gezeichnet, in den meisten Räumen sichtbar.
    GameData gd(game_dir);
    std::vector<std::string> rooms = list_rooms(gd);
    LoadedModel david, sword;
    load_model(gd, "chars/david/david.chr", david);
    load_model(gd, "chars/daveswrd/daveswrd.chr", sword);
    std::vector<uint8_t> anim_file = read_file(gd.path("chars/david/stdstill.anm"));
    Animation anim = parse_animation(view(anim_file));
    std::vector<uint8_t> shadow_file = read_file(gd.path("sprites/shadow.spr"));
    SpriteSheet sheet = parse_sprite_sheet(view(shadow_file));
    const ShadowBlob blob = make_shadow_blob(decode_sprite(sheet, 0).image, 0);

    SceneActor a;
    a.model = &david.model;
    a.pose = model_anim_pose(david.model, sample_animation(anim, david.model.nodes.size(), 0));
    SceneAttachment at;
    at.model = &sword.model;
    at.node = 39;
    a.attachments.push_back(at);

    Surface s(640, 480);
    size_t drawn = 0, ok = 0, seen = 0;
    float hmin = 1e9f, hmax = 0;
    std::string hmin_room, hmax_room;
    const size_t want = 20, step = std::max<size_t>(1, rooms.size() / want);
    for (size_t i = 0; i < rooms.size() && drawn < want; i += step) {
        ++drawn;
        try {
            LoadedRoom room;
            load_room(gd, rooms[i], room);
            RoomScene scene(room.pak, room.data);
            scene.set_shadow(blob);
            Vec3 c;
            if (!scene.default_position(c)) {
                std::printf("     %s: keine Bodenfläche\n", rooms[i].c_str());
                ++ok;
                continue;
            }
            a.position = c;
            float fx = 0, fy = 0, fd = 0, hx = 0, hy = 0, hd = 0;
            scene.project(c, fx, fy, fd);
            scene.project(c + Vec3{0, 231, 0}, hx, hy, hd);
            const int sx = std::max(0, std::min(int(fx) - 320, scene.width() - 640));
            const int sy = std::max(0, std::min(int(fy) - 240, scene.height() - 480));
            SceneStats st = scene.draw(s, sx, sy, {a});
            const float h = std::sqrt((fx - hx) * (fx - hx) + (fy - hy) * (fy - hy));  // auch bei Rollwinkel
            if (h < hmin) hmin = h, hmin_room = rooms[i];
            if (h > hmax) hmax = h, hmax_room = rooms[i];
            seen += st.figure_pixels > st.hidden_pixels;
            ok += st.polygons > 0;
            std::printf(
                "     %s: Fuß %.0f,%.0f Tiefe %.0f, David %.0f Pixel hoch, %zu Figurenpixel, %zu verdeckt, %zu "
                "Schatten\n",
                rooms[i].c_str(), fx, fy, fd, h, st.figure_pixels, st.hidden_pixels, st.shadow_pixels);
        } catch (const std::exception& e) {
            std::printf("     %s: Ausnahme %s\n", rooms[i].c_str(), e.what());
        }
    }
    check(drawn == want && ok == want, fmt("%.0f von %.0f Räumen ohne Ausnahme gezeichnet", double(ok), double(drawn)));
    check(seen * 10 >= drawn * 8, fmt("in %.0f Räumen ist David (teilweise) zu sehen", double(seen)));
    std::printf("     Höhe von David: %.0f Pixel (%s) bis %.0f Pixel (%s)\n", hmin, hmin_room.c_str(), hmax,
                hmax_room.c_str());
}

SILVER_TEST_DATA(scene_figure_colors) {
    // Figurenfarben: Die Szene zeichnet Figuren mit der Raumpalette (Indizes 1 bis 119 = fixed.pal, belegt in
    // test_model_anim). Liefe eine Figurenfarbe über den Farbwürfel (Abschnitt 6), käme sie nur dann unverändert
    // heraus, wenn der Würfel für ihre Zelle wieder auf eine gleichfarbige Stelle zeigt. Gezählt über 20 Räume.
    GameData gd(game_dir);
    std::vector<std::string> rooms = list_rooms(gd);
    size_t same = 0, total = 0, rooms_n = 0;
    const size_t step = std::max<size_t>(1, rooms.size() / 20);
    for (size_t i = 0; i < rooms.size() && rooms_n < 20; i += step, ++rooms_n) {
        LoadedRoom room;
        load_room(gd, rooms[i], room);
        const Palette& pal = room.pak.background.palette;
        for (int k = 1; k <= 119; ++k) {
            const uint8_t r = pal.rgb[3 * k], g = pal.rgb[3 * k + 1], b = pal.rgb[3 * k + 2];
            const uint8_t j = room.data.colors.lookup(r, g, b);
            same += pal.color(j) == pal.color(uint8_t(k));
            ++total;
        }
    }
    check(total == rooms_n * 119 && rooms_n == 20, "Farbwürfel für alle Figurenfarben in 20 Räumen abgefragt");
    std::printf("     %zu von %zu Figurenfarben kommen über den Farbwürfel unverändert zurück\n", same, total);
}

// Karte #3561: der Auswahlring (SceneActor::ring_color) färbt Bodenpixel um die Figur in seiner Farbe, ohne Ring bleibt
// das Bild unverändert, ein grüner und ein blauer Ring unterscheiden sich.
SILVER_TEST_DATA(scene_selection_ring) {
    const GameData gd(game_dir);
    LoadedModel david;
    load_model(gd, "chars/david/david.chr", david);
    LoadedRoom room;
    load_room(gd, "haven/h_camptp", room);
    const RoomScene scene(room.pak, room.data);
    SceneActor a;
    a.model = &david.model;
    a.pose = model_rest_pose(david.model);
    a.shadow_diameter = 500;  // der Standplatz liegt weit hinten, ein kleiner Ring bliebe unter 10 Pixeln
    check(scene.default_position(a.position), "h_camptp hat einen Standplatz");
    float fx = 0, fy = 0, fd = 0;
    scene.project(a.position, fx, fy, fd);
    const int sx = std::max(0, std::min(int(fx) - 320, scene.width() - 640));
    const int sy = std::max(0, std::min(int(fy) - 240, scene.height() - 480));
    Surface plain(640, 480), green(640, 480), blue(640, 480);
    scene.draw(plain, sx, sy, {a});
    a.ring_color = 0x40d050;
    scene.draw(green, sx, sy, {a});
    a.ring_color = 0x4070f0;
    scene.draw(blue, sx, sy, {a});
    size_t changed = 0, differ = 0, outside = 0;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 640; ++x) {
            const size_t i = size_t(y) * 640 + x;
            changed += plain.pixels()[i] != green.pixels()[i];
            differ += green.pixels()[i] != blue.pixels()[i];
            // weit weg von der Figur ändert der Ring nichts
            outside += (std::abs(x - (int(fx) - sx)) > 200 || std::abs(y - (int(fy) - sy)) > 120) &&
                       plain.pixels()[i] != green.pixels()[i];
        }
    // Laufziel: Ring mit Punkt in der Mitte, auch ohne Figuren.
    SceneOptions opt;
    opt.target = a.position, opt.target_diameter = 500;
    Surface bare(640, 480), target(640, 480);
    scene.draw(bare, sx, sy, {});
    scene.draw(target, sx, sy, {}, opt);
    size_t marked = 0;
    for (size_t i = 0; i < size_t(640) * 480; ++i) marked += bare.pixels()[i] != target.pixels()[i];
    const size_t middle = size_t(int(fy) - sy) * 640 + size_t(int(fx) - sx);
    check(marked > 150 && bare.pixels()[middle] != target.pixels()[middle],
          fmt("Laufziel: %.0f Pixel, Punkt in der Mitte", double(marked)));
    check(changed > 150 && differ > 150 && outside == 0,
          fmt("Ring zeichnet %.0f Pixel, grün gegen blau %.0f, außerhalb %.0f", double(changed), double(differ),
              double(outside)));
}

SILVER_TEST(rasterizer_bounds_hold_every_written_pixel) {
    Surface s(64, 48);
    Rasterizer r(s);
    r.set_projection(10.0f, 32.0f, 24.0f);
    check(r.bounds().x1 == 0 && r.bounds().y1 == 0, "empty");
    const RasterVertex low[3] = {{-20, 0, 10}, {-10, 0, 10}, {-20, -10, 10}};
    const RasterVertex high[3] = {{10, 15, 10}, {20, 15, 10}, {10, 5, 10}};
    r.draw_flat(low, 3, 0xffffff);
    r.draw_flat(high, 3, 0xffffff);
    const RasterBounds b = r.bounds();
    size_t inside = 0;
    for (int y = b.y0; y < b.y1; ++y)
        for (int x = b.x0; x < b.x1; ++x) inside += r.depth()[size_t(y) * 64 + x] > 0;
    check(inside > 0, "pixels in the box");
    check(inside == r.pixels_written(), "box holds all");
    r.clear_depth();
    check(r.bounds().x1 == 0, "cleared");
}

#include "nav_view.h"

#include "platform/clock.h"
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "assets/game_data.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "platform/window.h"
#include "world/exits.h"
#include "world/navigation.h"
#include "world/room_walk.h"

namespace silver {
namespace {

uint32_t blend(uint32_t a, uint32_t b) {
    return ((a >> 1) & 0x7f7f7f) + ((b >> 1) & 0x7f7f7f);
}

void put(Surface& s, int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < s.width() && y < s.height()) s.pixels()[size_t(y) * s.width() + x] = c;
}

// Strecke mit Bresenham, Punkte außerhalb werden übersprungen (Strecken sind kurz genug, ohne Schnitt).
void line(Surface& s, float x0, float y0, float x1, float y1, uint32_t color, int thick = 1) {
    const float lim = 20000;
    if (std::fabs(x0) > lim || std::fabs(y0) > lim || std::fabs(x1) > lim || std::fabs(y1) > lim) return;
    int ax = int(std::lround(x0)), ay = int(std::lround(y0));
    const int bx = int(std::lround(x1)), by = int(std::lround(y1));
    const int dx = std::abs(bx - ax), dy = -std::abs(by - ay);
    const int sx = ax < bx ? 1 : -1, sy = ay < by ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        for (int t = 0; t < thick; ++t)
            for (int u = 0; u < thick; ++u) put(s, ax + t - thick / 2, ay + u - thick / 2, color);
        if (ax == bx && ay == by) break;
        const int e2 = 2 * err;
        if (e2 >= dy) err += dy, ax += sx;
        if (e2 <= dx) err += dx, ay += sy;
    }
}

void square(Surface& s, float x, float y, int r, uint32_t color) {
    const int cx = int(std::lround(x)), cy = int(std::lround(y));
    for (int j = -r; j <= r; ++j)
        for (int i = -r; i <= r; ++i) put(s, cx + i, cy + j, color);
}

struct ScreenPt {
    float x, y;
};

// Füllt ein Polygon (gerade/ungerade) halbdurchsichtig.
void fill(Surface& s, const std::vector<ScreenPt>& p, uint32_t color) {
    if (p.size() < 3) return;
    float lo = p[0].y, hi = p[0].y;
    for (const ScreenPt& q : p) lo = std::min(lo, q.y), hi = std::max(hi, q.y);
    const int y0 = std::max(0, int(std::ceil(lo))), y1 = std::min(s.height() - 1, int(std::floor(hi)));
    std::vector<float> xs;
    for (int y = y0; y <= y1; ++y) {
        xs.clear();
        const float fy = y + 0.5f;
        for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
            if ((p[i].y > fy) != (p[j].y > fy))
                xs.push_back(p[i].x + (fy - p[i].y) * (p[j].x - p[i].x) / (p[j].y - p[i].y));
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            const int a = std::max(0, int(std::ceil(xs[k] - 0.5f))),
                      b = std::min(s.width() - 1, int(std::floor(xs[k + 1] - 0.5f)));
            uint32_t* row = s.pixels() + size_t(y) * s.width();
            for (int x = a; x <= b; ++x) row[x] = blend(row[x], color);
        }
    }
}

bool in_screen_poly(const std::vector<ScreenPt>& p, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < p[i].x + (y - p[i].y) * (p[j].x - p[i].x) / (p[j].y - p[i].y)) in = !in;
    return in;
}

struct NavRoom {
    std::string name;
    RoomPak pak;
    RoomData rd;
    RoomWalkData walk;
    NavMesh mesh;
    CameraProjection proj;
    std::vector<RoomExit> exits;
};

std::unique_ptr<NavRoom> load_room(const GameData& data, const LevelTable& levels, const std::string& name) {
    std::unique_ptr<NavRoom> r(new NavRoom);
    r->name = name;
    std::vector<uint8_t> file = read_file(data.room_pak(name));
    r->pak = parse_room_pak({file.data(), file.size()});
    r->rd = parse_room_data(r->pak);
    r->walk = parse_room_walk(r->rd.geometry);
    r->mesh = NavMesh(r->rd.geometry, r->walk);
    r->proj = make_projection(r->rd.camera, r->pak.background.image.width, r->pak.background.image.height);
    r->exits = room_exits(r->rd.geometry, r->walk, levels);
    log_line("Navigation %s: %zu Böden in %d Gebieten, %zu Übergänge, %zu Stufen, %zu Randkanten, %zu Türsätze",
             name.c_str(), r->walk.floor_faces.size(), r->mesh.component_count(), r->walk.portals.size(),
             r->walk.steps.size(), r->walk.boundaries.size(), r->walk.doors.size());
    for (const RoomExit& e : r->exits) {
        float sx = 0, sy = 0, z = 0;
        r->proj.project(e.walk_to, sx, sy, z);
        log_line("  Ausgang %d (Fläche %u, Türsatz %d) -> %s Ausgang %d, Laufziel %.0f %.0f %.0f (Bild %.0f, %.0f)",
                 e.exit, e.face, e.record, e.target.empty() ? "?" : e.target.c_str(), e.target_exit, e.walk_to.x,
                 e.walk_to.y, e.walk_to.z, sx, sy);
    }
    return r;
}

class NavView {
public:
    NavView(const GameData& data, const NavViewOptions& opt) : data_(data), levels_(load_level_table(data)) {
        enter(opt.room, -1);
        set_scroll(opt.scroll_x, opt.scroll_y);
    }

    // Lädt einen Raum; arrive_exit >= 0: Ankunft durch diesen Ausgang, sonst Startpunkt nach Ausgang 0.
    void enter(const std::string& name, int arrive_exit) {
        room_ = load_room(data_, levels_, name);
        path_ = NavPath();
        pending_exit_ = -1;
        has_target_ = false;
        has_arrival_ = false;
        Arrival arr;
        const int e = arrive_exit >= 0 ? arrive_exit : (room_->exits.empty() ? -1 : room_->exits.front().exit);
        if (e >= 0 && find_arrival(room_->walk, e, arr) && room_->mesh.ground(arr.arrive, start_)) {
            arrival_ = arr;
            has_arrival_ = arrive_exit >= 0;
            has_start_ = true;
        } else {
            has_start_ = false;
            for (const NavFloor& f : room_->mesh.floors())
                if (std::fabs(f.normal.y) > 0.5f && room_->mesh.ground(f.centroid, start_)) {
                    has_start_ = true;
                    break;
                }
        }
        if (has_start_) {
            float sx, sy, z;
            if (room_->proj.project(start_, sx, sy, z)) set_scroll(int(sx) - 320, int(sy) - 240);
            log_line("  Startpunkt %.0f %.0f %.0f%s", start_.x, start_.y, start_.z,
                     arrive_exit >= 0 ? " (Ankunft, Türsatz Punkt C)" : "");
        } else {
            set_scroll(0, 0);
        }
    }

    void set_scroll(int x, int y) {
        const int w = room_->pak.background.image.width, h = room_->pak.background.image.height;
        scroll_x_ = std::max(0, std::min(x, w - 640));
        scroll_y_ = std::max(0, std::min(y, h - 480));
    }

    void click(int sx, int sy) {
        // Türfläche getroffen? Dann Weg zum Ausgang.
        for (size_t i = 0; i < room_->exits.size(); ++i) {
            std::vector<ScreenPt> p;
            if (project_poly(room_->exits[i].polygon, p) && in_screen_poly(p, sx + 0.5f, sy + 0.5f)) {
                pending_exit_ = int(i);
                target_ = room_->exits[i].walk_to;
                has_target_ = true;
                plan();
                log_line("Klick %d,%d auf Ausgang %d -> %s", sx, sy, room_->exits[i].exit,
                         room_->exits[i].target.c_str());
                return;
            }
        }
        pending_exit_ = -1;
        const FloorHit hit = pick_floor(room_->mesh, room_->proj, sx, sy, scroll_x_, scroll_y_);
        if (!hit.hit) {
            log_line("Klick %d,%d (Hintergrund %d,%d): kein Boden", sx, sy, sx + scroll_x_, sy + scroll_y_);
            has_target_ = false;
            path_ = NavPath();
            return;
        }
        target_ = hit.point;
        has_target_ = true;
        log_line("Klick %d,%d (Hintergrund %d,%d): Boden %d bei %.1f %.1f %.1f, Bodenhöhe dort %.1f", sx, sy,
                 sx + scroll_x_, sy + scroll_y_, hit.floor, hit.point.x, hit.point.y, hit.point.z,
                 room_->mesh.height_at(hit.floor, hit.point.x, hit.point.z));
        plan();
    }

    void set_start(int sx, int sy) {
        const FloorHit hit = pick_floor(room_->mesh, room_->proj, sx, sy, scroll_x_, scroll_y_);
        if (!hit.hit) return;
        start_ = hit.point;
        has_start_ = true;
        has_arrival_ = false;
        plan();
    }

    void plan() {
        path_ = NavPath();
        if (!has_start_ || !has_target_) return;
        path_ = room_->mesh.find_path(start_, target_);
        if (!path_.found) {
            log_line("  kein Weg (anderes Gebiet)");
            return;
        }
        log_line("  Weg: %zu Punkte, %zu Böden, Länge %.0f", path_.points.size(), path_.corridor.size(), path_.length);
        for (const Vec3& p : path_.points) {
            float sx, sy, z;
            room_->proj.project(p, sx, sy, z);
            log_line("    %.1f %.1f %.1f (Bild %.0f, %.0f)", p.x, p.y, p.z, sx - scroll_x_, sy - scroll_y_);
        }
    }

    // Raumwechsel durch den Ausgang mit Nummer exit (oder den angeklickten, exit < 0).
    bool take_exit(int exit) {
        const RoomExit* e = nullptr;
        if (exit < 0 && pending_exit_ >= 0) e = &room_->exits[size_t(pending_exit_)];
        for (const RoomExit& x : room_->exits)
            if (!e && x.exit == exit) e = &x;
        if (!e) {
            log_line("Ausgang %d gibt es in %s nicht", exit, room_->name.c_str());
            return false;
        }
        if (e->target.empty() || !file_exists(data_.room_pak(e->target))) {
            log_line("Ausgang %d: Zielraum %s fehlt", e->exit, e->target.c_str());
            return false;
        }
        const std::string from = room_->name, to = e->target;
        const int arrive = e->target_exit, number = e->exit;
        log_line("Raumwechsel %s Ausgang %d -> %s Ausgang %d", from.c_str(), number, to.c_str(), arrive);
        enter(to, arrive);
        return true;
    }

    bool update(const Window& win) {
        bool changed = false;
        int x = scroll_x_, y = scroll_y_;
        if (win.key_down(VK_LEFT)) x -= 8;
        if (win.key_down(VK_RIGHT)) x += 8;
        if (win.key_down(VK_UP)) y -= 8;
        if (win.key_down(VK_DOWN)) y += 8;
        if (x != scroll_x_ || y != scroll_y_) {
            set_scroll(x, y);
            changed = true;
        }
        const bool tab = win.key_down(VK_TAB);
        if (tab && !tab_held_) show_walk_ = !show_walk_, changed = true;
        tab_held_ = tab;
        const bool enter_key = win.key_down(VK_RETURN);
        if (enter_key && !enter_held_ && pending_exit_ >= 0) changed = take_exit(-1) || changed;
        enter_held_ = enter_key;
        const bool l = win.mouse_left(), r = win.mouse_right();
        if (win.mouse_seen()) {
            int mx = 0, my = 0;
            win.mouse_in(640, 480, mx, my);
            if (l && !left_held_) click(mx, my), changed = true;
            if (r && !right_held_) set_start(mx, my), changed = true;
        }
        left_held_ = l;
        right_held_ = r;
        return changed;
    }

    void draw(Surface& s) const {
        s.clear(0);
        const RoomPak& pak = room_->pak;
        s.blit(pak.background.image, pak.background.palette, -scroll_x_, -scroll_y_);
        const NavMesh& mesh = room_->mesh;
        if (show_walk_) {
            static const uint32_t tints[6] = {rgb(40, 220, 60),  rgb(40, 200, 200), rgb(160, 230, 40),
                                              rgb(40, 140, 230), rgb(200, 200, 40), rgb(230, 120, 200)};
            for (const NavFloor& f : mesh.floors()) {
                std::vector<ScreenPt> p;
                if (!project_poly(f.poly, p)) continue;
                fill(s, p, tints[f.component % 6]);
            }
            for (const NavFloor& f : mesh.floors()) {
                std::vector<ScreenPt> p;
                if (!project_poly(f.poly, p)) continue;
                for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
                    line(s, p[j].x, p[j].y, p[i].x, p[i].y, rgb(20, 120, 20));
            }
            const RoomGeometry& g = room_->rd.geometry;
            for (const WalkBoundary& b : room_->walk.boundaries)
                seg(s, g.vertices[b.v0], g.vertices[b.v1], rgb(220, 40, 40), 1);
            for (const WalkPortal& p : room_->walk.portals)
                seg(s, g.vertices[p.v0], g.vertices[p.v1], rgb(120, 220, 255), 1);
            for (size_t k = 0; k < mesh.links().size(); ++k)
                for (const NavLink& l : mesh.links()[k])
                    if (l.step) seg(s, l.a, l.b, rgb(255, 150, 30), 2);
            for (const RoomExit& e : room_->exits) {
                std::vector<ScreenPt> p;
                if (project_poly(e.polygon, p)) {
                    fill(s, p, rgb(200, 40, 220));
                    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
                        line(s, p[j].x, p[j].y, p[i].x, p[i].y, rgb(255, 80, 255));
                }
                if (e.record >= 0) {
                    const DoorRecord& d = room_->walk.doors[size_t(e.record)];
                    seg(s, d.edge0(), d.edge1(), rgb(0, 255, 255), 2);
                    mark(s, d.point_a(), 3, rgb(255, 0, 0));
                    mark(s, d.point_b(), 3, rgb(60, 60, 255));
                    mark(s, d.point_c(), 3, rgb(0, 255, 0));
                }
                mark(s, e.walk_to, 3, rgb(255, 255, 255));
            }
        }
        if (has_arrival_) {
            seg(s, arrival_.start, arrival_.arrive, rgb(255, 255, 255), 2);
            mark(s, arrival_.start, 4, rgb(60, 60, 255));
        }
        if (path_.found)
            for (size_t i = 1; i < path_.points.size(); ++i)
                seg(s, path_.points[i - 1], path_.points[i], rgb(255, 255, 0), 3);
        for (const Vec3& p : path_.points) mark(s, p, 2, rgb(255, 160, 0));
        if (has_start_) mark(s, start_, 5, rgb(255, 255, 255)), mark(s, start_, 3, rgb(0, 0, 0));
        if (has_target_) mark(s, target_, 5, rgb(255, 255, 0)), mark(s, target_, 3, rgb(255, 0, 0));
    }

private:
    bool project_poly(const std::vector<Vec3>& poly, std::vector<ScreenPt>& out) const {
        out.clear();
        for (const Vec3& v : poly) {
            float sx, sy, z;
            if (!room_->proj.project(v, sx, sy, z, 10.0f)) return false;
            out.push_back({sx - scroll_x_, sy - scroll_y_});
        }
        return true;
    }
    void seg(Surface& s, const Vec3& a, const Vec3& b, uint32_t c, int thick) const {
        float ax, ay, bx, by, z;
        if (!room_->proj.project(a, ax, ay, z, 10.0f) || !room_->proj.project(b, bx, by, z, 10.0f)) return;
        line(s, ax - scroll_x_, ay - scroll_y_, bx - scroll_x_, by - scroll_y_, c, thick);
    }
    void mark(Surface& s, const Vec3& p, int r, uint32_t c) const {
        float x, y, z;
        if (room_->proj.project(p, x, y, z, 10.0f)) square(s, x - scroll_x_, y - scroll_y_, r, c);
    }

    const GameData& data_;
    LevelTable levels_;
    std::unique_ptr<NavRoom> room_;
    int scroll_x_ = 0, scroll_y_ = 0;
    Vec3 start_, target_;
    bool has_start_ = false, has_target_ = false, has_arrival_ = false;
    Arrival arrival_;
    NavPath path_;
    int pending_exit_ = -1;
    bool show_walk_ = true, tab_held_ = false, enter_held_ = false, left_held_ = false, right_held_ = false;
};

}  // namespace

int run_nav_view(const GameData& data, const NavViewOptions& opt) {
    NavView view(data, opt);
    if (opt.exit >= 0) view.take_exit(opt.exit);
    if (opt.click) view.click(opt.click_x, opt.click_y);
    Surface screen(640, 480);
    view.draw(screen);
    Window win("Silver (re-silver) Navigation", 640 * opt.scale, 480 * opt.scale);
    const uint32_t start = tick_ms();
    bool shot_done = opt.shot.empty();
    while (win.pump_messages()) {
        const double t = (tick_ms() - start) / 1000.0;
        if (view.update(win)) view.draw(screen);
        win.present(screen);
        if (!shot_done && t >= opt.shot_at) {
            screen.save_bmp(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && t >= opt.quit_after) break;
        sleep_ms(15);
    }
    return 0;
}

}  // namespace silver

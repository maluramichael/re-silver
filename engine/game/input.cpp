#include "game/input.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "game/game_session.h"
#include "world/navigation.h"

namespace silver::game {

std::string describe(const Command& c) {
    char buf[160];
    switch (c.kind) {
        case Command::Kind::MoveTo:
            std::snprintf(buf, sizeof(buf), "%s zu %.0f %.0f %.0f", c.run ? "laufe" : "gehe", c.target.x, c.target.y,
                          c.target.z);
            break;
        case Command::Kind::MoveDir:
            std::snprintf(buf, sizeof(buf), "Richtung %.2f %.2f%s", c.direction.x, c.direction.z,
                          c.run ? " laufend" : "");
            break;
        case Command::Kind::Face:
            std::snprintf(buf, sizeof(buf), "face %.0f %.0f %.0f", c.target.x, c.target.y, c.target.z);
            break;
        case Command::Kind::Stop:
            std::snprintf(buf, sizeof(buf), "halt");
            break;
        case Command::Kind::UseExit:
            std::snprintf(buf, sizeof(buf), "Ausgang %d%s", c.exit, c.run ? " laufend" : "");
            break;
        case Command::Kind::Action:
            std::snprintf(buf, sizeof(buf), "Aktion %d Ziel %d", int(c.action), int(c.target_actor));
            break;
        case Command::Kind::SelectHero:
            std::snprintf(buf, sizeof(buf), "Held %d%s", c.hero + 1, c.add ? " dazu" : "");
            break;
        case Command::Kind::SelectAll:
            std::snprintf(buf, sizeof(buf), "alle Helden");
            break;
        case Command::Kind::CycleHero:
            std::snprintf(buf, sizeof(buf), "nächster Held");
            break;
        case Command::Kind::Talk:
            std::snprintf(buf, sizeof(buf), "ansprechen %d", int(c.target_actor));
            break;
        case Command::Kind::DialogNext:
            std::snprintf(buf, sizeof(buf), "Dialog weiter");
            break;
        case Command::Kind::DialogAnswer:
            std::snprintf(buf, sizeof(buf), "Dialog %s", c.yes ? "ja" : "nein");
            break;
        case Command::Kind::DialogHeroes:
            std::snprintf(buf, sizeof(buf), "Gefährten %zu", c.heroes.size());
            break;
        case Command::Kind::DialogClose:
            std::snprintf(buf, sizeof(buf), "Händler verlassen");
            break;
        default:
            if (c.about_items())
                std::snprintf(buf, sizeof(buf), "item order %d, item %d, target %d", int(c.kind), int(c.item),
                              int(c.target_actor));
            else
                std::snprintf(buf, sizeof(buf), "nichts");
            break;
    }
    return buf;
}

void output_to_background(const GameSession& s, const InputFrame& in, int x, int y, int& bx, int& by) {
    const Viewport& v = s.viewport();
    const int ow = in.output_w > 0 ? in.output_w : v.width, oh = in.output_h > 0 ? in.output_h : v.height;
    bx = s.scroll_x() + (x + in.ui_dx) * v.width / ow;
    by = s.scroll_y() + y * v.height / oh;
}

namespace {

struct P2 {
    float x, y;
};

bool inside(const std::vector<P2>& p, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < p[i].x + (y - p[i].y) * (p[j].x - p[i].x) / (p[j].y - p[i].y)) in = !in;
    return in;
}

float edge_dist(const std::vector<P2>& p, float x, float y) {
    float best = std::numeric_limits<float>::max();
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        const float ax = p[j].x, ay = p[j].y, dx = p[i].x - ax, dy = p[i].y - ay;
        const float l2 = dx * dx + dy * dy;
        float t = l2 > 0 ? ((x - ax) * dx + (y - ay) * dy) / l2 : 0;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        const float ex = ax + dx * t - x, ey = ay + dy * t - y;
        best = std::min(best, std::sqrt(ex * ex + ey * ey));
    }
    return best;
}

}  // namespace

int exit_at(const GameSession& s, int bg_x, int bg_y) {
    if (!s.has_room()) return -1;
    const Room& r = s.room();
    int best = -1;
    float best_depth = std::numeric_limits<float>::max();
    for (const RoomExit& e : r.exits) {
        std::vector<P2> poly;
        bool ok = e.polygon.size() >= 3;
        for (const Vec3& v : e.polygon) {
            float px = 0, py = 0, d = 0;
            if (!r.projection.project(v, px, py, d)) {
                ok = false;
                break;
            }
            poly.push_back({px, py});
        }
        if (!ok) continue;
        const float fx = float(bg_x) + 0.5f, fy = float(bg_y) + 0.5f;
        // Türflächen stehen oft schräg zur Kamera und sind im Bild schmal: 6 Pixel Rand zählen mit (eigene Wahl).
        if (!inside(poly, fx, fy) && edge_dist(poly, fx, fy) > 6.0f) continue;
        float cx = 0, cy = 0, depth = 0;
        r.projection.project(e.center, cx, cy, depth);
        if (depth < best_depth) best_depth = depth, best = e.exit;
    }
    return best;
}

int32_t talk_actor_at(const GameSession& s, int bg_x, int bg_y) {
    if (!s.has_room()) return 0;
    const CameraProjection& pr = s.room().projection;
    int32_t best = 0;
    float best_depth = std::numeric_limits<float>::max();
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        float fx = 0, fy = 0, fd = 0, hx = 0, hy = 0, hd = 0;
        if (!pr.project(a.position, fx, fy, fd) || !pr.project(a.position + Vec3{0, 220.0f, 0}, hx, hy, hd)) continue;
        const float top = std::min(fy, hy), bottom = std::max(fy, hy);
        const float half = std::max(8.0f, (bottom - top) * 0.225f);
        const float cx = (fx + hx) * 0.5f;
        if (float(bg_x) < cx - half || float(bg_x) > cx + half || float(bg_y) < top || float(bg_y) > bottom) continue;
        if (fd >= best_depth || !s.can_talk(a.handle)) continue;
        best_depth = fd;
        best = a.handle;
    }
    return best;
}

void ClassicInput::update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) {
    hover_ = Hover();
    select_heroes(in, out);
    if (!s.has_room()) return;
    const FloorHit hit = update_hover(in, s);
    if (update_combat(in, s, out)) return;  // Strg/Umschalt plus Maus: Kampf (engine/game/combat_input.cpp)
    click_world(in, s, hit, out);
}

void ClassicInput::select_heroes(const InputFrame& in, std::vector<Command>& out) {
    const ui::UiInput& u = in.ui;
    if (u.key(keys()[KeyAction::Hero1])) out.push_back(Command::select_hero(0, in.alt));
    if (u.key(keys()[KeyAction::Hero2])) out.push_back(Command::select_hero(1, in.alt));
    if (u.key(keys()[KeyAction::Hero3])) out.push_back(Command::select_hero(2, in.alt));
    if (u.key(keys()[KeyAction::SelectAll])) out.push_back(Command::simple(Command::Kind::SelectAll));
    if (u.key(keys()[KeyAction::CycleHero])) out.push_back(Command::simple(Command::Kind::CycleHero));
}

FloorHit ClassicInput::update_hover(const InputFrame& in, const GameSession& s) {
    int bx = 0, by = 0;
    output_to_background(s, in, in.ui.mouse_x, in.ui.mouse_y, bx, by);
    const int e = exit_at(s, bx, by);
    const int32_t who = talk_actor_at(s, bx, by);
    FloorHit hit;
    if (who) {
        hover_.kind = Hover::Kind::Talk;
        hover_.actor = who;
    } else if (e >= 0) {
        hover_.kind = s.exit_blocked(e) ? Hover::Kind::ExitBlocked : Hover::Kind::Exit;
        hover_.exit = e;
    } else {
        Vec3 o, d;
        camera_ray(s.room().projection, float(bx) + 0.5f, float(by) + 0.5f, o, d);
        hit = s.room().mesh.raycast(o, d);
        if (hit.hit) hover_.kind = Hover::Kind::Floor;
    }
    return hit;
}

void ClassicInput::click_world(const InputFrame& in, const GameSession&, const FloorHit& hit,
                               std::vector<Command>& out) {
    const ui::UiInput& u = in.ui;
    if (!u.left_pressed) return;
    const bool dbl = u.time - last_click_ <= kDoubleClickSeconds &&
                     std::abs(u.mouse_x - last_x_) <= kDoubleClickPixels &&
                     std::abs(u.mouse_y - last_y_) <= kDoubleClickPixels;
    last_click_ = dbl ? -10 : u.time;
    last_x_ = u.mouse_x;
    last_y_ = u.mouse_y;
    if (hover_.kind == Hover::Kind::Talk)
        out.push_back(Command::talk(hover_.actor));
    else if (hover_.kind == Hover::Kind::Exit)
        out.push_back(Command::use_exit(hover_.exit, dbl));
    else if (hover_.kind == Hover::Kind::Floor)
        out.push_back(Command::move_to(hit.point, dbl));
}

}  // namespace silver::game

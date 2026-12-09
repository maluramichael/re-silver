#include "room_overlay.h"

#include "platform/os.h"

#include <algorithm>
#include <cmath>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "platform/window.h"

namespace silver {
namespace {

uint32_t blend(uint32_t a, uint32_t b) {
    return ((a >> 1) & 0x7f7f7f) + ((b >> 1) & 0x7f7f7f);
}

// Liang-Barsky: schneidet die Strecke auf [0, w) x [0, h). false, wenn nichts übrig bleibt.
bool clip(float& x0, float& y0, float& x1, float& y1, float w, float h) {
    float t0 = 0, t1 = 1;
    const float dx = x1 - x0, dy = y1 - y0;
    const float p[4] = {-dx, dx, -dy, dy};
    const float q[4] = {x0, w - 1 - x0, y0, h - 1 - y0};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0) {
            if (q[i] < 0) return false;
            continue;
        }
        const float t = q[i] / p[i];
        if (p[i] < 0)
            t0 = std::max(t0, t);
        else
            t1 = std::min(t1, t);
        if (t0 > t1) return false;
    }
    const float ax = x0 + t0 * dx, ay = y0 + t0 * dy;
    x1 = x0 + t1 * dx;
    y1 = y0 + t1 * dy;
    x0 = ax;
    y0 = ay;
    return true;
}

void line(Surface& s, float x0, float y0, float x1, float y1, uint32_t color) {
    if (!clip(x0, y0, x1, y1, float(s.width()), float(s.height()))) return;
    int ax = int(std::lround(x0)), ay = int(std::lround(y0));
    const int bx = int(std::lround(x1)), by = int(std::lround(y1));
    const int dx = std::abs(bx - ax), dy = -std::abs(by - ay);
    const int stx = ax < bx ? 1 : -1, sty = ay < by ? 1 : -1;
    int err = dx + dy;
    uint32_t* px = s.pixels();
    for (;;) {
        if (ax >= 0 && ay >= 0 && ax < s.width() && ay < s.height()) px[size_t(ay) * s.width() + ax] = color;
        if (ax == bx && ay == by) break;
        const int e2 = 2 * err;
        if (e2 >= dy) err += dy, ax += stx;
        if (e2 <= dx) err += dx, ay += sty;
    }
}

// Farbverlauf nah (rot) über gelb, grün nach fern (blau), t in [0, 1].
uint32_t ramp(float t) {
    t = std::min(1.0f, std::max(0.0f, t));
    const float r = t < 0.5f ? 1.0f : 2.0f - 2.0f * t;
    const float g = t < 0.5f ? 2.0f * t : 1.0f - (t - 0.5f);
    const float b = t < 0.5f ? 0.0f : 2.0f * t - 1.0f;
    return rgb(uint8_t(r * 255), uint8_t(g * 255), uint8_t(b * 255));
}

}  // namespace

void draw_room_overlay(Surface& s, const RoomPak& pak, const RoomData& rd, const std::vector<float>& depth,
                       float depth_min, float depth_max, int scroll_x, int scroll_y, int overlay) {
    const int bw = pak.background.image.width, bh = pak.background.image.height;
    if (overlay & RoomView::kOcclusion) {
        uint32_t* px = s.pixels();
        const float range = std::max(1.0f, depth_max - depth_min);
        for (int y = 0; y < s.height(); ++y) {
            const int by = y + scroll_y;
            if (by < 0 || by >= bh) continue;
            for (int x = 0; x < s.width(); ++x) {
                const int bx = x + scroll_x;
                if (bx < 0 || bx >= bw) continue;
                const float d = depth[size_t(by) * bw + bx];
                if (d == 0) continue;  // Kachel ohne Lagen: verdeckt nie
                uint32_t& p = px[size_t(y) * s.width() + x];
                p = blend(p, d < 0 ? rgb(200, 0, 200) : ramp((d - depth_min) / range));
            }
        }
        // Kachelraster dort, wo es Lagen gibt
        const RoomOcclusion& occ = rd.occlusion;
        for (const OcclusionTile& t : occ.tiles) {
            if (t.layers.empty()) continue;
            const float x = float(t.x - scroll_x), y = float(t.y - scroll_y);
            line(s, x, y, x + 31, y, rgb(90, 90, 90));
            line(s, x, y, x, y + 31, rgb(90, 90, 90));
        }
    }
    if (overlay & RoomView::kGeometry) {
        const RoomGeometry& g = rd.geometry;
        const CameraProjection proj = make_projection(rd.camera, bw, bh);
        std::vector<float> sx(g.vertices.size()), sy(g.vertices.size());
        std::vector<uint8_t> ok(g.vertices.size());
        for (size_t i = 0; i < g.vertices.size(); ++i) {
            float z;
            ok[i] = proj.project(g.vertices[i], sx[i], sy[i], z, 10.0f);
            sx[i] -= float(scroll_x);
            sy[i] -= float(scroll_y);
        }
        // Erst die übrigen Flächen, dann der Boden obenauf.
        for (int pass = 0; pass < 2; ++pass) {
            for (const RoomFace& f : g.faces) {
                if (f.is_floor() != (pass == 1)) continue;
                const uint32_t color = f.is_floor() ? rgb(40, 255, 40) : rgb(230, 210, 40);
                for (uint32_t k = 0; k < f.vertex_count; ++k) {
                    const uint16_t a = g.indices[f.first_index + k];
                    const uint16_t b = g.indices[f.first_index + (k + 1) % f.vertex_count];
                    if (ok[a] && ok[b]) line(s, sx[a], sy[a], sx[b], sy[b], color);
                }
            }
        }
    }
}

void RoomView::load(const std::string& room) {
    std::vector<uint8_t> file = read_file(data_.room_pak(room));
    RoomPak pak = parse_room_pak({file.data(), file.size()});
    RoomData rd = parse_room_data(pak);
    const int w = pak.background.image.width, h = pak.background.image.height;
    std::vector<float> depth(size_t(w) * h);
    float lo = 1e30f, hi = -1e30f;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float d = rd.occlusion.depth_estimate(x, y);
            depth[size_t(y) * w + x] = d;
            if (d > 0) lo = std::min(lo, d), hi = std::max(hi, d);
        }
    file_ = std::move(file);
    pak_ = std::move(pak);
    room_data_ = std::move(rd);
    depth_ = std::move(depth);
    depth_min_ = lo < hi ? lo : 0;
    depth_max_ = lo < hi ? hi : 1;
    room_ = room;
    set_scroll(0, 0);
    log_line("Raum %s: %dx%d, %zu Flächen, %zu Ecken, Kamera %.1f mm, Filmbreite %.1f mm", room.c_str(), w, h,
             room_data_.geometry.faces.size(), room_data_.geometry.vertices.size(), room_data_.camera.lens_mm,
             room_data_.camera.film_mm);
}

void RoomView::set_scroll(int x, int y) {
    const int w = pak_.background.image.width, h = pak_.background.image.height;
    scroll_x_ = std::max(0, std::min(x, w - view_w_));
    scroll_y_ = std::max(0, std::min(y, h - view_h_));
}

bool RoomView::update(const Window& win, int view_w, int view_h) {
    view_w_ = view_w;
    view_h_ = view_h;
    if (!loaded()) return false;
    const int step = 8;
    const int ox = scroll_x_, oy = scroll_y_;
    int x = scroll_x_, y = scroll_y_;
    if (win.key_down(VK_LEFT)) x -= step;
    if (win.key_down(VK_RIGHT)) x += step;
    if (win.key_down(VK_UP)) y -= step;
    if (win.key_down(VK_DOWN)) y += step;
    set_scroll(x, y);
    bool changed = ox != scroll_x_ || oy != scroll_y_;
    const bool tab = win.key_down(VK_TAB);
    if (tab && !tab_held_) {
        overlay_ = (overlay_ + 1) & kBoth;
        changed = true;
    }
    tab_held_ = tab;
    return changed;
}

void RoomView::draw(Surface& s) const {
    s.clear(0);
    if (!loaded()) return;
    s.blit(pak_.background.image, pak_.background.palette, -scroll_x_, -scroll_y_);
    if (overlay_ != kNone)
        draw_room_overlay(s, pak_, room_data_, depth_, depth_min_, depth_max_, scroll_x_, scroll_y_, overlay_);
}

}  // namespace silver

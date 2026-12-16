#include "game/magic_input.h"

#include <cmath>

#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {

namespace {
constexpr int kKeyQ = 0x51;
constexpr int kKeyE = 0x45;
constexpr int kMouseRanged = 34;  // ui::MouseCursor::RangedMagic
constexpr int kMouseArea = 33;    // ui::MouseCursor::AreaMagic
constexpr float kPi = 3.14159265f;

// Sehstrahl durch ein Hintergrundpixel, geschnitten mit der waagrechten Ebene in Höhe y (wie der Schatten in
// scene/room_scene.cpp).
bool ray_to_plane(const CameraProjection& pr, float bx, float by, float y, Vec3& out) {
    const float a_r = -(bx - pr.cx) / pr.focal_px, a_u = -(by - pr.cy) / pr.focal_px;
    const Vec3 dir = pr.forward + pr.right * a_r + pr.up * a_u;
    if (std::fabs(dir.y) < 1e-6f) return false;
    const float t = (y - pr.eye.y) / dir.y;
    if (t <= 0) return false;
    out = pr.eye + dir * t;
    return true;
}
}  // namespace

int32_t MagicInput::actor_at(const GameSession& s, const InputFrame& in, int x, int y) {
    if (!s.has_room()) return 0;
    int bx = 0, by = 0;
    output_to_background(s, in, x, y, bx, by);
    int32_t best = 0;
    float bd = kPickRadiusPx;
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        if (a.gone || s.magic().defeated(a.handle)) continue;
        float px, py, d;
        if (!s.room().projection.project(a.position + Vec3{0, kChestHeight, 0}, px, py, d)) continue;
        const float dist = std::sqrt((px - float(bx)) * (px - float(bx)) + (py - float(by)) * (py - float(by)));
        if (dist < bd) bd = dist, best = a.handle;
    }
    return best;
}

int32_t MagicInput::enemy_in_front(const GameSession& s) {
    const Actor* p = s.primary_actor();
    if (!p) return 0;
    const float yaw = p->yaw * kPi / 180.0f;
    const float fx = std::sin(yaw), fz = std::cos(yaw);
    int32_t best = 0;
    float bd = 1500.0f;
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        if (!a.enemy || a.gone || s.magic().defeated(a.handle)) continue;
        const float dx = a.position.x - p->position.x, dz = a.position.z - p->position.z;
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d < 1 || d >= bd) continue;
        if ((dx * fx + dz * fz) / d < std::cos(kPi / 4)) continue;  // außerhalb von 90 Grad
        bd = d, best = a.handle;
    }
    return best;
}

bool MagicInput::update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) {
    cursor_ = -1;
    const Actor* p = s.primary_actor();
    if (!p) return false;
    for (int k = 0; k < 3; ++k)
        if (in.ui.key(keys_.vk[int(KeyAction::Magic1) + k])) out.push_back(Command::select_orb(-1, k));
    if (scheme_ == Scheme::Modern) {
        for (int k = 0; k < kOrbCount; ++k)
            if (in.ui.key('1' + k)) out.push_back(Command::select_orb(k));
        if (s.magic().equipped(p->handle) >= 0) {
            if (in.ui.key(kKeyQ)) {
                const int32_t t = enemy_in_front(s);
                if (t) out.push_back(Command::cast(false, t));
            }
            if (in.ui.key(kKeyE)) out.push_back(Command::cast(true));
        }
        return false;
    }
    if (in.ui.key(keys_[KeyAction::LastMagic])) out.push_back(Command::select_orb(-2));
    if (!in.ctrl || s.magic().equipped(p->handle) < 0) return false;
    const int32_t under = actor_at(s, in, in.ui.mouse_x, in.ui.mouse_y);
    const bool self = under == p->handle;
    cursor_ = self ? kMouseArea : kMouseRanged;
    if (!in.ui.left_pressed) return false;
    if (self) {
        out.push_back(Command::cast(true));
    } else if (under) {
        out.push_back(Command::cast(false, under));
    } else {
        int bx = 0, by = 0;
        output_to_background(s, in, in.ui.mouse_x, in.ui.mouse_y, bx, by);
        Vec3 hit, o, d;
        camera_ray(s.room().projection, float(bx) + 0.5f, float(by) + 0.5f, o, d);
        if (strike_zone(s.room().zones, o, o + d * 1e5f, &hit) ||  // Zauber auf eine Zielfläche (Glocke)
            ray_to_plane(s.room().projection, float(bx) + 0.5f, float(by) + 0.5f, p->position.y + kChestHeight, hit))
            out.push_back(Command::cast(false, 0, hit));
    }
    return true;
}

}  // namespace silver::game

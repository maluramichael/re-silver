#include "scene/room_scene.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "gfx/rasterizer.h"
#include "gfx/surface.h"

namespace silver {
namespace {

constexpr float kPi = 3.14159265f;
// Nahe Schnittebene der Figuren in Raumeinheiten. Die Kameras stehen über 1.000 Einheiten vor dem Boden
// (gno/boilarea: Auge 1.200 über dem Boden), Figuren kommen der Kamera nie so nah.
constexpr float kNear = 10.0f;
// Der Schatten liegt genau auf dem Boden, also in derselben Tiefe wie der Hintergrund an diesem Pixel. Ohne
// Vorhalt verdeckt der Boden seinen eigenen Schatten (die Lagen liegen meist ab 32 Einheiten auseinander und
// treffen die Geometrie auf rund 48 Einheiten genau, docs/module-room.md). Geprüft wird deshalb 64 Einheiten näher.
constexpr float kShadowBias = 64.0f;

float vdot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

uint32_t room_color(const ColorCube& cube, const uint32_t* palette, uint32_t c, float k) {
    const int r = int(float((c >> 16) & 0xff) * k), g = int(float((c >> 8) & 0xff) * k), b = int(float(c & 0xff) * k);
    return palette[cube.lookup(uint8_t(std::min(255, r)), uint8_t(std::min(255, g)), uint8_t(std::min(255, b)))];
}

}  // namespace

ShadowBlob make_shadow_blob(const IndexedImage& img, int index) {
    // shadow.spr: 256 x 128, 4 x 2 Flecken zu 64 x 64 (belegt an der Datei: Werte 0 und 40 bis 47, Mitte von
    // Fleck i = 47 - i). Stufe = Wert - 39, also 1 am Rand bis 8 in der Mitte von Fleck 0.
    if (img.width != 256 || img.height != 128) throw std::runtime_error("shadow.spr: Bild nicht 256 x 128");
    if (index < 0 || index > 7) throw std::runtime_error("shadow.spr: Fleck außerhalb 0 bis 7");
    ShadowBlob b;
    b.size = 64;
    b.level.resize(64 * 64);
    const int ox = (index % 4) * 64, oy = (index / 4) * 64;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const int v = img.pixels[size_t(oy + y) * 256 + size_t(ox + x)];
            b.level[size_t(y) * 64 + x] = uint8_t(v >= 40 && v <= 47 ? v - 39 : 0);
        }
    return b;
}

RoomScene::RoomScene(const RoomPak& pak, const RoomData& data)
    : pak_(pak), data_(data), width_(pak.background.image.width), height_(pak.background.image.height) {
    proj_ = make_projection(data.camera, width_, height_);
    for (int i = 0; i < 256; ++i) palette_[i] = pak.background.palette.color(uint8_t(i));
}

Mat4 RoomScene::world_to_camera() const {
    // x = -(q . rechts) wegen der Spiegelung in CameraProjection::project, y = q . oben, z = q . Blick.
    const Vec3 r = proj_.right, u = proj_.up, f = proj_.forward, e = proj_.eye;
    Mat4 m;
    m.m[0] = -r.x, m.m[1] = -r.y, m.m[2] = -r.z, m.m[3] = vdot(r, e);
    m.m[4] = u.x, m.m[5] = u.y, m.m[6] = u.z, m.m[7] = -vdot(u, e);
    m.m[8] = f.x, m.m[9] = f.y, m.m[10] = f.z, m.m[11] = -vdot(f, e);
    return m;
}

Mat4 RoomScene::actor_to_world(Vec3 position, float yaw_deg) {
    return Mat4::translation(position) * Mat4::rotation_y(yaw_deg * kPi / 180.0f) * Mat4::scale({-1, 1, 1});
}

bool RoomScene::project(Vec3 world, float& px, float& py, float& depth) const {
    return proj_.project(world, px, py, depth, kNear);
}

bool RoomScene::visible(int px, int py, float depth) const {
    // Vor allen Lagen der Kachel: sichtbar. RoomOcclusion::hides nähme hier die nächste Lage, und deren freie Pixel
    // (Hintergrund näher als diese Lage) verdeckten die Figur, obwohl der Hintergrund dort auch zwischen Figur und
    // Lage liegen kann. Auf offenem Boden decken die Lagen einer Kachel nur die Tiefen des Bodens in dieser Kachel
    // ab; Kopf und Rumpf einer Figur, die eine Kachelzeile tiefer steht, liegen davor und wurden in waagrechten
    // Streifen abgeschnitten (palace/s_throne, docs/module-szene.md). Sonst gilt die Regel aus hides().
    const OcclusionTile* t = data_.occlusion.tile_at(px, py);
    if (!t || t->layers.empty()) return true;
    const int32_t d = int32_t(std::lround(double(depth) * 65536.0));
    if (int32_t(uint32_t(t->layers.back().depth_fixed) - uint32_t(d)) > 0) return true;
    return !data_.occlusion.hides(px, py, depth);
}

bool RoomScene::default_position(Vec3& out) const {
    const RoomGeometry& g = data_.geometry;
    float best = -1;
    for (const RoomFace& f : g.faces) {
        if (!f.is_floor() || f.vertex_count < 3) continue;
        Vec3 c;
        const float a = floor_area(g, f, &c);
        if (a <= best) continue;
        float px, py, d;
        if (!project(c, px, py, d) || px < 32 || px >= width_ - 32 || py < 32 || py >= height_) continue;
        // Fußpunkt und Kopfhöhe (231 Einheiten wie David) dürfen nicht hinter dem Hintergrund liegen.
        float hx, hy, hd;
        if (!project(c + Vec3{0, 231, 0}, hx, hy, hd) || hy < 0) continue;
        if (!visible(int(px), int(py) - 2, d - kShadowBias) || !visible(int(hx), int(hy) + 2, hd)) continue;
        best = a;
        out = c;
    }
    return best >= 0 || largest_floor_center(g, out);
}

void RoomScene::draw_shadow(Surface& s, int scroll_x, int scroll_y, const SceneActor& a, float strength,
                            SceneStats& st) const {
    if (shadow_.size <= 0 || !a.model) return;
    float diameter = a.shadow_diameter;
    if (diameter <= 0) {
        Vec3 lo, hi;
        model_bounds(*a.model, a.pose, lo, hi);
        diameter = std::max(hi.x - lo.x, 1.0f);
    }
    const float half = diameter * 0.5f;
    const float floor_y = a.position.y + 0.5f;
    // Ausschnitt des Flecks im Bild: Hülle der vier projizierten Ecken.
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (int k = 0; k < 4; ++k) {
        const Vec3 c{a.position.x + (k & 1 ? half : -half), floor_y, a.position.z + (k & 2 ? half : -half)};
        float px, py, d;
        if (!project(c, px, py, d)) return;
        x0 = std::min(x0, px), x1 = std::max(x1, px), y0 = std::min(y0, py), y1 = std::max(y1, py);
    }
    const int ix0 = std::max(0, int(std::floor(x0)) - scroll_x), ix1 = std::min(s.width() - 1, int(std::ceil(x1)) - scroll_x);
    const int iy0 = std::max(0, int(std::floor(y0)) - scroll_y), iy1 = std::min(s.height() - 1, int(std::ceil(y1)) - scroll_y);
    const float f = proj_.focal_px;
    uint32_t* px = s.pixels();
    for (int y = iy0; y <= iy1; ++y)
        for (int x = ix0; x <= ix1; ++x) {
            // Sehstrahl durch die Pixelmitte (Umkehrung von CameraProjection::project), Schnitt mit der Bodenebene.
            const float bx = float(x + scroll_x) + 0.5f, by = float(y + scroll_y) + 0.5f;
            const float a_r = -(bx - proj_.cx) / f, a_u = -(by - proj_.cy) / f;
            const Vec3 dir = proj_.forward + proj_.right * a_r + proj_.up * a_u;
            if (std::fabs(dir.y) < 1e-6f) continue;
            const float t = (floor_y - proj_.eye.y) / dir.y;  // = Kameratiefe, da dir . Blick = 1
            if (t <= kNear) continue;
            const Vec3 hit = proj_.eye + dir * t;
            const int u = int(std::floor((hit.x - a.position.x) / diameter * float(shadow_.size) + shadow_.size * 0.5f));
            const int v = int(std::floor((hit.z - a.position.z) / diameter * float(shadow_.size) + shadow_.size * 0.5f));
            if (u < 0 || v < 0 || u >= shadow_.size || v >= shadow_.size) continue;
            const int level = shadow_.level[size_t(v) * shadow_.size + u];
            if (!level) continue;
            if (!visible(x + scroll_x, y + scroll_y, t - kShadowBias)) continue;
            uint32_t& p = px[size_t(y) * s.width() + x];
            p = room_color(data_.colors, palette_, p, 1.0f - strength * float(level) / 8.0f);
            ++st.shadow_pixels;
        }
}

SceneStats RoomScene::draw(Surface& s, int scroll_x, int scroll_y, const std::vector<SceneActor>& actors,
                           const SceneOptions& opt) const {
    SceneStats st;
    s.clear(0);
    s.blit(pak_.background.image, pak_.background.palette, -scroll_x, -scroll_y);
    if (actors.empty()) return st;

    if (opt.shadows)
        for (const SceneActor& a : actors)
            if (a.shadow) draw_shadow(s, scroll_x, scroll_y, a, opt.shadow_strength, st);

    // Alle Figuren in ein eigenes Bild mit gemeinsamem Z-Puffer (Figuren verdecken sich untereinander richtig),
    // danach Pixel für Pixel gegen die Lagen des Hintergrunds übertragen.
    Surface fig(s.width(), s.height());
    Rasterizer r(fig);
    r.set_projection(proj_.focal_px, proj_.cx - float(scroll_x), proj_.cy - float(scroll_y), kNear);
    const Mat4 w2c = world_to_camera();
    for (const SceneActor& a : actors) {
        if (!a.model) continue;
        const Mat4 a2c = w2c * actor_to_world(a.position, a.yaw_deg);
        st.polygons += draw_model(r, *a.model, a.pose, a2c, palette_).polygons;
        for (const SceneAttachment& at : a.attachments) {
            if (!at.model || at.node < 0 || size_t(at.node) >= a.pose.size()) continue;
            const Pose rest = model_rest_pose(*at.model);
            st.polygons += draw_model(r, *at.model, rest, a2c * a.pose[size_t(at.node)] * at.offset, palette_).polygons;
        }
    }

    const std::vector<float>& depth = r.depth();
    const uint32_t* src = fig.pixels();
    uint32_t* dst = s.pixels();
    for (int y = 0; y < s.height(); ++y)
        for (int x = 0; x < s.width(); ++x) {
            const size_t i = size_t(y) * s.width() + x;
            if (depth[i] <= 0) continue;
            ++st.figure_pixels;
            if (opt.occlusion && !visible(x + scroll_x, y + scroll_y, 1.0f / depth[i])) {
                ++st.hidden_pixels;
                continue;
            }
            dst[i] = src[i];
        }
    return st;
}

// ---------------------------------------------------------------------------------------------------------
float floor_area(const RoomGeometry& g, const RoomFace& f, Vec3* centroid) {
    double a = 0, cx = 0, cz = 0, sy = 0;
    const uint32_t n = f.vertex_count;
    for (uint32_t k = 0; k < n; ++k) {
        const Vec3& p = g.vertices[g.indices[f.first_index + k]];
        const Vec3& q = g.vertices[g.indices[f.first_index + (k + 1) % n]];
        const double c = double(p.x) * q.z - double(q.x) * p.z;
        a += c;
        cx += (double(p.x) + q.x) * c;
        cz += (double(p.z) + q.z) * c;
        sy += p.y;
    }
    a *= 0.5;
    if (centroid && n > 0) {
        if (std::fabs(a) > 1e-6) *centroid = {float(cx / (6 * a)), float(sy / n), float(cz / (6 * a))};
        else *centroid = g.vertices[g.indices[f.first_index]];
    }
    return float(std::fabs(a));
}

bool largest_floor_center(const RoomGeometry& g, Vec3& out) {
    float best = -1;
    for (const RoomFace& f : g.faces) {
        if (!f.is_floor() || f.vertex_count < 3) continue;
        Vec3 c;
        const float a = floor_area(g, f, &c);
        if (a > best) best = a, out = c;
    }
    return best >= 0;
}

bool floor_height_at(const RoomGeometry& g, float x, float z, float y_hint, float& y) {
    bool found = false;
    for (const RoomFace& f : g.faces) {
        if (!f.is_floor() || f.vertex_count < 3) continue;
        if (x < f.min[0] - 1 || x > f.max[0] + 1 || z < f.min[2] - 1 || z > f.max[2] + 1) continue;
        // Punkt im Polygon (xz), Strahl nach +x; dabei die Höhe der Ebene am Punkt aus drei Ecken.
        bool inside = false;
        const uint32_t n = f.vertex_count;
        for (uint32_t k = 0, j = n - 1; k < n; j = k++) {
            const Vec3& a = g.vertices[g.indices[f.first_index + k]];
            const Vec3& b = g.vertices[g.indices[f.first_index + j]];
            if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) inside = !inside;
        }
        if (!inside) continue;
        const Vec3& p0 = g.vertices[g.indices[f.first_index]];
        const Vec3& p1 = g.vertices[g.indices[f.first_index + 1]];
        const Vec3& p2 = g.vertices[g.indices[f.first_index + 2]];
        const Vec3 e1 = p1 - p0, e2 = p2 - p0;
        const Vec3 nrm{e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x};
        float h = p0.y;
        if (std::fabs(nrm.y) > 1e-6f) h = p0.y - (nrm.x * (x - p0.x) + nrm.z * (z - p0.z)) / nrm.y;
        if (!found || std::fabs(h - y_hint) < std::fabs(y - y_hint)) y = h;
        found = true;
    }
    return found;
}

}  // namespace silver

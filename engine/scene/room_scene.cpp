#include "scene/room_scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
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
// Lücken zwischen Verdeckungslagen: die Geometrie trifft die Tiefen aus Abschnitt 3 auf rund 48 Einheiten genau
// (docs/module-room.md). Liegt die Geometrie höchstens so weit vor der Figur, gilt die Figur als vorne: Füße auf dem
// Boden sollen nicht im eigenen Boden versinken (eigene Wahl).
constexpr float kGapTolerance = 48.0f;

float vdot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

uint32_t room_color(const ColorCube& cube, const uint32_t* palette, uint32_t c, float k) {
    const int r = int(float((c >> 16) & 0xff) * k), g = int(float((c >> 8) & 0xff) * k), b = int(float(c & 0xff) * k);
    return palette[cube.lookup(uint8_t(std::min(255, r)), uint8_t(std::min(255, g)), uint8_t(std::min(255, b)))];
}

// Mischt zwei Farben 0x00RRGGBB, w von 0 (a) bis 256 (b).
uint32_t mix_color(uint32_t a, uint32_t b, uint32_t w) {
    const uint32_t rb = ((a & 0xff00ff) * (256 - w) + (b & 0xff00ff) * w) >> 8;
    const uint32_t g = ((a & 0x00ff00) * (256 - w) + (b & 0x00ff00) * w) >> 8;
    return (rb & 0xff00ff) | (g & 0x00ff00);
}

// Hintergrundpixel unter dem Ausgabepixel (ohne Scroll).
int unzoomed(int out, float zoom) {
    return int(std::floor((float(out) + 0.5f) / zoom));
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
    // Tiefenpuffer der Bodenflächen (Abschnitt 4) mit der Raumkamera, einmal je Raum. Dient nur als Schiedsrichter in
    // Lücken der Verdeckungslagen (visible). Nur Böden: die übrigen Flächen sind teils unsichtbare Körper (davhouse:
    // vor der Haustür eine Fläche in Tiefe 4.548, weit vor dem Boden bei 8.800). Flächen als Fächer, wie draw_model.
    const RoomGeometry& g = data.geometry;
    if (width_ > 0 && height_ > 0 && !g.faces.empty()) {
        Surface tmp(width_, height_);
        Rasterizer r(tmp);
        r.set_projection(proj_.focal_px, proj_.cx, proj_.cy, kNear);
        const Mat4 w2c = world_to_camera();
        std::vector<RasterVertex> poly;
        for (const RoomFace& f : g.faces) {
            if (!f.is_floor()) continue;
            poly.clear();
            for (uint32_t k = 0; k < f.vertex_count && f.first_index + k < g.indices.size(); ++k) {
                const uint16_t vi = g.indices[f.first_index + k];
                if (vi >= g.vertices.size()) break;
                const Vec3 c = w2c.transform(g.vertices[vi]);
                RasterVertex v;
                v.x = c.x, v.y = c.y, v.z = c.z;
                poly.push_back(v);
            }
            if (poly.size() >= 3 && poly.size() == f.vertex_count) r.draw_flat(poly.data(), int(poly.size()), 0);
        }
        geom_depth_ = r.depth();
    }
}

float RoomScene::geometry_depth(int px, int py) const {
    if (geom_depth_.empty() || px < 0 || py < 0 || px >= width_ || py >= height_) return 0;
    const float inv = geom_depth_[size_t(py) * width_ + px];
    return inv > 0 ? 1.0f / inv : 0;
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
    if (!data_.occlusion.hides(px, py, depth)) return true;
    // Lücke (#3363, verdante/davhouse vor der Haustür): Lagen fern nach nah, gewählt war die nächste Lage hinter der
    // Figur ("Hintergrund näher"). Sagt die Lage davor "Hintergrund ferner", liegt der Hintergrund irgendwo dazwischen,
    // und die Lagen allein sagen nicht, ob vor oder hinter der Figur. In davhouse liegen dort 959 Einheiten ohne Lage
    // (8942 bis 7983), David steht bei 8821 auf den Platten. Dann entscheidet die Raumgeometrie an diesem Pixel; ohne
    // Geometrie bleibt es verdeckt (alte Regel).
    size_t use = 0;
    for (size_t i = 0; i < t->layers.size(); ++i)
        if (int32_t(uint32_t(t->layers[i].depth_fixed) - uint32_t(d)) >= 0) use = i;
    if (use + 1 >= t->layers.size() || !t->layers[use + 1].behind(px - t->x, py - t->y)) return false;
    // Nur wenn der Boden an diesem Pixel selbst in die Lücke fällt, ist er dort der Hintergrund (sonst steht etwas
    // anderes davor, das die Böden nicht kennen). Dann ist die Figur vorne, solange der Boden nicht vor ihr liegt.
    const float g = geometry_depth(px, py);
    const float lo = t->layers[use + 1].depth(), hi = t->layers[use].depth();
    if (g <= 0 || g < lo - kGapTolerance || g > hi + kGapTolerance) return false;
    return g >= depth - kGapTolerance;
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

// Hintergrund ab (scroll_x, scroll_y) um zoom vergrößert auf ganz s, bilinear aus den vier nächsten Pixeln.
void RoomScene::blit_zoomed(Surface& s, int scroll_x, int scroll_y, float zoom) const {
    struct Tap {
        int a, b;
        uint32_t w;
    };
    auto tap = [zoom](int out, int scroll, int size) {
        const float at = std::max(0.0f, (float(out) + 0.5f) / zoom - 0.5f + float(scroll));
        const int a = std::min(int(at), size - 1);
        return Tap{a, std::min(a + 1, size - 1), uint32_t((at - float(int(at))) * 256.0f)};
    };
    const IndexedImage& img = pak_.background.image;
    const size_t pixels = size_t(s.width()) * s.height();
    const bool fresh = zoomed_.scroll_x != scroll_x || zoomed_.scroll_y != scroll_y || zoomed_.zoom != zoom ||
                       zoomed_.out.size() != pixels || zoomed_.source.size() != img.pixels.size();
    if (fresh) {
        zoomed_.scroll_x = scroll_x, zoomed_.scroll_y = scroll_y, zoomed_.zoom = zoom;
        zoomed_.out.resize(pixels);
        zoomed_.source = img.pixels;
    }
    std::vector<char> changed(size_t(img.height), fresh ? 1 : 0);
    if (!fresh)
        for (int y = 0; y < img.height; ++y) {
            const size_t at = size_t(y) * img.width;
            if (std::memcmp(&img.pixels[at], &zoomed_.source[at], size_t(img.width)) == 0) continue;
            std::memcpy(&zoomed_.source[at], &img.pixels[at], size_t(img.width));
            changed[size_t(y)] = 1;
        }
    std::vector<Tap> columns;
    columns.reserve(size_t(s.width()));
    for (int x = 0; x < s.width(); ++x) columns.push_back(tap(x, scroll_x, img.width));
    for (int y = 0; y < s.height(); ++y) {
        const Tap row = tap(y, scroll_y, img.height);
        if (!changed[size_t(row.a)] && !changed[size_t(row.b)]) continue;
        const uint8_t* top = &img.pixels[size_t(row.a) * img.width];
        const uint8_t* bottom = &img.pixels[size_t(row.b) * img.width];
        uint32_t* dst = zoomed_.out.data() + size_t(y) * s.width();
        for (int x = 0; x < s.width(); ++x) {
            const Tap& c = columns[size_t(x)];
            dst[x] = mix_color(mix_color(palette_[top[c.a]], palette_[top[c.b]], c.w),
                               mix_color(palette_[bottom[c.a]], palette_[bottom[c.b]], c.w), row.w);
        }
    }
    std::memcpy(s.pixels(), zoomed_.out.data(), pixels * sizeof(uint32_t));
}

bool RoomScene::ground_box(const GroundView& v, const Vec3& center, float half, GroundBox& out) const {
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (int k = 0; k < 4; ++k) {
        const Vec3 c{center.x + (k & 1 ? half : -half), center.y, center.z + (k & 2 ? half : -half)};
        float px, py, d;
        if (!project(c, px, py, d)) return false;
        x0 = std::min(x0, px), x1 = std::max(x1, px), y0 = std::min(y0, py), y1 = std::max(y1, py);
    }
    out.x0 = std::max(0, int(std::floor((x0 - float(v.scroll_x)) * v.zoom)));
    out.x1 = std::min(v.width - 1, int(std::ceil((x1 - float(v.scroll_x)) * v.zoom)));
    out.y0 = std::max(0, int(std::floor((y0 - float(v.scroll_y)) * v.zoom)));
    out.y1 = std::min(v.height - 1, int(std::ceil((y1 - float(v.scroll_y)) * v.zoom)));
    return true;
}

RoomScene::GroundHit RoomScene::ground_hit(const GroundView& v, int x, int y, float floor_y) const {
    // Sehstrahl durch die Pixelmitte (Umkehrung von CameraProjection::project), Schnitt mit der Bodenebene.
    const float f = proj_.focal_px;
    const float bx = (float(x) + 0.5f) / v.zoom + float(v.scroll_x),
                by = (float(y) + 0.5f) / v.zoom + float(v.scroll_y);
    const float a_r = -(bx - proj_.cx) / f, a_u = -(by - proj_.cy) / f;
    const Vec3 dir = proj_.forward + proj_.right * a_r + proj_.up * a_u;
    GroundHit h;
    if (std::fabs(dir.y) < 1e-6f) return h;
    h.depth = (floor_y - proj_.eye.y) / dir.y;  // = Kameratiefe, da dir . Blick = 1
    if (h.depth <= kNear) return h;
    h.point = proj_.eye + dir * h.depth;
    h.ok = true;
    return h;
}

// Breite der Figur (x-Ausdehnung der Hülle) für Schatten und Ring, wenn die Szene keinen Durchmesser vorgibt.
static float ground_diameter(const SceneActor& a) {
    if (a.shadow_diameter > 0) return a.shadow_diameter;
    Vec3 lo, hi;
    model_bounds(*a.model, a.pose, lo, hi);
    return std::max(hi.x - lo.x, 1.0f);
}

void RoomScene::draw_shadow(Surface& s, const GroundView& v, const SceneActor& a, float strength,
                            SceneStats& st) const {
    if (shadow_.size <= 0 || !a.model) return;
    const float diameter = ground_diameter(a);
    const float floor_y = a.position.y + 0.5f;
    GroundBox box;
    if (!ground_box(v, {a.position.x, floor_y, a.position.z}, diameter * 0.5f, box)) return;
    uint32_t* px = s.pixels();
    for (int y = box.y0; y <= box.y1; ++y)
        for (int x = box.x0; x <= box.x1; ++x) {
            const GroundHit h = ground_hit(v, x, y, floor_y);
            if (!h.ok) continue;
            const int u =
                int(std::floor((h.point.x - a.position.x) / diameter * float(shadow_.size) + shadow_.size * 0.5f));
            const int w =
                int(std::floor((h.point.z - a.position.z) / diameter * float(shadow_.size) + shadow_.size * 0.5f));
            if (u < 0 || w < 0 || u >= shadow_.size || w >= shadow_.size) continue;
            const int level = shadow_.level[size_t(w) * shadow_.size + u];
            if (!level) continue;
            if (!visible(unzoomed(x, v.zoom) + v.scroll_x, unzoomed(y, v.zoom) + v.scroll_y, h.depth - kShadowBias))
                continue;
            uint32_t& p = px[size_t(y) * s.width() + x];
            p = room_color(data_.colors, palette_, p, 1.0f - strength * float(level) / 8.0f);
            ++st.shadow_pixels;
        }
}

// Dünner Ring auf dem Boden um den Fußpunkt (Auswahlring der Gruppe). Gleiche Abbildung auf die Bodenebene und gleiche
// Verdeckung wie beim Schatten; die Kanten sind über einen halben Pixel weich.
void RoomScene::draw_ring(Surface& s, const GroundView& v, const Ring& ring) const {
    const Vec3& center = ring.center;
    const float radius = ring.radius;
    const float floor_y = center.y + 0.5f;
    GroundBox box;
    if (!ground_box(v, {center.x, floor_y, center.z}, radius, box)) return;
    const float half_width = 0.045f;  // Hälfte der Ringdicke in Radien
    uint32_t* px = s.pixels();
    for (int y = box.y0; y <= box.y1; ++y)
        for (int x = box.x0; x <= box.x1; ++x) {
            const GroundHit h = ground_hit(v, x, y, floor_y);
            if (!h.ok) continue;
            const float dx = (h.point.x - center.x) / radius, dz = (h.point.z - center.z) / radius;
            const float r = std::sqrt(dx * dx + dz * dz);
            float edge = half_width - std::fabs(r - (1.0f - half_width));
            edge = std::max(edge, ring.dot - r);
            const float alpha = std::min(1.0f, std::max(0.0f, edge / 0.02f));
            if (alpha <= 0.0f ||
                !visible(unzoomed(x, v.zoom) + v.scroll_x, unzoomed(y, v.zoom) + v.scroll_y, h.depth - kShadowBias))
                continue;
            uint32_t& p = px[size_t(y) * s.width() + x];
            uint32_t out = p & 0xff000000u;
            for (int shift = 0; shift <= 16; shift += 8) {
                const float under = float((p >> shift) & 0xff), over = float((ring.color >> shift) & 0xff);
                out |= uint32_t(under + (over - under) * alpha) << shift;
            }
            p = out;
        }
}

SceneStats RoomScene::draw(Surface& s, int scroll_x, int scroll_y, const std::vector<SceneActor>& actors,
                           const SceneOptions& opt, float zoom) const {
    SceneStats st;
    if (zoom == 1.0f) {
        s.clear(0);
        s.blit(pak_.background.image, pak_.background.palette, -scroll_x, -scroll_y);
    } else
        blit_zoomed(s, scroll_x, scroll_y, zoom);
    const GroundView ground{scroll_x, scroll_y, s.width(), s.height(), zoom};
    if (opt.target_diameter > 0) draw_ring(s, ground, {opt.target, opt.target_diameter * 0.5f, 0x4070f0, 0.2f});
    if (actors.empty()) return st;

    if (opt.shadows)
        for (const SceneActor& a : actors)
            if (a.shadow) draw_shadow(s, ground, a, opt.shadow_strength, st);
    for (const SceneActor& a : actors)
        if (a.ring_color && a.model) draw_ring(s, ground, {a.position, ground_diameter(a) * 0.6f, a.ring_color});

    // Alle Figuren in ein eigenes Bild mit gemeinsamem Z-Puffer (Figuren verdecken sich untereinander richtig),
    // danach Pixel für Pixel gegen die Lagen des Hintergrunds übertragen.
    Surface fig(s.width(), s.height());
    Rasterizer r(fig);
    r.set_projection(proj_.focal_px * zoom, (proj_.cx - float(scroll_x)) * zoom, (proj_.cy - float(scroll_y)) * zoom,
                     kNear);
    st.polygons += draw_figures(r, actors, Layer::Solid);

    const std::vector<float>& depth = r.depth();
    const uint32_t* src = fig.pixels();
    uint32_t* dst = s.pixels();
    // Nur das Rechteck der Figuren: in 4K kostet der Gang über das ganze Bild Millisekunden (docs/module-anzeige.md).
    const RasterBounds solid = r.bounds();
    for (int y = solid.y0; y < solid.y1; ++y)
        for (int x = solid.x0; x < solid.x1; ++x) {
            const size_t i = size_t(y) * s.width() + x;
            if (depth[i] <= 0) continue;
            ++st.figure_pixels;
            if (opt.occlusion &&
                !visible(unzoomed(x, zoom) + scroll_x, unzoomed(y, zoom) + scroll_y, 1.0f / depth[i])) {
                ++st.hidden_pixels;
                continue;
            }
            dst[i] = src[i];
        }
    if (std::none_of(actors.begin(), actors.end(), [](const SceneActor& a) { return a.translucent; })) return st;

    // On top the translucent ones, each pixel half and half, behind the solid figures where those are nearer.
    Surface glass(s.width(), s.height());
    Rasterizer g(glass);
    g.set_projection(proj_.focal_px * zoom, (proj_.cx - float(scroll_x)) * zoom, (proj_.cy - float(scroll_y)) * zoom,
                     kNear);
    st.polygons += draw_figures(g, actors, Layer::Translucent);
    const RasterBounds clear = g.bounds();
    for (int y = clear.y0; y < clear.y1; ++y)
        for (int x = clear.x0; x < clear.x1; ++x) {
            const size_t i = size_t(y) * s.width() + x;
            const float z = g.depth()[i];
            if (z <= 0 || z < depth[i]) continue;
            ++st.figure_pixels;
            if (opt.occlusion && !visible(unzoomed(x, zoom) + scroll_x, unzoomed(y, zoom) + scroll_y, 1.0f / z)) {
                ++st.hidden_pixels;
                continue;
            }
            dst[i] = ((dst[i] >> 1) & 0x7f7f7fu) + ((glass.pixels()[i] >> 1) & 0x7f7f7fu);
        }
    return st;
}

size_t RoomScene::draw_figures(Rasterizer& r, const std::vector<SceneActor>& actors, Layer layer) const {
    size_t polygons = 0;
    const Mat4 w2c = world_to_camera();
    for (const SceneActor& a : actors) {
        if (!a.model || a.translucent != (layer == Layer::Translucent)) continue;
        const Mat4 a2c = w2c * actor_to_world(a.position, a.yaw_deg);
        polygons += draw_model(r, *a.model, a.pose, a2c, palette_).polygons;
        for (const SceneAttachment& at : a.attachments) {
            if (!at.model || at.node < 0 || size_t(at.node) >= a.pose.size()) continue;
            const Pose rest = model_rest_pose(*at.model);
            polygons += draw_model(r, *at.model, rest, a2c * a.pose[size_t(at.node)] * at.offset, palette_).polygons;
        }
    }
    return polygons;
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
        if (std::fabs(a) > 1e-6)
            *centroid = {float(cx / (6 * a)), float(sy / n), float(cz / (6 * a))};
        else
            *centroid = g.vertices[g.indices[f.first_index]];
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

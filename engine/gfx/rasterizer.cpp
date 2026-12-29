#include "gfx/rasterizer.h"

#include <algorithm>
#include <cmath>

#include "gfx/surface.h"

namespace silver {
namespace {

// Ecke nach der Projektion: Bildkoordinaten, 1/z und die durch z geteilten Texturkoordinaten.
struct Projected {
    float x, y, iz, uz, vz;
};

// Kante a -> b, ausgewertet am Punkt (px, py). Bei positiver Dreiecksfläche liegt das Innere auf der Seite >= 0.
inline float edge(const Projected& a, const Projected& b, float px, float py) {
    return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x);
}

// Füllregel "oben links" (bei y nach unten und positiver Fläche): waagrechte Oberkante oder linke Kante.
// Punkte genau auf einer solchen Kante gehören zum Dreieck, auf den anderen nicht. So bekommen Nachbardreiecke
// mit gemeinsamer Kante jeden Bildpunkt genau einmal.
inline bool top_left(const Projected& a, const Projected& b) {
    float dy = b.y - a.y, dx = b.x - a.x;
    return (dy == 0 && dx > 0) || dy < 0;
}

void grow(RasterBounds& all, const RasterBounds& add) {
    if (all.x1 == 0)
        all = add;
    else
        all = {std::min(all.x0, add.x0), std::min(all.y0, add.y0), std::max(all.x1, add.x1), std::max(all.y1, add.y1)};
}

}  // namespace

Rasterizer::Rasterizer(Surface& target)
    : target_(target), depth_(size_t(target.width()) * size_t(target.height()), 0.0f) {
    cx_ = target.width() * 0.5f;
    cy_ = target.height() * 0.5f;
}

void Rasterizer::set_projection(float focal, float center_x, float center_y, float near_z) {
    focal_ = focal;
    cx_ = center_x;
    cy_ = center_y;
    near_ = near_z > 0 ? near_z : 0.01f;
}

void Rasterizer::clear_depth() {
    std::fill(depth_.begin(), depth_.end(), 0.0f);
    bounds_ = {};
}

void Rasterizer::draw_textured(const RasterVertex* v, int n, const RasterTexture& tex) {
    if (tex.width <= 0 || tex.height <= 0 || !tex.pixels || !tex.palette) return;
    polygon(v, n, &tex, 0);
}

void Rasterizer::draw_flat(const RasterVertex* v, int n, uint32_t color) {
    polygon(v, n, nullptr, color);
}

void Rasterizer::polygon(const RasterVertex* v, int n, const RasterTexture* tex, uint32_t color) {
    if (n < 3) return;
    // Schnitt an der nahen Ebene z = near_ (Sutherland-Hodgman). Ein konvexes Polygon bleibt konvex.
    std::vector<RasterVertex> clipped;
    clipped.reserve(size_t(n) + 2);
    for (int i = 0; i < n; ++i) {
        const RasterVertex& a = v[i];
        const RasterVertex& b = v[(i + 1) % n];
        bool a_in = a.z >= near_, b_in = b.z >= near_;
        if (a_in) clipped.push_back(a);
        if (a_in != b_in) {
            float t = (near_ - a.z) / (b.z - a.z);
            RasterVertex c;
            c.x = a.x + (b.x - a.x) * t;
            c.y = a.y + (b.y - a.y) * t;
            c.z = near_;
            c.u = a.u + (b.u - a.u) * t;
            c.v = a.v + (b.v - a.v) * t;
            clipped.push_back(c);
        }
    }
    for (size_t i = 1; i + 1 < clipped.size(); ++i) triangle(clipped[0], clipped[i], clipped[i + 1], tex, color);
}

void Rasterizer::triangle(const RasterVertex& va, const RasterVertex& vb, const RasterVertex& vc,
                          const RasterTexture* tex, uint32_t color) {
    auto project = [&](const RasterVertex& v) {
        float iz = 1.0f / v.z;
        return Projected{cx_ + focal_ * v.x * iz, cy_ - focal_ * v.y * iz, iz, v.u * iz, v.v * iz};
    };
    Projected a = project(va), b = project(vb), c = project(vc);
    float area = edge(a, b, c.x, c.y);
    if (!(std::fabs(area) > 1e-6f)) return;  // auch NaN
    if (area < 0) {
        std::swap(b, c);
        area = -area;
    }

    const int w = target_.width(), h = target_.height();
    int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
    int x1 = std::min(w - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
    int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
    int y1 = std::min(h - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
    if (x0 > x1 || y0 > y1) return;
    grow(bounds_, {x0, y0, x1 + 1, y1 + 1});

    const bool tl0 = top_left(b, c), tl1 = top_left(c, a), tl2 = top_left(a, b);
    const float inv_area = 1.0f / area;
    // Änderung der Kantenwerte je Bildpunkt nach rechts.
    const float d0 = -(c.y - b.y), d1 = -(a.y - c.y), d2 = -(b.y - a.y);
    uint32_t* pixels = target_.pixels();

    for (int y = y0; y <= y1; ++y) {
        const float py = y + 0.5f, px = x0 + 0.5f;
        float w0 = edge(b, c, px, py), w1 = edge(c, a, px, py), w2 = edge(a, b, px, py);
        for (int x = x0; x <= x1; ++x, w0 += d0, w1 += d1, w2 += d2) {
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            if ((w0 == 0 && !tl0) || (w1 == 0 && !tl1) || (w2 == 0 && !tl2)) continue;
            const float l0 = w0 * inv_area, l1 = w1 * inv_area, l2 = w2 * inv_area;
            const float iz = l0 * a.iz + l1 * b.iz + l2 * c.iz;
            const size_t idx = size_t(y) * size_t(w) + size_t(x);
            if (iz <= depth_[idx]) continue;
            uint32_t out = color;
            if (tex) {
                const float z = 1.0f / iz;
                int u = int(std::floor((l0 * a.uz + l1 * b.uz + l2 * c.uz) * z));
                int v = int(std::floor((l0 * a.vz + l1 * b.vz + l2 * c.vz) * z));
                u = std::min(std::max(u, 0), tex->width - 1);
                v = std::min(std::max(v, 0), tex->height - 1);
                out = tex->palette[tex->pixels[size_t(v) * size_t(tex->width) + size_t(u)]];
            }
            depth_[idx] = iz;
            pixels[idx] = out;
            ++written_;
        }
    }
}

}  // namespace silver

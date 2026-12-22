#include "ui/sprite_set.h"

#include <algorithm>
#include <stdexcept>

#include "gfx/surface.h"

namespace silver::ui {

SpriteSet::SpriteSet(std::vector<uint8_t> file, std::string name)
    : name_(std::move(name)), file_(std::make_shared<std::vector<uint8_t>>(std::move(file))) {
    sheet_ = parse_sprite_sheet({file_->data(), file_->size()});
    cache_ = std::make_shared<std::vector<std::unique_ptr<SpriteImage>>>(sheet_.frames.size());
}

bool SpriteSet::placeholder(int frame) const {
    if (!valid(frame)) return true;
    const SpriteFrame& f = sheet_.frames[size_t(frame)];
    return f.width <= 1 && f.height <= 1;
}

const SpriteImage& SpriteSet::image(int frame) const {
    if (!valid(frame)) throw std::out_of_range("SpriteSet " + name_ + ": Bild " + std::to_string(frame) + " fehlt");
    std::unique_ptr<SpriteImage>& c = (*cache_)[size_t(frame)];
    if (!c) c.reset(new SpriteImage(decode_sprite(sheet_, size_t(frame))));
    return *c;
}

Rect SpriteSet::bounds(int frame, int x, int y) const {
    if (!valid(frame)) return {x, y, 0, 0};
    const SpriteFrame& f = sheet_.frames[size_t(frame)];
    return {x + f.left, y + f.top, f.width, f.height};
}

void SpriteSet::draw(Surface& s, const Palette& pal, int frame, int x, int y) const {
    if (!valid(frame)) return;
    const SpriteFrame& f = sheet_.frames[size_t(frame)];
    draw_at_corner(s, pal, frame, x + f.left, y + f.top);
}

template <class Index>
void SpriteSet::draw_mapped(Surface& s, const Palette& pal, int frame, int x, int y, Index index) const {
    if (!valid(frame)) return;
    const SpriteImage& img = image(frame);
    const Rect r = bounds(frame, x, y);
    for (int yy = std::max(0, -r.y); yy < img.image.height && r.y + yy < s.height(); ++yy)
        for (int xx = std::max(0, -r.x); xx < img.image.width && r.x + xx < s.width(); ++xx) {
            const size_t i = size_t(yy) * img.image.width + xx;
            if (!img.opaque[i]) continue;
            s.pixels()[size_t(r.y + yy) * s.width() + (r.x + xx)] =
                pal.color(uint8_t(index(int(img.image.pixels[i]), r.x + xx, yy)));
        }
}

void SpriteSet::draw_shifted(Surface& s, const Palette& pal, int frame, int x, int y, int shift) const {
    draw_mapped(s, pal, frame, x, y, [shift](int c, int, int) { return std::clamp(c + shift, 0, 255); });
}

void SpriteSet::draw_dithered(Surface& s, const Palette& pal, int frame, int x, int y) const {
    if (!valid(frame)) return;
    const int height = image(frame).image.height;
    draw_mapped(s, pal, frame, x, y, [height](int c, int sx, int row) { return ((sx ^ (height - row)) & 1) ? 0 : c; });
}

void SpriteSet::draw_at_corner(Surface& s, const Palette& pal, int frame, int x, int y) const {
    if (!valid(frame)) return;
    const SpriteImage& img = image(frame);
    s.blit(img.image, pal, x, y, img.opaque.data());
}

void SpriteSet::draw_clipped(Surface& s, const Palette& pal, int frame, int x, int y, int w) const {
    if (!valid(frame) || w <= 0) return;
    const SpriteImage& img = image(frame);
    const SpriteFrame& f = sheet_.frames[size_t(frame)];
    const int x0 = x + f.left, y0 = y + f.top;
    const int cw = std::min(w, img.image.width);
    for (int yy = 0; yy < img.image.height; ++yy) {
        const int sy = y0 + yy;
        if (sy < 0 || sy >= s.height()) continue;
        for (int xx = 0; xx < cw; ++xx) {
            const int sx = x0 + xx;
            if (sx < 0 || sx >= s.width()) continue;
            const size_t i = size_t(yy) * img.image.width + xx;
            if (img.opaque[i]) s.pixels()[size_t(sy) * s.width() + sx] = pal.color(img.image.pixels[i]);
        }
    }
}

void shade_rect(Surface& s, const Rect& r, uint32_t color, int alpha) {
    const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
    const int x1 = std::min(r.right(), s.width()), y1 = std::min(r.bottom(), s.height());
    const uint32_t cr = (color >> 16) & 0xff, cg = (color >> 8) & 0xff, cb = color & 0xff;
    const uint32_t a = uint32_t(std::clamp(alpha, 0, 256)), na = 256 - a;
    for (int y = y0; y < y1; ++y) {
        uint32_t* p = s.pixels() + size_t(y) * s.width();
        for (int x = x0; x < x1; ++x) {
            const uint32_t v = p[x];
            const uint32_t r2 = (((v >> 16) & 0xff) * na + cr * a) >> 8;
            const uint32_t g2 = (((v >> 8) & 0xff) * na + cg * a) >> 8;
            const uint32_t b2 = ((v & 0xff) * na + cb * a) >> 8;
            p[x] = (r2 << 16) | (g2 << 8) | b2;
        }
    }
}

void frame_rect(Surface& s, const Rect& r, uint32_t color, int t) {
    s.fill_rect(r.x, r.y, r.w, t, color);
    s.fill_rect(r.x, r.bottom() - t, r.w, t, color);
    s.fill_rect(r.x, r.y, t, r.h, color);
    s.fill_rect(r.right() - t, r.y, t, r.h, color);
}

}  // namespace silver::ui

#include "gfx/surface.h"

#include <algorithm>
#include <stdexcept>

#include "assets/image.h"
#include "core/file.h"

namespace silver {

Surface::Surface(int width, int height) : width_(width), height_(height), pixels_(size_t(width) * size_t(height), 0) {
    if (width <= 0 || height <= 0) throw std::invalid_argument("Surface: Größe muss positiv sein");
}

void Surface::clear(uint32_t color) {
    std::fill(pixels_.begin(), pixels_.end(), color);
}

void Surface::fill_rect(int x, int y, int w, int h, uint32_t color) {
    int x0 = std::max(x, 0), y0 = std::max(y, 0);
    int x1 = std::min(x + w, width_), y1 = std::min(y + h, height_);
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) pixels_[size_t(yy) * width_ + xx] = color;
}

void Surface::blit(const IndexedImage& img, const Palette& pal, int x, int y, const uint8_t* opaque) {
    int x0 = std::max(x, 0), y0 = std::max(y, 0);
    int x1 = std::min(x + img.width, width_), y1 = std::min(y + img.height, height_);
    for (int yy = y0; yy < y1; ++yy) {
        const size_t src_row = size_t(yy - y) * img.width;
        uint32_t* dst = &pixels_[size_t(yy) * width_];
        for (int xx = x0; xx < x1; ++xx) {
            size_t s = src_row + size_t(xx - x);
            if (opaque && !opaque[s]) continue;
            dst[xx] = pal.color(img.pixels[s]);
        }
    }
}

void Surface::save_bmp(const std::string& path) const {
    const int row = (width_ * 3 + 3) & ~3;
    const uint32_t image_size = uint32_t(row) * uint32_t(height_);
    std::vector<uint8_t> out(54 + image_size, 0);
    auto put32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) out[at + i] = uint8_t(v >> (8 * i));
    };
    auto put16 = [&](size_t at, uint16_t v) {
        out[at] = uint8_t(v);
        out[at + 1] = uint8_t(v >> 8);
    };
    out[0] = 'B';
    out[1] = 'M';
    put32(2, uint32_t(out.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, uint32_t(width_));
    put32(22, uint32_t(height_));
    put16(26, 1);
    put16(28, 24);
    put32(34, image_size);
    for (int y = 0; y < height_; ++y) {
        uint8_t* d = &out[54 + size_t(height_ - 1 - y) * row];
        const uint32_t* s = &pixels_[size_t(y) * width_];
        for (int x = 0; x < width_; ++x) {
            d[x * 3 + 0] = uint8_t(s[x]);
            d[x * 3 + 1] = uint8_t(s[x] >> 8);
            d[x * 3 + 2] = uint8_t(s[x] >> 16);
        }
    }
    write_file(path, out);
}

}  // namespace silver

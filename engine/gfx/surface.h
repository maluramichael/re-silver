#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace silver {

struct IndexedImage;
struct Palette;

// Bildspeicher in 32 Bit (0x00RRGGBB), in den per Software gezeichnet wird. Silver zeigt vorgerenderte
// 8-Bit-Hintergründe in 640x480 (belegt an den PAK); 3D-Figuren kommen später dazu (Meilenstein 3).
class Surface {
public:
    Surface(int width, int height);

    int width() const { return width_; }
    int height() const { return height_; }
    uint32_t* pixels() { return pixels_.data(); }
    const uint32_t* pixels() const { return pixels_.data(); }

    void clear(uint32_t color);
    void fill_rect(int x, int y, int w, int h, uint32_t color);
    // Zeichnet ein 8-Bit-Bild mit Palette bei (x, y), geschnitten am Rand. opaque (optional, Breite x Höhe)
    // lässt Pixel mit 0 aus.
    void blit(const IndexedImage& img, const Palette& pal, int x, int y, const uint8_t* opaque = nullptr);

    // 24-Bit-BMP, unten nach oben, wie es Windows erwartet.
    void save_bmp(const std::string& path) const;

private:
    int width_;
    int height_;
    std::vector<uint32_t> pixels_;
};

inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
}

}  // namespace silver

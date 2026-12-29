#pragma once
#include <cstdint>
#include <vector>

namespace silver {

class Surface;

// Ecke im Kameraraum: x rechts, y oben, z Abstand vor der Kamera (> 0 sichtbar). u, v in Texeln.
struct RasterVertex {
    float x = 0, y = 0, z = 0;
    float u = 0, v = 0;
};

// 8-Bit-Textur mit Palette (256 Farben 0x00RRGGBB). Wird nur gelesen, gehört dem Aufrufer.
struct RasterTexture {
    int width = 0;
    int height = 0;
    const uint8_t* pixels = nullptr;
    const uint32_t* palette = nullptr;
};

// Bildpunkte x0..x1 - 1, y0..y1 - 1.
struct RasterBounds {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

// Software-Rasterer für die 3D-Figuren: Dreiecke mit Z-Puffer, perspektivisch richtig texturiert (u/z, v/z
// und 1/z werden über die Fläche interpoliert), Schnitt an der nahen Ebene. Keine Rückseitenentfernung: der
// Z-Puffer entscheidet, so sind auch beidseitige Flächen richtig. Polygone mit mehr als 3 Ecken werden als
// Fächer um die erste Ecke zerlegt (nur für konvexe Polygone richtig).
class Rasterizer {
public:
    explicit Rasterizer(Surface& target);

    // Lochkamera: Bildpunkt = Mitte + Brennweite * (x/z, -y/z). near ist die nahe Schnittebene.
    void set_projection(float focal, float center_x, float center_y, float near_z = 1.0f);
    // Setzt den Z-Puffer auf "unendlich fern" (der Bildspeicher bleibt).
    void clear_depth();

    void draw_textured(const RasterVertex* v, int n, const RasterTexture& tex);
    void draw_flat(const RasterVertex* v, int n, uint32_t color);

    // Z-Puffer: 1/z je Bildpunkt, 0 = leer.
    const std::vector<float>& depth() const { return depth_; }
    // Zahl der geschriebenen Bildpunkte seit dem Anlegen (für Tests und Statistik).
    size_t pixels_written() const { return written_; }
    // Rechteck um alles Geschriebene: außerhalb ist der Z-Puffer leer, leer solange nichts gezeichnet wurde.
    const RasterBounds& bounds() const { return bounds_; }

private:
    void polygon(const RasterVertex* v, int n, const RasterTexture* tex, uint32_t color);
    void triangle(const RasterVertex& a, const RasterVertex& b, const RasterVertex& c, const RasterTexture* tex,
                  uint32_t color);

    Surface& target_;
    std::vector<float> depth_;
    float focal_ = 500;
    float cx_ = 0, cy_ = 0;
    float near_ = 1;
    size_t written_ = 0;
    RasterBounds bounds_;
};

}  // namespace silver

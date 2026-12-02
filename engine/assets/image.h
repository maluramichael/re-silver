#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver {

// 256 Farben, je 3 Byte RGB mit 8 Bit je Kanal (fixed.pal und options.pal im Spielverzeichnis: 768 Byte,
// Werte bis 0xff, also nicht die 6-Bit-VGA-Form; belegt am Menübild).
struct Palette {
    uint8_t rgb[768] = {};
    uint32_t color(uint8_t index) const {
        const uint8_t* c = rgb + index * 3;
        return (uint32_t(c[0]) << 16) | (uint32_t(c[1]) << 8) | c[2];
    }
};

Palette parse_palette(ByteView data);

// 8-Bit-Bild mit Farbindizes, Zeile für Zeile von oben, ohne Auffüllung.
struct IndexedImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels;
};

// RAW-Bild (levels/menu.raw, levels/global/jarrah.raw, Hintergrund in jedem PAK).
// Kopf 44 Byte = 11 x u32: 0, Breite, Höhe, 1, Pixelbytes, Zeilenbreite, dann 5 Werte, die wie
// Speicheradressen aussehen (menu.raw: 0x4837ac, 0x48302c, ...; vermutet: Zeiger aus dem Speicherabbild,
// mit dem die Datei geschrieben wurde, ohne Bedeutung). Danach 768 Byte Palette, dann die Pixel.
// Feldfolge nach silvie raw.h, Lage der Palette und Bildinhalt am Menübild belegt.
struct RawHeader {
    uint32_t magic0 = 0;  // immer 0
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t magic1 = 0;  // immer 1
    uint32_t pixel_bytes = 0;
    uint32_t stride = 0;
    uint32_t unknown[5] = {};
};
constexpr size_t kRawHeaderSize = 44;

struct RawImage {
    RawHeader header;
    Palette palette;
    IndexedImage image;
};

RawHeader parse_raw_header(ByteView data);
// Kopf, Palette und Pixel einer .raw-Datei.
RawImage parse_raw(ByteView data);
// Prüft Kopf gegen Pixelzahl und baut das Bild (gemeinsam für .raw und PAK).
RawImage make_raw(const RawHeader& h, ByteView palette, ByteView pixels);

}  // namespace silver

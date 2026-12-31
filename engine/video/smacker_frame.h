#pragma once
#include <algorithm>

#include "assets/image.h"
#include "re/smacker.h"
#include "video/pcm.h"

namespace silver {

// Smacker-Filme dekodiert anvil (re/smacker.h). Hier wird nur dessen Ausgabe in die Formen der Engine gebracht.
// Befunde zu den Filmen des Spiels: docs/module-video.md.
using re::parse_smacker_header;
using re::SmackerDecoder;
using re::SmackerHeader;

inline Palette smacker_palette(const SmackerDecoder& dec) {
    Palette out;
    for (int i = 0; i < 256; ++i) {
        const uint32_t c = dec.palette()[i];
        out.rgb[i * 3 + 0] = uint8_t(c >> 16);
        out.rgb[i * 3 + 1] = uint8_t(c >> 8);
        out.rgb[i * 3 + 2] = uint8_t(c);
    }
    return out;
}

// Bild zum Zeigen: bei Flag Bit 2 (Y-verdoppelt) mit jeder Zeile doppelt (nur chains/bigroom8 torch1/torch2; belegt:
// erst so liegt das Bild an der Skriptlage auf dem Hintergrund).
inline IndexedImage smacker_picture(const SmackerDecoder& dec) {
    IndexedImage out;
    out.width = dec.width();
    out.height = dec.display_height();
    out.pixels.resize(size_t(out.width) * size_t(out.height));
    const int repeat = out.height / dec.height();
    for (int y = 0; y < out.height; ++y)
        std::copy_n(dec.pixels() + size_t(y / repeat) * size_t(out.width), out.width,
                    out.pixels.begin() + size_t(y) * size_t(out.width));
    return out;
}

inline PcmBlock smacker_block(const re::PcmBlock& b) {
    PcmBlock out;
    out.track = b.track;
    out.sample_rate = b.sample_rate;
    out.channels = b.channels;
    out.samples = b.samples;
    out.frames = b.frames;
    out.start_seconds = b.start_seconds;
    return out;
}

}  // namespace silver

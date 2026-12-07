#include "assets/image.h"

#include <cstring>
#include <stdexcept>

namespace silver {

Palette parse_palette(ByteView data) {
    if (data.size < 768) throw std::runtime_error("Palette kürzer als 768 Byte");
    Palette p;
    std::memcpy(p.rgb, data.data, 768);
    return p;
}

RawHeader parse_raw_header(ByteView data) {
    ByteReader r(data);
    RawHeader h;
    h.magic0 = r.u32();
    h.width = r.u32();
    h.height = r.u32();
    h.magic1 = r.u32();
    h.pixel_bytes = r.u32();
    h.stride = r.u32();
    for (uint32_t& u : h.unknown) u = r.u32();
    return h;
}

RawImage make_raw(const RawHeader& h, ByteView palette, ByteView pixels) {
    if (h.width == 0 || h.height == 0 || h.width > 4096 || h.height > 4096)
        throw std::runtime_error("RAW: Bildgröße unplausibel");
    if (h.stride != h.width || uint64_t(h.width) * h.height != h.pixel_bytes)
        throw std::runtime_error("RAW: Pixelbytes passen nicht zu Breite mal Höhe");
    if (pixels.size != h.pixel_bytes) throw std::runtime_error("RAW: Pixeldaten unvollständig");
    RawImage img;
    img.header = h;
    img.palette = parse_palette(palette);
    img.image.width = int(h.width);
    img.image.height = int(h.height);
    img.image.pixels.assign(pixels.begin(), pixels.end());
    return img;
}

RawImage parse_raw(ByteView data) {
    RawHeader h = parse_raw_header(data);
    if (data.size != kRawHeaderSize + 768 + size_t(h.pixel_bytes))
        throw std::runtime_error("RAW: Dateigröße passt nicht");
    return make_raw(h, data.sub(kRawHeaderSize, 768), data.from(kRawHeaderSize + 768));
}

}  // namespace silver

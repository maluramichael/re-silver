#include "assets/sprite_sheet.h"

#include <stdexcept>
#include <string>

namespace silver {
namespace {

constexpr uint32_t kMaxSide = 4096;  // as in the .raw pictures; the biggest sprite of the game has 257 (bigtex.spr)

}  // namespace

SpriteSheet parse_sprite_sheet(ByteView file) {
    ByteReader r(file);
    SpriteSheet s;
    // File size minus 4, deliberately not checked: sprites/font.spr of the Russian GOG release has Cyrillic glyphs,
    // a stale size field and 369 leftover bytes after the last frame (GitHub issue 2). The frames carry their own
    // sizes.
    r.u32();
    s.id = r.u32();
    uint32_t format = r.u32();
    if (format > 2) throw std::runtime_error("SPR: unbekannte Art " + std::to_string(format));
    s.format = SpriteFormat(format);
    uint32_t frame_count = r.u32();
    s.unknown0 = r.i32();
    uint32_t anim_count = r.u32();
    s.unknown1 = r.i32();
    if (frame_count > 10000 || anim_count > 10000) throw std::runtime_error("SPR: Zahlen unplausibel");

    std::vector<uint32_t> sizes(frame_count);
    s.frames.resize(frame_count);
    for (uint32_t i = 0; i < frame_count; ++i) {
        sizes[i] = r.u32();
        const uint32_t width = r.u32(), height = r.u32();
        if (width > kMaxSide || height > kMaxSide)
            throw std::runtime_error("SPR: Maße von Bild " + std::to_string(i) + " unplausibel");
        s.frames[i].width = int(width);
        s.frames[i].height = int(height);
        s.frames[i].left = r.i32();
        s.frames[i].top = r.i32();
    }
    if (anim_count) {
        s.anim_unknown.resize(anim_count);
        for (int32_t& u : s.anim_unknown) u = r.i32();
        s.anims.resize(anim_count);
        for (SpriteAnim& a : s.anims) {
            a.frame_count = r.u32();
            a.delay = r.u32();
            uint32_t n = r.u32();
            if (n > 10000) throw std::runtime_error("SPR: Indexzahl unplausibel");
            a.first_frame = r.i32();
            a.unknown = r.i32();
            a.indices.resize(n);
            for (int32_t& idx : a.indices) idx = r.i32();
        }
    }
    for (uint32_t i = 0; i < frame_count; ++i) {
        uint32_t n = r.u32();
        if (n != sizes[i]) throw std::runtime_error("SPR: Bildgröße " + std::to_string(i) + " weicht vom Kopf ab");
        s.frames[i].data = file.sub(r.pos(), n);
        r.skip(n);
    }
    return s;
}

SpriteImage decode_sprite(const SpriteSheet& sheet, size_t index) {
    const SpriteFrame& f = sheet.frames.at(index);
    SpriteImage out;
    out.image.width = f.width;
    out.image.height = f.height;
    const size_t count = size_t(f.width) * size_t(f.height);
    out.image.pixels.assign(count, 0);
    out.opaque.assign(count, 0);
    ByteReader r(f.data);

    switch (sheet.format) {
        case SpriteFormat::Rle: {
            if (r.u16() != f.width || r.u16() != f.height)
                throw std::runtime_error("SPR: Bildmaße im Lauflängenteil weichen ab");
            for (int y = 0; y < f.height; ++y) {
                size_t row_bytes = r.u16();
                size_t x = 0;
                const size_t row = size_t(y) * f.width;
                while (row_bytes > 0) {
                    int8_t n = int8_t(r.u8());
                    --row_bytes;
                    size_t len = n < 0 ? size_t(-n) : size_t(n);
                    if (x + len > size_t(f.width)) throw std::runtime_error("SPR: Lauf über den Zeilenrand");
                    if (n >= 0) {
                        if (len > row_bytes) throw std::runtime_error("SPR: Zeile kürzer als ihr Lauf");
                        for (size_t i = 0; i < len; ++i) {
                            out.image.pixels[row + x + i] = r.u8();
                            out.opaque[row + x + i] = 1;
                        }
                        row_bytes -= len;
                    }
                    x += len;
                }
            }
            break;
        }
        case SpriteFormat::Masked: {
            size_t mask_size = r.u16();
            for (int y = 0; y < f.height; ++y) {
                size_t runs = r.u16();
                size_t x = 0;
                const size_t row = size_t(y) * f.width;
                for (size_t k = 0; k < runs; ++k) {
                    int8_t n = int8_t(r.u8());
                    size_t len = n < 0 ? size_t(-n) : size_t(n);
                    if (x + len > size_t(f.width)) throw std::runtime_error("SPR: Maskenlauf über den Zeilenrand");
                    if (n >= 0)
                        for (size_t i = 0; i < len; ++i) out.opaque[row + x + i] = 1;
                    x += len;
                }
            }
            if (r.pos() != mask_size) throw std::runtime_error("SPR: Maskengröße passt nicht");
            for (size_t i = 0; i < count; ++i) out.image.pixels[i] = r.u8();
            out.trailer = f.data.from(r.pos());
            r.skip(r.remaining());
            break;
        }
        case SpriteFormat::Plain:
            for (size_t i = 0; i < count; ++i) {
                out.image.pixels[i] = r.u8();
                out.opaque[i] = 1;
            }
            break;
    }
    if (r.remaining() != 0) throw std::runtime_error("SPR: Bild " + std::to_string(index) + " hat Restbytes");
    return out;
}

}  // namespace silver

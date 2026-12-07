#include "scene/effects_sprite.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "gamedata/data_script.h"
#include "gfx/surface.h"
#include "scene/room_scene.h"
#include "ui/sprite_anim.h"

namespace silver {

namespace {

// Effekte liegen oft knapp über dem Boden oder an einer Wand; ohne Vorhalt verdecken die Lagen des Hintergrunds
// (Abstand meist 32 Einheiten, docs/module-room.md) ihren Fuß. Eigene Wahl wie kShadowBias in room_scene.cpp.
constexpr float kEffectBias = 48.0f;
constexpr float kNear = 10.0f;

struct RoomColors {
    const ColorCube& cube;
    const Palette& pal;
    uint32_t map(int r, int g, int b) const {
        r = std::max(0, std::min(255, r)), g = std::max(0, std::min(255, g)), b = std::max(0, std::min(255, b));
        return pal.color(cube.lookup(uint8_t(r), uint8_t(g), uint8_t(b)));
    }
};

void split(uint32_t c, int& r, int& g, int& b) {
    r = int((c >> 16) & 0xff), g = int((c >> 8) & 0xff), b = int(c & 0xff);
}

}  // namespace

std::vector<AlphaMap> load_alpha_maps(const GameData& data) {
    std::vector<AlphaMap> out;
    try {
        DataScript ds(data, "sprites/alphamap.sct");
        const int32_t list = ds.global("alpha_map_data");
        if (!ds.is_address(list)) return out;
        for (int k = 0; k < 64; ++k) {
            const int32_t p = ds.word(list, k);
            if (!ds.is_address(p)) break;
            AlphaMap m;
            for (int i = 0; i < 16; ++i) {
                AlphaMapEntry& e = m.entry[i];
                e.alpha = ds.word(p, 5 * i);
                e.r = uint8_t(std::max(0, std::min(255, ds.word(p, 5 * i + 1))));
                e.g = uint8_t(std::max(0, std::min(255, ds.word(p, 5 * i + 2))));
                e.b = uint8_t(std::max(0, std::min(255, ds.word(p, 5 * i + 3))));
                e.mode = ds.word(p, 5 * i + 4);
            }
            out.push_back(m);
        }
    } catch (const std::exception& e) {
        log_line("alphamap.sct: %s", e.what());
    }
    return out;
}

int64_t sprite_anim_ticks(const SpriteAnim& a, size_t frames_in_sheet) {
    ui::SpriteAnimPlayer p(a, frames_in_sheet);
    // Höchstens so viele Bilder, wie das Programm Einträge hat, plus eins: hält es bis dahin nicht, ist es eine
    // Schleife (Sprünge gehen nur rückwärts, belegt an allen Programmen in docs/module-oberflaeche.md).
    int64_t t = 0;
    for (size_t i = 0; i <= a.indices.size() + 1; ++i) {
        if (p.halted()) return t;
        p.advance_ticks(p.delay());
        t += p.delay();
    }
    return p.halted() ? t : -1;
}

int sprite_anim_frame(const SpriteAnim& a, size_t frames_in_sheet, int64_t anim_ticks) {
    ui::SpriteAnimPlayer p(a, frames_in_sheet);
    p.advance_ticks(uint64_t(std::max<int64_t>(0, anim_ticks)));
    return p.frame();
}

EffectSprites::EffectSprites(const GameData& data) : data_(data) {
    try {
        std::vector<uint8_t> b = read_file(data.fixed_palette());
        fixed_ = parse_palette({b.data(), b.size()});
    } catch (const std::exception& e) {
        log_line("fixed.pal: %s", e.what());
    }
}

const EffectSheet* EffectSprites::sheet(const std::string& name) {
    auto it = sheets_.find(name);
    if (it != sheets_.end()) return it->second.get();
    std::unique_ptr<EffectSheet> s(new EffectSheet);
    try {
        s->name = name;
        s->bytes = read_file(data_.path("sprites/" + name + ".spr"));
        s->sheet = parse_sprite_sheet({s->bytes.data(), s->bytes.size()});
        for (size_t i = 0; i < s->sheet.frames.size(); ++i) s->frames.push_back(decode_sprite(s->sheet, i));
    } catch (const std::exception& e) {
        log_line("Effektblatt %s: %s", name.c_str(), e.what());
        s.reset();
    }
    const EffectSheet* p = s.get();
    sheets_[name] = std::move(s);
    return p;
}

const std::vector<AlphaMap>& EffectSprites::alpha_maps() {
    if (!maps_loaded_) maps_ = load_alpha_maps(data_), maps_loaded_ = true;
    return maps_;
}

EffectStats draw_effects(Surface& s, const RoomScene& scene, int scroll_x, int scroll_y,
                         const std::vector<EffectSprite>& sprites, const std::vector<EffectLine>& lines,
                         const std::vector<AlphaMap>* maps, const Palette& sprite_palette) {
    EffectStats st;
    const RoomColors rc{scene.data().colors, scene.pak().background.palette};
    const float f = scene.projection().focal_px;
    uint32_t* px = s.pixels();
    const int W = s.width(), H = s.height();

    struct Item {
        const EffectSprite* e;
        float x, y, depth;
    };
    std::vector<Item> items;
    for (const EffectSprite& e : sprites) {
        if (!e.sheet || e.frame < 0 || size_t(e.frame) >= e.sheet->frames.size()) continue;
        float x, y, d;
        if (!scene.project(e.pos, x, y, d) || d <= kNear) continue;
        items.push_back({&e, x, y, d});
    }
    // Fern nach nah, damit Mischungen in der richtigen Reihenfolge liegen.
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth > b.depth; });

    for (const Item& it : items) {
        const EffectSprite& e = *it.e;
        const SpriteImage& img = e.sheet->frames[size_t(e.frame)];
        const SpriteFrame& fr = e.sheet->sheet.frames[size_t(e.frame)];
        const int w = img.image.width, h = img.image.height;
        if (w <= 0 || h <= 0) continue;
        const float k = e.scale * f / it.depth;  // Bildschirmpixel je Bildpixel
        if (k <= 0.01f) continue;
        const float x0 = it.x - float(scroll_x) + float(fr.left) * k, y0 = it.y - float(scroll_y) + float(fr.top) * k;
        const int ix0 = std::max(0, int(std::floor(x0))), iy0 = std::max(0, int(std::floor(y0)));
        const int ix1 = std::min(W - 1, int(std::ceil(x0 + float(w) * k))), iy1 = std::min(H - 1, int(std::ceil(y0 + float(h) * k)));
        if (ix0 > ix1 || iy0 > iy1) continue;
        const AlphaMap* am = (e.blend == EffectBlend::AlphaMap && maps && e.alpha_map >= 0 && size_t(e.alpha_map) < maps->size())
                                 ? &(*maps)[size_t(e.alpha_map)]
                                 : nullptr;
        const float inten = std::max(0.0f, std::min(1.0f, e.intensity));
        ++st.sprites;
        for (int y = iy0; y <= iy1; ++y) {
            const int sy = int((float(y) + 0.5f - y0) / k);
            if (sy < 0 || sy >= h) continue;
            for (int x = ix0; x <= ix1; ++x) {
                const int sx = int((float(x) + 0.5f - x0) / k);
                if (sx < 0 || sx >= w) continue;
                const size_t si = size_t(sy) * w + sx;
                if (!img.opaque[si]) continue;
                if (!scene.visible(x + scroll_x, y + scroll_y, it.depth - kEffectBias)) {
                    ++st.hidden;
                    continue;
                }
                const uint8_t v = img.image.pixels[si];
                uint32_t& d = px[size_t(y) * W + x];
                int dr, dg, db;
                split(d, dr, dg, db);
                if (e.blend == EffectBlend::Mask) {
                    int r, g, b;
                    split(sprite_palette.color(v), r, g, b);
                    d = rc.map(r, g, b);
                } else if (e.blend == EffectBlend::Add || !am) {
                    int r, g, b;
                    split(sprite_palette.color(v), r, g, b);
                    d = rc.map(dr + int(float(r) * inten), dg + int(float(g) * inten), db + int(float(b) * inten));
                } else {
                    const AlphaMapEntry& me = am->entry[v & 15];
                    const float a = std::min(1.0f, float(me.alpha) / 16.0f) * inten;
                    if (me.mode == 1)  // schwarze Tabelle: abdunkeln
                        d = rc.map(int(float(dr) * (1 - a)), int(float(dg) * (1 - a)), int(float(db) * (1 - a)));
                    else
                        d = rc.map(dr + int(me.r * a), dg + int(me.g * a), db + int(me.b * a));
                }
                ++st.pixels;
            }
        }
    }

    for (const EffectLine& l : lines) {
        float ax, ay, ad, bx, by, bd;
        if (!scene.project(l.a, ax, ay, ad) || !scene.project(l.b, bx, by, bd) || ad <= kNear || bd <= kNear) continue;
        ax -= float(scroll_x), bx -= float(scroll_x), ay -= float(scroll_y), by -= float(scroll_y);
        const int n = std::max(1, int(std::ceil(std::max(std::fabs(bx - ax), std::fabs(by - ay)))));
        if (n > 2000) continue;
        const float inten = std::max(0.0f, std::min(1.0f, l.intensity));
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / float(n);
            const int x = int(ax + (bx - ax) * t), y = int(ay + (by - ay) * t);
            if (x < 0 || y < 0 || x >= W || y >= H) continue;
            const float depth = ad + (bd - ad) * t;
            if (!scene.visible(x + scroll_x, y + scroll_y, depth - kEffectBias)) {
                ++st.hidden;
                continue;
            }
            uint32_t& d = px[size_t(y) * W + x];
            int dr, dg, db;
            split(d, dr, dg, db);
            d = rc.map(dr + int(l.r * inten), dg + int(l.g * inten), db + int(l.bl * inten));
            ++st.pixels;
        }
    }
    return st;
}

void apply_room_light(Surface& s, const RoomScene& scene, float factor) {
    if (std::fabs(factor - 1.0f) < 0.01f) return;
    const RoomColors rc{scene.data().colors, scene.pak().background.palette};
    uint32_t* px = s.pixels();
    const size_t n = size_t(s.width()) * s.height();
    // Viele Pixel teilen sich eine Farbe: kleine Merktabelle der letzten Umrechnung.
    uint32_t last_in = 0xffffffffu, last_out = 0;
    for (size_t i = 0; i < n; ++i) {
        if (px[i] == last_in) {
            px[i] = last_out;
            continue;
        }
        int r, g, b;
        split(px[i], r, g, b);
        last_in = px[i];
        // NOLINTNEXTLINE(bugprone-incorrect-roundings): Farbanteile und Lichtfaktor sind nie negativ.
        last_out = rc.map(int(float(r) * factor + 0.5f), int(float(g) * factor + 0.5f), int(float(b) * factor + 0.5f));
        px[i] = last_out;
    }
}

}  // namespace silver

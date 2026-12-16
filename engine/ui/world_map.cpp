#include "ui/world_map.h"

#include <algorithm>
#include <stdexcept>

#include "assets/game_data.h"
#include "core/file.h"
#include "gfx/surface.h"

namespace silver::ui {
namespace {
constexpr int kView = 640, kViewH = 480;
constexpr uint32_t kWords = 9;
}  // namespace

std::vector<MapLocation> parse_map_locations(const ScriptFile& map) {
    std::vector<MapLocation> out;
    for (uint32_t w = 0; w + kWords <= map.data_words(); w += kWords) {
        if (map.data_word(w) == -1) break;
        MapLocation l;
        l.area = map.data_string(uint32_t(map.data_word(w)));
        l.room = map.data_string(uint32_t(map.data_word(w + 1)));
        l.entry = map.data_word(w + 2);
        l.name_key = map.data_string(uint32_t(map.data_word(w + 3)));
        l.x = map.data_word(w + 5);
        l.y = map.data_word(w + 6);
        out.push_back(l);
    }
    return out;
}

WorldMap::WorldMap(const UiAssets& assets) : assets_(assets) {
    std::vector<uint8_t> raw = read_file(assets.data().path("levels/jarrah.raw"));
    map_ = parse_raw({raw.data(), raw.size()});
    std::vector<uint8_t> sct = read_file(assets.data().path("levels/map.sct"));
    locations_ = parse_map_locations(parse_script({sct.data(), sct.size()}));
    set_scroll((map_.image.width - kView) / 2, (map_.image.height - kViewH) / 2);
}

void WorldMap::set_visited(std::vector<bool> visited) {
    visited_ = std::move(visited);
}

void WorldMap::set_scroll(int x, int y) {
    sx_ = std::clamp(x, 0, std::max(0, map_.image.width - kView));
    sy_ = std::clamp(y, 0, std::max(0, map_.image.height - kViewH));
}

Rect WorldMap::label_rect(int i) const {
    const MapLocation& l = locations_[size_t(i)];
    const Font& f = assets_.font("mapfont");
    const int w = f.text_width(assets_.strings().get(l.name_key));
    return {l.x - w / 2, l.y - 6 - f.line_height(), w, f.line_height()};
}

int WorldMap::location_at(int x, int y) const {
    for (int i = 0; i < int(locations_.size()); ++i) {
        if (!visible(i)) continue;
        Rect r = label_rect(i);
        Rect hit{r.x - 2 - sx_, r.y - 2 - sy_, r.w + 4, r.h + 10};  // Beschriftung und Punkt darunter
        if (hit.contains(x, y)) return i;
    }
    return -1;
}

MapAction WorldMap::update(const UiInput& in) {
    int dx = 0, dy = 0;
    if (in.key(kKeyLeft)) dx -= 16;
    if (in.key(kKeyRight)) dx += 16;
    if (in.key(kKeyUp)) dy -= 16;
    if (in.key(kKeyDown)) dy += 16;
    if (dx || dy) set_scroll(sx_ + dx, sy_ + dy);
    hover_ = location_at(in.mouse_x, in.mouse_y);
    if (in.right_pressed || in.key(kKeyEscape) || in.key(close_key_)) return {MapAction::Close};
    if (in.left_pressed && hover_ >= 0) return {MapAction::Travel, hover_};
    return {};
}

void WorldMap::draw(Surface& s) const {
    s.clear(0);
    s.blit(map_.image, map_.palette, -sx_, -sy_);
    const Font& f = assets_.font("mapfont");
    const Palette& pal = assets_.palette();
    for (int i = 0; i < int(locations_.size()); ++i) {
        if (!visible(i)) continue;
        const MapLocation& l = locations_[size_t(i)];
        const int px = l.x - sx_, py = l.y - sy_;
        s.fill_rect(px - 2, py - 2, 5, 5, pal.color(1));
        s.fill_rect(px - 1, py - 1, 3, 3, pal.color(i == hover_ ? 28 : 15));
        Rect r = label_rect(i);
        f.draw(s, assets_.text_palette(i == hover_ ? TextColor::Red : TextColor::Grey), r.x - sx_, r.y - sy_,
               assets_.strings().get(l.name_key));
    }
}

}  // namespace silver::ui

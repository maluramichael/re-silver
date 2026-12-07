#include "ui/inventory.h"

#include <algorithm>

#include "gfx/surface.h"

namespace silver::ui {
namespace {
constexpr int kGridX = 260, kGridY = 96, kCell = 40, kCols = 8, kRows = 6;
}

InventoryWindow::InventoryWindow(const UiAssets& assets) : assets_(assets) {}

Rect InventoryWindow::cell(int i) const {
    return {kGridX + (i % kCols) * kCell, kGridY + (i / kCols) * kCell, kCell, kCell};
}

int InventoryWindow::item_at(int x, int y, size_t count) const {
    if (x < kGridX || y < kGridY) return -1;
    const int col = (x - kGridX) / kCell, row = (y - kGridY) / kCell;
    if (col >= kCols || row >= kRows) return -1;
    const int i = row * kCols + col;
    return size_t(i) < count ? i : -1;
}

InventoryAction InventoryWindow::update(const UiInput& in, const PartyView& party) {
    hover_ = item_at(in.mouse_x, in.mouse_y, party.inventory.size());
    if (in.right_pressed || in.key(kKeyEscape)) return {InventoryAction::Close};
    if (in.key(kKeyM)) return {InventoryAction::OpenMap};
    if (in.key(kKeyTab)) return {InventoryAction::CycleHero};
    if (in.left_pressed && Rect{60, 70, 60, 64}.contains(in.mouse_x, in.mouse_y)) return {InventoryAction::CycleHero};
    if (in.left_pressed && !kFrame.contains(in.mouse_x, in.mouse_y)) return {InventoryAction::Close};
    return {};
}

void InventoryWindow::draw(Surface& s, const PartyView& party) const {
    const Palette& pal = assets_.palette();
    const UiStrings& t = assets_.strings();
    const Font& big = assets_.font("font");
    const Font& sys = assets_.font("systfont");
    const Font& small = assets_.font("smalfont");
    const Palette& grey = assets_.text_palette(TextColor::Grey);
    const Palette& gold = assets_.text_palette(TextColor::Brown);

    shade_rect(s, Rect{0, 0, s.width(), s.height()}, 0, 100);
    shade_rect(s, kFrame, 0x1b140a, 215);
    frame_rect(s, kFrame, pal.color(47), 2);
    frame_rect(s, Rect{kFrame.x + 4, kFrame.y + 4, kFrame.w - 8, kFrame.h - 8}, pal.color(41), 1);
    const std::string title = t.get("INVENT");
    big.draw(s, gold, kFrame.x + (kFrame.w - big.text_width(title)) / 2, kFrame.y + 10, title);

    // links: Held und Werte
    if (!party.heroes.empty()) {
        const HeroView& h = party.heroes[size_t(std::clamp(party.current, 0, int(party.heroes.size()) - 1))];
        assets_.sprites("c_ports").draw(s, pal, h.portrait, 90, 102);
        sys.draw(s, gold, 120, 80, h.name);
        struct Row {
            const char* key;
            std::string value;
        };
        const Row rows[] = {
            {"LEVEL", std::to_string(h.level)},
            {"H_POINTS", std::to_string(h.hp) + "/" + std::to_string(h.hp_max)},
            {"MAGIC", std::to_string(h.mp) + "/" + std::to_string(h.mp_max)},
            {"STRENGTH", std::to_string(h.strength)},
            {"DEXT", std::to_string(h.dexterity)},
            {"R_SKILL", std::to_string(h.ranged_skill)},
            {"CONST", std::to_string(h.constitution)},
            {"WISDOM", std::to_string(h.wisdom)},
            {"A_CLASS", std::to_string(h.armour)},
        };
        int y = 146;
        for (const Row& r : rows) {
            sys.draw(s, grey, 56, y, t.get(r.key));
            sys.draw(s, gold, 250 - sys.text_width(r.value), y, r.value);
            y += 24;
        }
    }

    // rechts: Raster der Gegenstände
    for (int i = 0; i < kCols * kRows; ++i) {
        Rect c = cell(i);
        shade_rect(s, Rect{c.x + 1, c.y + 1, c.w - 2, c.h - 2}, i == hover_ ? 0x806030 : 0x000000,
                   i == hover_ ? 90 : 70);
        if (size_t(i) >= party.inventory.size()) continue;
        const ItemView& it = party.inventory[size_t(i)];
        if (it.icon.valid()) assets_.sprites(it.icon.sheet).draw(s, pal, it.icon.frame, c.x + c.w / 2, c.y + c.h / 2);
        if (it.count > 1) {
            std::string n = std::to_string(it.count);
            small.draw(s, pal, c.right() - 4 - small.text_width(n), c.bottom() - 11, n);
        }
    }
    if (hover_ >= 0 && size_t(hover_) < party.inventory.size()) {
        const std::string name = t.get(party.inventory[size_t(hover_)].name_key);
        sys.draw(s, gold, kGridX, kGridY + kRows * kCell + 8, name);
    }

    // unten: Gold und Pfeile
    const SpriteSet& items = assets_.sprites("c_items");
    const int by = kFrame.bottom() - 40;
    items.draw(s, pal, 2, 290, by + 10);
    sys.draw(s, grey, 316, by, t.get("GOLD") + "  " + std::to_string(party.gold));
    items.draw(s, pal, 0, 450, by + 10);
    sys.draw(s, grey, 472, by, t.get("ARROWS") + "  " + std::to_string(party.arrows));
}

}  // namespace silver::ui

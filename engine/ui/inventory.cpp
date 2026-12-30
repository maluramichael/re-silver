#include "ui/inventory.h"

#include <algorithm>
#include <numeric>

#include "gfx/surface.h"
#include "ui/cursor.h"
#include "ui/hud.h"
#include "ui/small_text.h"
#include "ui/widgets.h"

namespace silver::ui {
namespace {

// Alle Lagen aus der Exe, Bildmitten bzw. linke obere Ecke der Zeile.
constexpr int kColumnX = 37, kColumnStep = 63, kHeaderY = 106;  // 0x4f4c17
constexpr int kRowY = kHeaderY + 42, kRowStep = 43;             // 0x4f23b0
constexpr int kCountDx = 8, kDigitDx = 14, kCountDy = 12;
constexpr int kPortraitX = 44, kPortraitY = 32, kNameY = 66;
constexpr int kLeftLabelX = 94, kLeftValueX = 262, kRightLabelX = 340, kRightValueX = 508;
constexpr int kStatY = 8, kStatStep = 11;
constexpr int kInfoX = 94, kInfoNameY = 68, kInfoValueY = 78;
constexpr int kMapX = 565, kGoldX = 609, kArrowX = 565, kFireX = 609, kPurseTopY = 23, kPurseBottomY = 71;
constexpr int kRingFrame = 4, kArrowFrame = 0, kGoldFrame = 2, kFireFrame = 9, kMapFrame = 10,
              kMapHotFrame = 11;  // c_items
constexpr int kTimesFrame = 1;    // smalfont: Malzeichen
// Mauszeiger in mouse.spr (0x4f4810): Heldenwechsel über den Werten, Hand über der Karte.
constexpr int kSwapCursor = 14, kHandCursor = 22;
constexpr int kMapTarget = 0x17;  // 0x4f2980, an item has y << 16 | x (0x4f23b0)
constexpr int kLineColor = 15;    // heller Grauton von fixed.pal (Farbargument 0x0f0f0f0f der Rahmen)
constexpr int kCorner = 6;        // Eckenradius, nach dem Bild des Originals geschätzt

// Porträt in bigports.spr je c_ports-Bild (nach Ansicht, dieselben Gesichter; vermutet).
constexpr int kBigPortraits[] = {5, 41, 1, 45, 2, 11};

constexpr const char* kHeaders[kInventoryColumns] = {"INV_ORBS", "RANGED",   "MAGICAL", "BACKPACK", "SHIELDS",
                                                     "SWORDS",   "SPECIALS", "POTIONS", "FOOD",     "KEYS"};

// Alles bisher Gezeichnete in die Graurampe 1 bis 15 nach der Helligkeit (0x49e760, 0x4d7a60).
void grey_out(Surface& s, const Palette& pal, int white) {
    uint32_t* p = s.pixels();
    for (int i = 0, n = s.width() * s.height(); i < n; ++i) {
        const int sum = int((p[i] >> 16) & 0xff) + int((p[i] >> 8) & 0xff) + int(p[i] & 0xff);
        p[i] = pal.color(uint8_t(InventoryWindow::grey_index(sum, white)));
    }
}

void round_frame(Surface& s, const Rect& r, uint32_t color) {
    const int x1 = r.x + r.w - 1, y1 = r.y + r.h - 1;
    s.fill_rect(r.x + kCorner, r.y, r.w - 2 * kCorner, 1, color);
    s.fill_rect(r.x + kCorner, y1, r.w - 2 * kCorner, 1, color);
    s.fill_rect(r.x, r.y + kCorner, 1, r.h - 2 * kCorner, color);
    s.fill_rect(x1, r.y + kCorner, 1, r.h - 2 * kCorner, color);
    // Viertelkreise (Mittelpunktverfahren)
    for (int dx = 0, dy = kCorner, d = 1 - kCorner; dx <= dy; ++dx) {
        for (const auto& o : {std::make_pair(dx, dy), std::make_pair(dy, dx)}) {
            s.fill_rect(r.x + kCorner - o.first, r.y + kCorner - o.second, 1, 1, color);
            s.fill_rect(x1 - kCorner + o.first, r.y + kCorner - o.second, 1, 1, color);
            s.fill_rect(r.x + kCorner - o.first, y1 - kCorner + o.second, 1, 1, color);
            s.fill_rect(x1 - kCorner + o.first, y1 - kCorner + o.second, 1, 1, color);
        }
        if (d < 0)
            d += 2 * dx + 3;
        else
            d += 2 * (dx - dy--) + 5;
    }
}

}  // namespace

InventoryWindow::InventoryWindow(const UiAssets& assets) : assets_(assets) {}

std::string InventoryWindow::info_line(const ItemView& item, const UiStrings& texts) {
    std::string line;
    if (!item.info_key.empty())
        line = texts.get(item.info_key) + " " + std::to_string(item.info_value);
    else if (item.info_value > 0)
        line = "+" + std::to_string(item.info_value);
    if (item.info_damage > 0)
        line += (line.empty() ? "" : "  ") + texts.get("DAMAGE") + " " + std::to_string(item.info_damage);
    return line;
}

std::vector<InventoryWindow::Cell> InventoryWindow::layout(const std::vector<ItemView>& items) {
    std::vector<size_t> order(items.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const ItemView &x = items[a], &y = items[b];
        return x.slot != y.slot ? x.slot < y.slot : x.id < y.id;
    });
    std::vector<Cell> out(items.size());
    int rows[kInventoryColumns] = {};
    for (size_t i : order) {
        const int c = items[i].column;
        if (c < 0 || c >= kInventoryColumns) continue;
        out[i] = {kColumnX + c * kColumnStep, kRowY + rows[c]++ * kRowStep};
    }
    return out;
}

int InventoryWindow::item_at(int x, int y, const PartyView& party) const {
    const SpriteSet& items = assets_.sprites("c_items");
    const std::vector<Cell> cells = layout(party.inventory);
    for (size_t i = 0; i < cells.size(); ++i)
        if (cells[i].x >= 0 && hit_sprite(items, kRingFrame, cells[i].x, cells[i].y, x, y)) return int(i);
    return -1;
}

MenuSound InventoryWindow::hover_sound(const PartyView& party) {
    int target = hover_map_ ? kMapTarget : 0;
    if (hover_ >= 0) {
        const Cell c = layout(party.inventory)[size_t(hover_)];
        target = c.y << 16 | c.x;
    }
    const bool reached = target != 0 && target != sounded_;
    sounded_ = target;
    return reached ? MenuSound::Move : MenuSound::None;
}

InventoryAction InventoryWindow::update(const UiInput& in, const PartyView& party) {
    hover_ = item_at(in.mouse_x, in.mouse_y, party);
    hover_map_ =
        party.map && hit_sprite(assets_.sprites("c_items"), kMapFrame, kMapX, kPurseTopY, in.mouse_x, in.mouse_y);
    const bool on_stats = kStatsFrame.contains(in.mouse_x, in.mouse_y);
    cursor_ = hover_map_ ? kHandCursor : on_stats ? kSwapCursor : int(MouseCursor::Arrow);
    if (in.right_pressed || in.key(kKeyEscape)) return {InventoryAction::Close, MenuSound::Back};
    if (in.key(kKeyM) || (in.left_pressed && hover_map_)) return {InventoryAction::OpenMap, MenuSound::Back};
    if (in.key(kKeyTab) || (in.left_pressed && on_stats))
        return {InventoryAction::CycleHero, party.heroes.size() > 1 ? MenuSound::Open : MenuSound::None};
    return {InventoryAction::None, hover_sound(party)};
}

void InventoryWindow::draw(Surface& s, const PartyView& party, int white) const {
    const Palette& pal = assets_.palette();
    const UiStrings& t = assets_.strings();
    const SpriteSet& items = assets_.sprites("c_items");
    const SmallText lettering(s, assets_);

    grey_out(s, pal, white);
    for (const Rect& r : {kStatsFrame, kPurseFrame, kItemsFrame}) round_frame(s, r, pal.color(kLineColor));

    if (!party.heroes.empty()) {
        const HeroView& h = party.heroes[size_t(std::clamp(party.current, 0, int(party.heroes.size()) - 1))];
        if (h.portrait >= 0 && h.portrait < int(std::size(kBigPortraits)))
            assets_.sprites("bigports").draw(s, pal, kBigPortraits[h.portrait], kPortraitX, kPortraitY);
        lettering.draw_centered_words(kPortraitX, kNameY, h.name);
        struct Stat {
            const char* key;
            std::string value;
        };
        const Stat left[] = {{"LEVEL", std::to_string(h.level)},
                             {"H_POINTS", std::to_string(h.hp) + "/" + std::to_string(h.hp_max)},
                             {"MAGIC", std::to_string(h.mp) + "/" + std::to_string(h.mp_max)},
                             {"STRENGTH", std::to_string(h.strength)},
                             {"DEXT", std::to_string(h.dexterity)}};
        const Stat right[] = {{"R_SKILL", std::to_string(h.ranged_skill)},
                              {"CONST", std::to_string(h.constitution)},
                              {"WISDOM", std::to_string(h.wisdom)},
                              {"A_CLASS", std::to_string(h.armour)}};
        int y = kStatY;
        for (const Stat& r : left) {
            lettering.draw(kLeftLabelX, y, t.get(r.key));
            lettering.draw(kLeftValueX, y, r.value);
            y += kStatStep;
        }
        y = kStatY;
        for (const Stat& r : right) {
            lettering.draw(kRightLabelX, y, t.get(r.key));
            lettering.draw(kRightValueX, y, r.value);
            y += kStatStep;
        }
    }

    auto purse = [&](int frame, int x, int y, int amount) {
        items.draw(s, pal, frame, x, y);
        lettering.draw_centered_words(x, y, std::to_string(amount));
    };
    if (party.map) items.draw(s, pal, hover_map_ ? kMapHotFrame : kMapFrame, kMapX, kPurseTopY);
    purse(kGoldFrame, kGoldX, kPurseTopY, party.gold);
    if (party.arrows > 0) purse(kArrowFrame, kArrowX, kPurseBottomY, party.arrows);
    if (party.fire_arrows > 0) purse(kFireFrame, kFireX, kPurseBottomY, party.fire_arrows);

    for (int c = 0; c < kInventoryColumns; ++c)
        lettering.draw_centered_words(kColumnX + c * kColumnStep, kHeaderY, t.get(kHeaders[c]));
    const std::vector<Cell> cells = layout(party.inventory);
    const Font& small = assets_.font("smalfont");
    for (size_t i = 0; i < cells.size(); ++i) {
        const ItemView& it = party.inventory[i];
        const Cell c = cells[i];
        if (c.x < 0) continue;
        if (int(i) == hover_) {
            items.draw(s, pal, kRingFrame, c.x, c.y);
            lettering.draw(kInfoX, kInfoNameY, t.get(it.name_key));
            lettering.draw(kInfoX, kInfoValueY, info_line(it, t));
        }
        if (it.icon.valid()) assets_.sprites(it.icon.sheet).draw(s, pal, it.icon.frame, c.x, c.y);
        if (it.count > 1) {
            small.draw_glyph(s, pal, kTimesFrame, c.x + kCountDx, c.y + kCountDy);
            lettering.draw(c.x + kDigitDx, c.y + kCountDy, std::to_string(it.count));
        }
    }
}

}  // namespace silver::ui

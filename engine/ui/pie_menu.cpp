#include "ui/pie_menu.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "gfx/surface.h"

namespace silver::ui {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Pictures of the sheets (c_items, c_cards, smalfont).
constexpr int kRing = 3, kRingMarked = 4, kGem = 5, kOrbGlow = 12;
constexpr int kCardActive = 0, kCardOther = 2, kCardUnknown = 5, kFirstStar = 6;
constexpr int kTimes = 1, kInfinity = 5;
constexpr int kGreyPortraits = 7;
// Wedge behind the marked slot: palette index 0x1f as in the reference picture. The exe passes 0x1a at rest and fades
// from 0x1f after a click, but its rasterizer (0x452620) is empty in the GOG version, so nothing is drawn there.
constexpr int kWedgeColor = 0x1f;

struct Offset {
    int x, y;
};
constexpr int kMaxPortraits = 4;
// Portraits by number of living heroes, the active one first (exe 0x6c85f8).
constexpr Offset kPortraits[kMaxPortraits][kMaxPortraits] = {
    {{0, 2}},
    {{-4, 4}, {8, -8}},
    {{0, 3}, {8, -3}, {-8, -7}},
    {{0, -8}, {12, 8}, {0, 16}, {-12, 8}},
};

void polar(double degrees, int radius, int* x, int* y) {
    const double a = degrees * kPi / 180;
    // The tiny nudge keeps exact values such as 60 * sin(90) from falling to 59.
    const auto cut = [](double v) { return int(v + (v < 0 ? -1e-6 : 1e-6)); };
    *x = cut(std::sin(a) * radius);
    *y = cut(-std::cos(a) * radius);
}

// Filled wedge: the centre and 18 points on the arc, 45 degrees wide (exe 0x4f44f0, 0x4f2b30).
void draw_wedge(Surface& s, int cx, int cy, int slot, uint32_t color) {
    constexpr int kArc = 18;
    Offset p[kArc + 1] = {{0, 0}};
    int top = 0, bottom = 0;
    for (int i = 0; i < kArc; ++i) {
        polar(slot * 45 - 22.5 + i * 45.0 / (kArc - 1), PieMenu::kWedgeRadius, &p[i + 1].x, &p[i + 1].y);
        top = std::min(top, p[i + 1].y), bottom = std::max(bottom, p[i + 1].y);
    }
    for (int y = top; y <= bottom; ++y) {
        double left = 1e9, right = -1e9;  // convex: one span per line
        for (int i = 0; i <= kArc; ++i) {
            const Offset &a = p[i], &b = p[(i + 1) % (kArc + 1)];
            if (y < std::min(a.y, b.y) || y > std::max(a.y, b.y)) continue;
            const double xa = a.x, xb = a.y == b.y ? b.x : a.x + double(b.x - a.x) * (y - a.y) / (b.y - a.y);
            if (a.y == b.y) left = std::min(left, xa), right = std::max(right, xa);
            left = std::min(left, xb), right = std::max(right, xb);
        }
        const int x0 = int(std::ceil(left)), x1 = int(std::floor(right));
        if (x1 >= x0) s.fill_rect(cx + x0, cy + y, x1 - x0 + 1, 1, color);
    }
}

}  // namespace

PieMenu::PieMenu(const UiAssets& assets) : assets_(assets) {}

bool PieMenu::open(int x, int y) {
    cx_ = std::clamp(x, kMargin, 640 - kMargin);
    cy_ = std::clamp(y, kMargin, 480 - kMargin);
    level_ = Level::Root;
    highlight_ = 0;
    over_center_ = false;
    return cx_ != x || cy_ != y;
}

void PieMenu::enter(PieCategory c) {
    level_ = c == PieCategory::Backpack ? Level::Backpack : Level::Category;
    category_ = c;
}

void PieMenu::enter_backpack(BackpackEntry e) {
    level_ = Level::Category;
    category_ = PieCategory::Backpack;
    entry_ = e;
}

void PieMenu::slot_offset(int i, int radius, int* x, int* y) {
    polar(i * 360.0 / kSlots, radius, x, y);
}

int PieMenu::slot_at(int dx, int dy) {
    if (dx == 0 && dy == 0) return -1;
    double a = std::atan2(double(dx), double(-dy)) * 180 / kPi;  // 0 = up, clockwise
    if (a < 0) a += 360;
    return int((a + 22.5) / 45) % kSlots;
}

Icon PieMenu::category_icon(PieCategory c) {
    switch (c) {
        case PieCategory::Food:
            return {"p_pack", 1};
        case PieCategory::MagicOrbs:
            return {"p_main", 1};
        case PieCategory::Ranged:
            return {"p_main", 2};
        case PieCategory::MagicItems:
            return {"p_main", 3};
        case PieCategory::Backpack:
            return {"p_main", 4};
        case PieCategory::Shields:
            return {"p_main", 5};
        case PieCategory::HandWeapons:
            return {"p_main", 6};
        case PieCategory::Specials:
            return {"p_main", 7};
    }
    return {};
}

int PieMenu::charge_frame(int charge, int max) {
    if (max <= 0 || charge >= max) return -1;
    return int(int64_t(57) * std::max(0, charge) / max);
}

PieMenu::Slots PieMenu::slots(const PartyView& party) const {
    Slots out;
    if (level_ == Level::Root) {
        for (int c = 0; c < kSlots; ++c) {
            Slot& s = out[size_t(c)];
            s.icon = category_icon(PieCategory(c));
            s.submenu = true;
            s.locked =
                party.food_only && PieCategory(c) != PieCategory::Food && PieCategory(c) != PieCategory::Backpack;
            for (const ItemView& it : party.items[size_t(c)])
                if (it.equipped) s.item = &it, s.icon = it.icon;
        }
        return out;
    }
    // Items keep their own slot, the rest (keys, story items) takes the next free one.
    enum class Place { OwnSlot, NextFree };
    const auto place = [&out](const ItemView& it, Place where) {
        size_t at = where == Place::OwnSlot ? size_t(it.slot) % kSlots : 0;
        for (size_t n = 0; n < kSlots; ++n, at = (at + 1) % kSlots) {
            if (out[at].icon.valid()) continue;
            out[at].icon = it.icon, out[at].item = &it;
            return;
        }
    };
    if (level_ == Level::Backpack) {
        const Icon fixed[] = {{"p_main", 0}, {"p_pack", 0}, {"p_pack", 5}};  // inventory, potions, keys
        for (size_t i = 0; i < 3; ++i) {
            out[i].icon = fixed[i], out[i].submenu = true;
            out[i].locked = party.food_only && BackpackEntry(i) != BackpackEntry::Inventory;
        }
        for (const ItemView& it : party.story) place(it, Place::NextFree);
        return out;
    }
    const bool keys = category_ == PieCategory::Backpack && entry_ == BackpackEntry::Keys;
    const std::vector<ItemView>& items = category_ != PieCategory::Backpack ? party.items[size_t(category_)]
                                         : keys                             ? party.keys
                                                                            : party.potions;
    for (const ItemView& it : items) place(it, keys ? Place::NextFree : Place::OwnSlot);
    return out;
}

const ItemView* PieMenu::hovered(const PartyView& party) const {
    const Slot s = slots(party)[size_t(highlight_)];
    return !over_center_ && !s.submenu && s.item && s.item->available ? s.item : nullptr;
}

PieAction PieMenu::update(const UiInput& in, const PartyView& party) {
    PieAction a;
    const int dx = in.mouse_x - cx_, dy = in.mouse_y - cy_;
    const int dist2 = dx * dx + dy * dy;
    over_center_ = dist2 < kCenterDead * kCenterDead;
    const int at = slot_at(dx, dy);  // at the centre itself the last slot stays marked
    if (at >= 0 && at != highlight_) {
        highlight_ = at;
        a.sound = MenuSound::Move;
    }
    if (in.right_pressed || in.key(kKeyEscape)) {
        a.sound = MenuSound::Back;
        if (level_ == Level::Root || (in.right_pressed && dist2 > kCloseRadius * kCloseRadius))
            a.kind = PieAction::Close;
        else if (level_ == Level::Category && category_ == PieCategory::Backpack)
            level_ = Level::Backpack;
        else
            level_ = Level::Root;
        return a;
    }
    if (in.key(kKeyTab) || (in.left_pressed && over_center_)) {
        a.kind = PieAction::CycleHero;
        a.sound = MenuSound::Hero;
        return a;
    }
    if (!in.left_pressed) return a;
    const Slot s = slots(party)[size_t(highlight_)];
    if (s.locked) {
        a.sound = MenuSound::Refused;
    } else if (s.submenu) {
        a.sound = MenuSound::Open;
        if (level_ == Level::Root) {
            enter(PieCategory(highlight_));
        } else if (highlight_ == int(BackpackEntry::Inventory)) {
            a.kind = PieAction::OpenInventory;
            a.sound = MenuSound::None;  // the inventory plays its own (0x4f4810)
        } else {
            enter_backpack(BackpackEntry(highlight_));
        }
    } else if (s.item && s.item->available) {
        a.kind = PieAction::Use;
        a.category = category_;
        a.backpack = category_ == PieCategory::Backpack;
        a.entry = entry_;
        a.item_id = s.item->id;
        a.sound = MenuSound::Used;
    } else {
        a.sound = MenuSound::Refused;
    }
    return a;
}

void PieMenu::draw_slot(Surface& s, const Slot& slot, int i, const HeroView* hero) const {
    const Palette& pal = assets_.palette();
    const SpriteSet& rings = assets_.sprites("c_items");
    const SpriteSet& small = assets_.font("smalfont").sheet();
    int x, y;
    slot_offset(i, kSlotRadius, &x, &y);
    x += cx_, y += cy_;
    const ItemView* it = slot.item;
    const bool marked = i == highlight_ && (slot.submenu || (it && it->available));
    rings.draw(s, pal, marked ? kRingMarked : kRing, x, y);
    if (it && it->glow >= 0) rings.draw_shifted(s, pal, kOrbGlow, x, y, it->glow + (marked ? 3 : 0));
    if (slot.submenu) {
        int sx, sy;
        slot_offset(i, kStarRadius, &sx, &sy);
        assets_.sprites("c_cards").draw(s, pal, kFirstStar + i, cx_ + sx, cy_ + sy);
    }
    if (slot.icon.valid()) {
        const SpriteSet& icons = assets_.sprites(slot.icon.sheet);
        if (slot.locked || (it && !slot.submenu && !it->available))
            icons.draw_dithered(s, pal, slot.icon.frame, x, y);
        else
            icons.draw(s, pal, slot.icon.frame, x, y);
    }
    if (!it) return;
    const int f = it->charge < 0 ? -1 : charge_frame(it->charge, it->charge_max);
    if (f >= 0) assets_.sprites("piepower").draw(s, pal, f, x, y);
    if (it->count > 1 && !slot.submenu) {
        small.draw(s, pal, kTimes, x + 8, y + 12);
        int cx = x + 14;
        for (const char c : std::to_string(it->count)) small.draw(s, pal, uint8_t(c), cx, y + 12), cx += 6;
    }
    if (it->level >= 1 && it->level <= 3) small.draw(s, pal, 1 + it->level, x + 14, y + 12);
    if (it->equipped && it->shows_shots && hero) {  // shots this companion may fire on its own (F5 to F8)
        if (hero->shots < 0) {
            small.draw(s, pal, kInfinity, x - 10, y - 14);
        } else {
            small.draw(s, pal, kTimes, x - 14, y - 14);
            small.draw(s, pal, '0' + std::min(hero->shots, 9), x - 8, y - 14);
        }
    }
    if (it->equipped && !slot.submenu) {
        int gx, gy;
        slot_offset(i, kGemRadius, &gx, &gy);
        rings.draw(s, pal, kGem, cx_ + gx, cy_ + gy);
    }
}

void PieMenu::draw_heroes(Surface& s, const PartyView& party) const {
    if (party.heroes.empty()) return;
    const Palette& pal = assets_.palette();
    const SpriteSet& cards = assets_.sprites("c_cards");
    const size_t active = size_t(std::clamp(party.current, 0, int(party.heroes.size()) - 1));
    std::vector<const HeroView*> order = {&party.heroes[active]};  // the active hero, then the others living
    for (size_t i = 0; i < party.heroes.size() && order.size() < kMaxPortraits; ++i)
        if (i != active && party.heroes[i].hp > 0) order.push_back(&party.heroes[i]);
    const Offset* at = kPortraits[order.size() - 1];
    for (size_t i = 1; i < order.size(); ++i) {
        const int x = cx_ + at[i].x, y = cy_ + at[i].y, portrait = order[i]->portrait;
        cards.draw(s, pal, kCardOther, x, y);
        if (portrait >= 0 && portrait < kGreyPortraits)
            assets_.sprites("c_gports").draw(s, pal, portrait, x, y);
        else
            cards.draw(s, pal, kCardUnknown, x, y);
    }
    const HeroView& h = *order[0];
    const int x = cx_ + at[0].x, y = cy_ + at[0].y;
    assets_.sprites("c_ports").draw(s, pal, h.portrait, x, y);
    cards.draw(s, pal, kCardActive, x, y);
    // "current/maximum", 6 pixels per digit: life in the white digits, magic in the blue ones 0x26 pictures earlier.
    const SpriteSet& small = assets_.font("smalfont").sheet();
    const auto number = [&](int value, int max, int ny, int shift) {
        const std::string t = std::to_string(std::max(0, value)) + "/" + std::to_string(max);
        int nx = x + 3 - int(t.size()) * 3;
        for (const char c : t) small.draw(s, pal, uint8_t(c) - shift, nx, ny), nx += 6;
    };
    number(h.hp, h.hp_max, y - 25, 0);
    number(h.mp, h.mp_max, y + 26, 0x26);
}

void PieMenu::draw(Surface& s, const PartyView& party) const {
    draw_wedge(s, cx_, cy_, highlight_, assets_.palette().color(kWedgeColor));
    const Slots all = slots(party);
    const bool known = party.current >= 0 && size_t(party.current) < party.heroes.size();
    for (int i = 0; i < kSlots; ++i)
        draw_slot(s, all[size_t(i)], i, known ? &party.heroes[size_t(party.current)] : nullptr);
    draw_heroes(s, party);
}

}  // namespace silver::ui

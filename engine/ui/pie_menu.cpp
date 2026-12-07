#include "ui/pie_menu.h"

#include <algorithm>
#include <cmath>

#include "gfx/surface.h"
#include "ui/hud.h"
#include "ui/sprite_anim.h"

namespace silver::ui {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kMinRadius = 84;
constexpr int kCenterDead = 28;  // innerhalb dieses Abstands ist die Mitte gemeint

int radius_for(int n) {
    return std::max(kMinRadius, int(n * 50 / (2 * kPi)));
}

}  // namespace

PieMenu::PieMenu(const UiAssets& assets) : assets_(assets) {}

void PieMenu::open() {
    level_ = Level::Root;
    highlight_ = -1;
}

void PieMenu::enter(PieCategory c) {
    if (c == PieCategory::Backpack) {
        level_ = Level::Backpack;
        category_ = c;
        highlight_ = -1;
        return;
    }
    level_ = Level::Category;
    category_ = c;
    highlight_ = -1;
}

void PieMenu::enter_backpack(BackpackEntry e) {
    level_ = Level::Category;
    category_ = PieCategory::Backpack;
    entry_ = e;
    highlight_ = -1;
}

void PieMenu::slot_position(int i, int n, int* x, int* y) {
    const double a = -kPi / 2 + 2 * kPi * i / std::max(1, n);  // ab oben im Uhrzeigersinn
    const int r = radius_for(n);
    *x = kCenterX + int(std::lround(std::cos(a) * r));
    *y = kCenterY + int(std::lround(std::sin(a) * r));
}

int PieMenu::slot_at(int n, int mx, int my) {
    if (n <= 0) return -1;
    const double dx = mx - kCenterX, dy = my - kCenterY;
    if (dx * dx + dy * dy < kCenterDead * kCenterDead) return -1;
    if (dx * dx + dy * dy > double(radius_for(n) + 40) * (radius_for(n) + 40)) return -1;
    double a = std::atan2(dy, dx) + kPi / 2;  // 0 = oben
    if (a < 0) a += 2 * kPi;
    const double sector = 2 * kPi / n;
    return int(std::floor((a + sector / 2) / sector)) % n;
}

Icon PieMenu::category_icon(PieCategory c) {
    switch (c) {
        case PieCategory::HandWeapons:
            return {"p_main", 17};
        case PieCategory::Ranged:
            return {"p_main", 2};
        case PieCategory::MagicOrbs:
            return {"p_main", 1};
        case PieCategory::MagicItems:
            return {"p_main", 3};
        case PieCategory::Shields:
            return {"p_main", 5};
        case PieCategory::Specials:
            return {"p_main", 7};
        case PieCategory::Food:
            return {"p_pack", 1};
        case PieCategory::Backpack:
            return {"p_main", 4};
    }
    return {};
}

const char* PieMenu::category_key(PieCategory c) {
    switch (c) {
        case PieCategory::HandWeapons:
            return "SWORDS";
        case PieCategory::Ranged:
            return "RANGED";
        case PieCategory::MagicOrbs:
            return "INV_ORBS";
        case PieCategory::MagicItems:
            return "MAGICAL";
        case PieCategory::Shields:
            return "SHIELDS";
        case PieCategory::Specials:
            return "SPECIALS";
        case PieCategory::Food:
            return "FOOD";
        case PieCategory::Backpack:
            return "BACKPACK";
    }
    return "";
}

std::vector<PieMenu::Slot> PieMenu::slots(const PartyView& party) const {
    std::vector<Slot> out;
    if (level_ == Level::Root) {
        for (int c = 0; c < kPieCategories; ++c) {
            Slot s;
            s.icon = category_icon(PieCategory(c));
            s.key = category_key(PieCategory(c));
            s.index = c;
            out.push_back(s);
        }
        return out;
    }
    if (level_ == Level::Backpack) {
        const std::pair<Icon, const char*> fixed[] = {
            {{"p_main", 0}, "INVENT"}, {{"p_pack", 0}, "POTIONS"}, {{"p_pack", 5}, "KEYS"}};
        for (int i = 0; i < 3; ++i) out.push_back(Slot{fixed[i].first, nullptr, fixed[i].second, i});
        // fünf Plätze für Story-Gegenstände (Handbuch S. 12)
        for (int i = 0; i < 5; ++i) {
            Slot s;
            s.index = 3 + i;
            if (size_t(i) < party.story.size()) {
                s.item = &party.story[size_t(i)];
                s.icon = s.item->icon;
                s.key = s.item->name_key;
            }
            out.push_back(s);
        }
        return out;
    }
    const std::vector<ItemView>* items = &party.items[size_t(category_)];
    if (category_ == PieCategory::Backpack) items = entry_ == BackpackEntry::Keys ? &party.keys : &party.potions;
    for (size_t i = 0; i < items->size(); ++i) {
        const ItemView& it = (*items)[i];
        out.push_back(Slot{it.icon, &it, it.name_key, int(i)});
    }
    return out;
}

PieAction PieMenu::update(const UiInput& in, const PartyView& party) {
    PieAction a;
    std::vector<Slot> sl = slots(party);
    highlight_ = slot_at(int(sl.size()), in.mouse_x, in.mouse_y);
    const double dx = in.mouse_x - kCenterX, dy = in.mouse_y - kCenterY;
    const bool center = dx * dx + dy * dy < kCenterDead * kCenterDead;
    if (in.right_pressed || in.key(kKeyEscape)) {
        if (level_ == Level::Root) {
            a.kind = PieAction::Close;
        } else if (level_ == Level::Category && category_ == PieCategory::Backpack) {
            level_ = Level::Backpack;
            highlight_ = -1;
        } else {
            open();
        }
        return a;
    }
    if (in.key(kKeyTab)) return PieAction{PieAction::CycleHero};
    if (!in.left_pressed) return a;
    if (center) return PieAction{PieAction::CycleHero};
    if (highlight_ < 0) return a;
    const Slot& s = sl[size_t(highlight_)];
    if (level_ == Level::Root) {
        enter(PieCategory(s.index));
    } else if (level_ == Level::Backpack) {
        if (s.index == int(BackpackEntry::Inventory)) {
            a.kind = PieAction::OpenInventory;
        } else if (s.index < 3) {
            enter_backpack(BackpackEntry(s.index));
        } else if (s.item) {
            a.kind = PieAction::Use;
            a.category = PieCategory::Backpack;
            a.backpack = true;
            a.item_id = s.item->id;
        }
    } else if (s.item) {
        a.kind = PieAction::Use;
        a.category = category_;
        a.backpack = category_ == PieCategory::Backpack;
        a.entry = entry_;
        a.item_id = s.item->id;
    }
    return a;
}

void PieMenu::draw(Surface& s, const PartyView& party, double seconds) const {
    const Palette& pal = assets_.palette();
    shade_rect(s, Rect{0, 0, s.width(), s.height()}, 0, 120);
    const SpriteSet& rings = assets_.sprites("c_items");
    const SpriteSet& power = assets_.sprites("piepower");
    const Font& small = assets_.font("smalfont");
    const Font& med = assets_.font("medfont");
    const Font& sys = assets_.font("systfont");
    const std::vector<Slot> sl = slots(party);
    const int n = int(sl.size());
    for (int i = 0; i < n; ++i) {
        int x, y;
        slot_position(i, n, &x, &y);
        const Slot& slot = sl[size_t(i)];
        rings.draw(s, pal, i == highlight_ ? 4 : 3, x, y);
        if (slot.icon.valid()) assets_.sprites(slot.icon.sheet).draw(s, pal, slot.icon.frame, x, y);
        if (!slot.item) continue;
        const ItemView& it = *slot.item;
        if (it.charge >= 0) {
            const int f = std::clamp(56 - it.charge * 56 / 100, 0, 56);
            power.draw(s, pal, f, x, y);
        }
        if (it.equipped) rings.draw(s, pal, 7, x + 17, y - 17);
        if (it.count >= 0) {
            std::string c = std::to_string(it.count);
            small.draw(s, pal, x + 19 - small.text_width(c), y + 10, c);
        }
        if (it.shots >= 0) small.draw(s, pal, x - 18, y - 22, std::to_string(it.shots));
        if (it.level >= 1 && it.level <= 3) small.draw_glyph(s, pal, 1 + it.level, x + 14, y + 15);
    }
    // Mitte: Held mit Leben (weiß) und Magie (blau)
    if (!party.heroes.empty()) {
        const HeroView& h = party.heroes[size_t(std::clamp(party.current, 0, int(party.heroes.size()) - 1))];
        assets_.sprites("c_ports").draw(s, pal, h.portrait, kCenterX, kCenterY);
        std::string hp = std::to_string(std::max(0, h.hp)), mp = std::to_string(std::max(0, h.mp));
        med.draw(s, pal, kCenterX - med.text_width(hp) / 2, kCenterY - 30 - med.line_height(), hp, 0);
        med.draw(s, pal, kCenterX - med.text_width(mp) / 2, kCenterY + 18, mp, 4);
        if (h.orb >= 0 && h.orb < 8) {
            const SpriteSet& orb = assets_.sprites(kOrbs[h.orb].sheet);
            SpriteAnimPlayer p(orb.sheet().anims.at(0), orb.size());
            p.set_time(seconds);
            orb.draw(s, pal, p.frame(), kCenterX + 22, kCenterY - 10);
        }
    }
    // Name des Feldes unter der Maus, sonst des Untermenüs
    std::string label;
    if (highlight_ >= 0 && !sl[size_t(highlight_)].key.empty())
        label = assets_.strings().get(sl[size_t(highlight_)].key);
    else if (level_ != Level::Root)
        label = assets_.strings().get(category_key(category_));
    if (!label.empty()) {
        const int ly = kCenterY + radius_for(n) + 30;
        sys.draw(s, assets_.text_palette(TextColor::Grey), kCenterX - sys.text_width(label) / 2, ly, label);
    }
}

}  // namespace silver::ui

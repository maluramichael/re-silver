#pragma once
#include <array>

#include "ui/ui_assets.h"
#include "ui/ui_input.h"
#include "ui/ui_state.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Sounds of the menu, number in sound set 0 (sound/sfxdefs.sct), proven in the exe (calls of 0x502cb0).
enum class PieSound : int { None = 0, Open = 0x60, Back = 0x61, Move = 0x62, Used = 0x63, Hero = 0x65, Refused = 0x66 };

struct PieAction {
    enum Kind { None, Close, Use, OpenInventory, CycleHero };
    Kind kind = None;
    PieCategory category = PieCategory::Food;
    bool backpack = false;  // Use from the backpack (potions, keys, story items)
    BackpackEntry entry = BackpackEntry::Potions;
    int item_id = 0;  // ItemView::id
    PieSound sound = PieSound::None;
};

// Ring menu (manual p. 10 to 13), built like the original (exe GOG 1.23, input 0x4f4d90, drawing 0x4f2bd0, geometry
// 0x4f44f0; docs/module-oberflaeche.md). Always eight slots around the point where it was opened. The direction of the
// mouse marks a slot, at any distance. Left enters a submenu or uses the item, right goes back, far outside it closes.
// A star outside a slot means: a submenu lies behind it.
class PieMenu {
public:
    enum class Level { Root, Category, Backpack };

    static constexpr int kSlots = 8;
    static constexpr int kSlotRadius = 60, kStarRadius = 82, kGemRadius = 40, kWedgeRadius = 80;
    static constexpr int kCenterDead = 24;   // closer to the centre a click means the hero
    static constexpr int kCloseRadius = 90;  // a right click farther out closes the whole menu
    static constexpr int kMargin = 100;      // the centre keeps this distance to the edges of 640 x 480

    explicit PieMenu(const UiAssets& assets);

    // True when the centre is not x, y, then the pointer has to follow it (the exe moves it always, 0x4f6020).
    bool open(int x, int y);
    int center_x() const { return cx_; }
    int center_y() const { return cy_; }
    Level level() const { return level_; }
    PieCategory category() const { return category_; }
    BackpackEntry backpack_entry() const { return entry_; }
    void enter(PieCategory c);
    void enter_backpack(BackpackEntry e);
    int highlighted() const { return highlight_; }
    bool over_center() const { return over_center_; }  // the pointer shows the winged figure (mouse.spr 14)
    // Item under the mouse that this hero can use; its picture and name appear at the top right.
    const ItemView* hovered(const PartyView& party) const;

    PieAction update(const UiInput& in, const PartyView& party);
    void draw(Surface& s, const PartyView& party) const;

    // Offset from the centre for slot i at a radius, truncated toward zero like the original.
    static void slot_offset(int i, int radius, int* x, int* y);
    // Slot in the direction (dx, dy), -1 at the centre itself.
    static int slot_at(int dx, int dy);
    static Icon category_icon(PieCategory c);
    // Picture of piepower.spr for a charge: 0 empty (dark ring) up to 56, -1 when full (no overlay).
    static int charge_frame(int charge, int max);

private:
    struct Slot {
        Icon icon;                       // picture of the submenu or item, invalid: empty slot
        const ItemView* item = nullptr;  // item, or the equipped one of the submenu
        bool submenu = false;
        bool locked = false;  // submenu a transformed hero cannot open: dithered, a click is refused
    };
    using Slots = std::array<Slot, kSlots>;
    Slots slots(const PartyView& party) const;
    void draw_slot(Surface& s, const Slot& slot, int i, const HeroView* hero) const;
    void draw_heroes(Surface& s, const PartyView& party) const;

    const UiAssets& assets_;
    Level level_ = Level::Root;
    PieCategory category_ = PieCategory::Food;
    BackpackEntry entry_ = BackpackEntry::Potions;
    int cx_ = 320, cy_ = 240;
    int highlight_ = 0;  // the original always has one slot marked
    bool over_center_ = false;
};

}  // namespace silver::ui

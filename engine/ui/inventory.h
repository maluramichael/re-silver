#pragma once
#include "ui/ui_assets.h"
#include "ui/ui_input.h"
#include "ui/ui_state.h"

namespace silver {
class Surface;
}

namespace silver::ui {

struct InventoryAction {
    enum Kind { None, Close, CycleHero, OpenMap };
    Kind kind = None;
};

// Inventarfenster (Handbuch S. 12): alle Gegenstände der Gruppe, die Werte des gewählten Helden, Gold und Pfeile.
// Beschriftungen aus global.eng (INVENT, LEVEL, H_POINTS, MAGIC, STRENGTH, DEXT, R_SKILL, CONST, WISDOM, A_CLASS,
// GOLD, ARROWS, MAP). Gegenstände als Raster der kleinen Bilder (c_weapon, c_potion, c_food, c_shield, ...),
// Gold c_items 2, Pfeile c_items 0. Aufbau und Lage: eigene Wahl (vermutet), ein Bild des Originals fehlt.
class InventoryWindow {
public:
    explicit InventoryWindow(const UiAssets& assets);

    static constexpr Rect kFrame{40, 40, 560, 400};
    // Zelle des Gegenstandsrasters unter der Maus (-1 keine).
    int item_at(int x, int y, size_t count) const;
    int hovered() const { return hover_; }

    InventoryAction update(const UiInput& in, const PartyView& party);
    void draw(Surface& s, const PartyView& party) const;

private:
    Rect cell(int i) const;

    const UiAssets& assets_;
    int hover_ = -1;
};

}  // namespace silver::ui

#pragma once
#include <vector>

#include "ui/menu_sound.h"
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
    MenuSound sound = MenuSound::None;
};

// Inventarfenster wie im Original (Handbuch S. 12, Exe 0x4f4810; docs/module-oberflaeche.md): die Szene dahinter in
// der Graurampe, oben Porträt und Werte des Helden (0x4f25c0) und rechts Karte, Gold, Pfeile, Brandpfeile
// (0x4f2980), darunter zehn Spalten wie die Untermenüs des Kreismenüs (0x4f23b0). Beschriftungen aus global.eng,
// Schrift smalfont mit fester Schrittweite. Linksklick auf die Werte wechselt den Helden, auf die Karte öffnet sie,
// Rechtsklick und Escape schließen. Benutzen und Ziehen der Gegenstände kommen von der Aufrufseite.
class InventoryWindow {
public:
    explicit InventoryWindow(const UiAssets& assets);

    // Rahmen des Originals (Argumente der Zeichenaufrufe in 0x4f25c0, 0x4f2980, 0x4f5b70).
    static constexpr Rect kStatsFrame{0, 0, 536, 96};
    static constexpr Rect kPurseFrame{537, 0, 103, 96};
    static constexpr Rect kItemsFrame{0, 98, 640, 382};

    struct Cell {
        int x = -1, y = -1;  // Mitte des Gegenstandsbilds
    };
    // Lage je Gegenstand (parallel zu items): Spalte aus ItemView::column, darin ohne Lücken nach Platz und Kennung.
    static std::vector<Cell> layout(const std::vector<ItemView>& items);
    // Index des Gegenstands unter der Maus (-1 keiner).
    int item_at(int x, int y, const PartyView& party) const;

    // Sound of opening (0x4f4810).
    static constexpr MenuSound kOpenSound = MenuSound::Open;
    InventoryAction update(const UiInput& in, const PartyView& party);
    // white: Summe r+g+b der hellsten Farbe der Raumpalette (danach entfärbt das Original, 0x49e760).
    void draw(Surface& s, const PartyView& party, int white = 765) const;
    // Grauindex 1 bis 15 für eine Helligkeit r+g+b.
    static int grey_index(int sum, int white) { return sum >= white ? 15 : sum * 15 / (white + 1) + 1; }
    // Second line below the name of the item under the mouse, empty: none (0x4f3be0).
    static std::string info_line(const ItemView& item, const UiStrings& texts);
    int cursor_kind() const { return cursor_; }  // Bild in mouse.spr

private:
    // Sound when the mouse reaches another item or the map (0x4eaa30): once per target, without a pause.
    MenuSound hover_sound(const PartyView& party);

    const UiAssets& assets_;
    int hover_ = -1;
    bool hover_map_ = false;
    int sounded_ = 0;  // target that already had its sound: place of the item or kMapTarget, 0 none
    int cursor_ = 0;
};

}  // namespace silver::ui

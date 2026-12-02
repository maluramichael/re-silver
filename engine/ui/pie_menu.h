#pragma once
#include <vector>

#include "ui/ui_assets.h"
#include "ui/ui_input.h"
#include "ui/ui_state.h"

namespace silver {
class Surface;
}

namespace silver::ui {

struct PieAction {
    enum Kind { None, Close, Use, OpenInventory, CycleHero };
    Kind kind = None;
    PieCategory category = PieCategory::HandWeapons;
    bool backpack = false;               // Use aus dem Rucksack (Tränke, Schlüssel, Story)
    BackpackEntry entry = BackpackEntry::Potions;
    int item_id = 0;                     // ItemView::id
};

// Kreismenü (Handbuch S. 10 bis 13), das Inventar und die Ausrüstung von Silver. Rechte Taste öffnet es (macht die
// Spiellogik), die Maus wählt nach ihrem Winkel um die Mitte ein Feld, links betritt ein Untermenü oder benutzt,
// rechts geht zurück oder schließt. Mitte: Porträt des Helden (Klick wechselt), Leben in weißen und Magie in
// blauen Zahlen (medfont.spr). Felder: Ring c_items.spr 3 (4 hervorgehoben), darin das Bild (p_main, p_pack,
// p_misc), grüner Edelstein c_items 7 bei Ausgerüstetem, Ladering piepower.spr (Bild 0 voll bis 56 leer), Zahl
// unten rechts (smalfont), Stufe einer Kugel als römische Ziffer (smalfont Bilder 2 bis 4).
// Die Bildzuordnung der Untermenüs ist nach Ansicht und Handbuchbildern gewählt (vermutet), ebenso Radius und Lage.
class PieMenu {
public:
    enum class Level { Root, Category, Backpack };

    explicit PieMenu(const UiAssets& assets);

    void open();
    Level level() const { return level_; }
    PieCategory category() const { return category_; }
    BackpackEntry backpack_entry() const { return entry_; }
    void enter(PieCategory c);
    void enter_backpack(BackpackEntry e);
    int highlighted() const { return highlight_; }

    PieAction update(const UiInput& in, const PartyView& party);
    void draw(Surface& s, const PartyView& party, double seconds) const;

    // Lage von Feld i bei n Feldern (Mitte), und welches Feld eine Mausposition wählt (-1 Mitte oder keins).
    static constexpr int kCenterX = 320, kCenterY = 230;
    static void slot_position(int i, int n, int* x, int* y);
    static int slot_at(int n, int mx, int my);
    static Icon category_icon(PieCategory c);
    static const char* category_key(PieCategory c);

private:
    struct Slot {
        Icon icon;
        const ItemView* item = nullptr;
        std::string key;
        int index = 0;
    };
    std::vector<Slot> slots(const PartyView& party) const;

    const UiAssets& assets_;
    Level level_ = Level::Root;
    PieCategory category_ = PieCategory::HandWeapons;
    BackpackEntry entry_ = BackpackEntry::Potions;
    int highlight_ = -1;
};

}  // namespace silver::ui

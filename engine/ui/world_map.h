#pragma once
#include <string>
#include <vector>

#include "assets/image.h"
#include "assets/script.h"
#include "ui/ui_assets.h"
#include "ui/ui_input.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Kartenort aus levels/map.sct. Datenabschnitt: 29 Datensätze zu je 9 Wörtern, abgeschlossen mit -1 (belegt,
// tests/test_script.cpp und tests/test_ui.cpp):
//   0 Gebiet (Zeiger auf Zeichenkette), 1 Raum, 2 Zahl 0 bis 3, 3 Name (Schlüssel in global.eng), 4 immer 0,
//   5 x, 6 y, 7 und 8 immer 0.
// x/y sind Pixel im Kartenbild levels/jarrah.raw (960x720): belegt, weil alle 29 Orte im Bild auf der Insel
// ihres Gebiets liegen (Bildbeleg ui-karte-alle-orte.png) und alle in 960x720 fallen (Test). Wort 2 ist offen
// (vermutet: Eintrittspunkt im Raum oder Lage der Beschriftung).
struct MapLocation {
    std::string area, room, name_key;
    int entry = 0;
    int x = 0, y = 0;
};
std::vector<MapLocation> parse_map_locations(const ScriptFile& map);

struct MapAction {
    enum Kind { None, Close, Travel };
    Kind kind = None;
    int location = -1;  // Index in locations()
};

// Weltkarte (Handbuch S. 12: "move the mouse pointer over the name of a location to highlight it. Press the left
// mouse button to travel there"; Taste M). Nur besuchte Orte werden gezeigt. Beschriftung in mapfont.spr über dem
// Punkt (Lage vermutet), hervorgehoben in Rot (vermutet). Das Bild ist größer als der Schirm: die Pfeiltasten
// rollen.
class WorldMap {
public:
    explicit WorldMap(const UiAssets& assets);

    const std::vector<MapLocation>& locations() const { return locations_; }
    void set_visited(std::vector<bool> visited);  // je Ort; leer = alle sichtbar
    void set_scroll(int x, int y);
    int scroll_x() const { return sx_; }
    int scroll_y() const { return sy_; }
    // Ort, dessen Beschriftung unter der Bildschirmposition liegt (-1 keiner).
    int location_at(int x, int y) const;
    Rect label_rect(int i) const;  // in Kartenpixeln

    void set_close_key(int vk) { close_key_ = vk; }  // Taste, die die Karte auch schließt (Vorgabe M)
    MapAction update(const UiInput& in);
    void draw(Surface& s) const;

private:
    bool visible(int i) const { return visited_.empty() || (size_t(i) < visited_.size() && visited_[size_t(i)]); }

    const UiAssets& assets_;
    RawImage map_;
    std::vector<MapLocation> locations_;
    std::vector<bool> visited_;
    int sx_ = 0, sy_ = 0;
    int hover_ = -1;
    int close_key_ = 'M';
};

}  // namespace silver::ui

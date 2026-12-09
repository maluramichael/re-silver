#pragma once
#include <string>
#include <vector>

#include "re/menu.h"
#include "ui/ui_input.h"

namespace silver::game {

// Trefferflächen des internen Menüs. re::menu::Menu kennt die Zeilengeometrie nur in draw; hier wird dieselbe draw
// in einen Mitschnitt gemalt (erste Fläche: Fenster, die ersten Texte: Reiter, danach je Zeile Beschriftung und Wert)
// und daraus abgeleitet, wo Reiter und Zeilen liegen. Ändert das Gerüst die Maße, folgen die Flächen von selbst,
// solange die Reihenfolge der Aufrufe bleibt (Test menu_mouse_geometry gegen das echte Zeichnen).
struct MenuGeometry {
    ui::Rect panel;
    std::vector<ui::Rect> tabs;  // je sichtbarem Reiter, auch die Lücke bis zum nächsten
    std::vector<ui::Rect> rows;  // je Zeile des gewählten Reiters, über die ganze Breite des Fensters
};

// Fläche, auf der Menu::draw zeichnet: Größe w x h und Maßstab.
struct MenuArea {
    int w = 640, h = 480, scale = 1;
};

// `metrics`: Maße der Schrift (ui::make_measure_canvas). Ein geschlossenes Menü ergibt leere Flächen.
MenuGeometry measure_menu(const re::menu::Menu& menu, const re::menu::Canvas& metrics, const MenuArea& area);

// Für das Log (Rauchlauf tools/menu-smoke.py): "Fenster x,y,w,h Reiter x,y,w,h;... Zeilen x,y,w,h;...".
std::string geometry_text(const MenuGeometry& g);

struct MenuHit {
    enum class Area { Outside, Panel, Tab, Row };
    Area area = Area::Outside;
    int index = -1;           // Tab oder Zeile
    bool right_half = false;  // in der rechten Hälfte des Fensters (Zahlenzeilen: nächster Wert)
};
MenuHit hit_test(const MenuGeometry& g, int x, int y);

}  // namespace silver::game

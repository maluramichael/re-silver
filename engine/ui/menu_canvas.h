#pragma once
#include "re/menu.h"
#include "ui/ui_assets.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Zeichenfläche für das interne Menü (re/menu.h, docs/module-ablauf.md) auf einem Surface mit der Spielschrift:
// Rechtecke als halbdurchsichtige Flächen (shade_rect), Text mit font.spr und den Paletten, die auch das Spielmenü
// nimmt (Grau normal, Braun für die gewählte Zeile, Violett für Gedämpftes). Menu::draw wählt Farben als ARGB; die
// Zuordnung zur Palette steht in menu_palette_for. `scale` ist der Maßstab, mit dem Menu::draw ruft: char_h wird so
// gesetzt, dass eine Zeile die Höhe der Schrift plus zwei Pixel hat, auch wenn Menu::draw sie mit `scale` malnimmt.
re::menu::Canvas make_menu_canvas(Surface& s, const UiAssets& assets, int scale);

// Nur die Maße: text_width und char_h wie make_menu_canvas, fill und text zeichnen nichts. Damit lässt sich Menu::draw
// aufzeichnen (game/menu_hits.h), ohne ein Bild zu haben.
re::menu::Canvas make_measure_canvas(const UiAssets& assets, int scale);

// Palette zu einer Farbe von Menu::draw: fast Weiß und Gelb (gewählt) braun hervorgehoben, helles Grau normal, dunkles
// Grau (nicht gewählter Reiter) gedämpft.
const Palette& menu_palette_for(const UiAssets& assets, std::uint32_t argb);

}  // namespace silver::ui

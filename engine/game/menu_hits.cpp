#include "game/menu_hits.h"

#include <string>

namespace silver::game {

namespace {

struct RecordedText {
    int x, y, width;
};

// Was Menu::draw gezeichnet hat: die erste Fläche (das Fenster) und alle Texte der Reihe nach.
struct Recording {
    bool have_panel = false;
    ui::Rect panel;
    std::vector<RecordedText> texts;
};

Recording record_draw(const re::menu::Menu& menu, const re::menu::Canvas& metrics, const MenuArea& area) {
    Recording r;
    re::menu::Canvas rec = metrics;
    rec.fill = [&r](int x, int y, int fw, int fh, std::uint32_t) {
        if (!r.have_panel) r.panel = ui::Rect{x, y, fw, fh};
        r.have_panel = true;
    };
    rec.text = [&r, &metrics](int x, int y, const std::string& text, std::uint32_t) {
        r.texts.push_back({x, y, metrics.text_width(text)});
    };
    menu.draw(rec, area.w, area.h, area.scale);
    return r;
}

}  // namespace

MenuGeometry measure_menu(const re::menu::Menu& menu, const re::menu::Canvas& metrics, const MenuArea& area) {
    const Recording rec = record_draw(menu, metrics, area);
    MenuGeometry g;
    if (!rec.have_panel) return g;
    const std::vector<RecordedText>& texts = rec.texts;
    const int line = (metrics.char_h + 2) * area.scale;
    const size_t tab_count = menu.tabs().size();
    const size_t row_count = menu.rows().size();
    if (texts.size() < tab_count + 2 * row_count) return g;  // das Gerüst zeichnet anders als gedacht
    g.panel = rec.panel;
    const int pad = tab_count ? texts[0].x - g.panel.x : 0;
    for (size_t i = 0; i < tab_count; ++i)
        g.tabs.push_back(ui::Rect{texts[i].x, texts[i].y, texts[i].width + pad, line});
    for (size_t i = 0; i < row_count; ++i)
        g.rows.push_back(ui::Rect{g.panel.x, texts[tab_count + 2 * i].y, g.panel.w, line});
    return g;
}

namespace {

std::string rect_text(const ui::Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + "," + std::to_string(r.w) + "," + std::to_string(r.h);
}

}  // namespace

std::string geometry_text(const MenuGeometry& g) {
    std::string text = "Fenster " + rect_text(g.panel) + " Reiter";
    for (const ui::Rect& r : g.tabs) text += " " + rect_text(r);
    text += " Zeilen";
    for (const ui::Rect& r : g.rows) text += " " + rect_text(r);
    return text;
}

MenuHit hit_test(const MenuGeometry& g, int x, int y) {
    MenuHit hit;
    if (!g.panel.contains(x, y)) return hit;
    hit.area = MenuHit::Area::Panel;
    hit.right_half = x >= g.panel.x + g.panel.w / 2;
    for (size_t i = 0; i < g.tabs.size(); ++i)
        if (g.tabs[i].contains(x, y)) {
            hit.area = MenuHit::Area::Tab, hit.index = static_cast<int>(i);
            return hit;
        }
    for (size_t i = 0; i < g.rows.size(); ++i)
        if (g.rows[i].contains(x, y)) {
            hit.area = MenuHit::Area::Row, hit.index = static_cast<int>(i);
            return hit;
        }
    return hit;
}

}  // namespace silver::game

// Maus im internen Menü (engine/game/internal_menu; docs/module-ablauf.md), unsichtbar: Eingabe über
// InputFrame, die Trefferflächen gegen das Zeichnen von Menu::draw und gegen echte Pixel. Filter: menu_mouse_
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/internal_menu.h"
#include "game/settings.h"
#include "game/settings_menu.h"
#include "gfx/surface.h"
#include "re/menu.h"
#include "ui/menu_canvas.h"
#include "ui/ui_assets.h"
#include "ui/ui_input.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

using re::menu::Nav;

constexpr int kF10 = 0x79;
constexpr int kScreenW = 640, kScreenH = 480, kMenuScale = 3;

enum class Button { Left, Right };

InputFrame mouse_frame(int x, int y) {
    InputFrame f;
    f.ui.mouse_x = x, f.ui.mouse_y = y;
    return f;
}

InputFrame press(int x, int y, Button b) {
    InputFrame f = mouse_frame(x, y);
    (b == Button::Left ? f.ui.left_pressed : f.ui.right_pressed) = true;
    (b == Button::Left ? f.ui.left_down : f.ui.right_down) = true;
    return f;
}

InputFrame key(int vk) {
    InputFrame f;
    f.ui.key_pressed[vk] = true;
    return f;
}

int bottom(const re::menu::Rect& r) {
    return r.y + r.h;
}
int cx(const re::menu::Rect& r) {
    return r.x + r.w / 2;
}
int cy(const re::menu::Rect& r) {
    return r.y + r.h / 2;
}
// Linke und rechte Hälfte einer Zeile (Zahlenzeilen).
int left_x(const re::menu::Rect& r) {
    return r.x + r.w / 4;
}
int right_x(const re::menu::Rect& r) {
    return r.x + r.w * 3 / 4;
}

// Ein offenes Menü mit Schriftmaßen, bedient nur über InputFrame.
struct Rig {
    GameData data;
    ui::UiAssets assets;
    InternalMenu menu;
    Settings settings;
    MenuContext ctx;

    explicit Rig(const std::string& dir) : data(dir), assets(data) {
        menu.set_assets(assets);
        menu.update(key(kF10), settings, ctx);
    }
    InternalMenu::Result send(const InputFrame& f) { return menu.update(f, settings, ctx); }
    InternalMenu::Result click_at(int x, int y, Button b = Button::Left) { return send(press(x, y, b)); }
    InternalMenu::Result click(const re::menu::Rect& r, Button b = Button::Left) { return click_at(cx(r), cy(r), b); }
    re::menu::Layout geometry() const { return menu.geometry(kScreenW, kScreenH); }
    re::menu::Rect row(int n) const { return geometry().rows[static_cast<size_t>(n)]; }
    void to_tab(int tab) { click(geometry().tabs[static_cast<size_t>(tab)]); }
    Surface drawn(const Surface& base) const {
        Surface s = base;
        menu.draw(s, assets);
        return s;
    }
};

struct RecordedText {
    int x, y;
};

// Was Menu::draw mit dem echten Zeichenstift tut: erste Fläche, dann die Texte. Ein zweites Menü derselben Tabelle in
// demselben Reiter, denn InternalMenu zeigt seines nicht her.
struct Recording {
    re::menu::Rect panel;
    std::vector<RecordedText> texts;
};

Recording record_real_draw(const re::menu::Menu& menu, const ui::UiAssets& assets) {
    Surface dummy(kScreenW, kScreenH);
    Recording rec;
    bool have_panel = false;
    re::menu::Canvas c = ui::make_menu_canvas(dummy, assets, kMenuScale);
    c.fill = [&](int x, int y, int w, int h, std::uint32_t) {
        if (!have_panel) rec.panel = re::menu::Rect{x, y, w, h};
        have_panel = true;
    };
    c.text = [&](int x, int y, const std::string&, std::uint32_t) { rec.texts.push_back({x, y}); };
    menu.draw(c, kScreenW, kScreenH, kMenuScale);
    return rec;
}

bool same_rect(const re::menu::Rect& a, const re::menu::Rect& b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// Pixel, die sich zwischen zwei Bildern unterscheiden: innerhalb zweier Rechtecke und außerhalb.
struct Diff {
    size_t in = 0, out = 0;
};
Diff differing(const Surface& a, const Surface& b, const re::menu::Rect& r1, const re::menu::Rect& r2) {
    Diff d;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            if (a.pixels()[y * a.width() + x] == b.pixels()[y * b.width() + x]) continue;
            (r1.contains(x, y) || r2.contains(x, y) ? d.in : d.out)++;
        }
    return d;
}

}  // namespace

// Reiter und Zeilen liegen dort, wo Menu::draw sie zeichnet (Mitschnitt mit dem echten Zeichenstift), in allen
// Reitern einschließlich Dev.
SILVER_TEST_DATA(menu_mouse_geometry) {
    Rig rig(game_dir);
    rig.send(key(kF10));  // zu
    rig.settings.developer_tabs = true;
    rig.send(key(kF10));  // auf, jetzt mit Entwicklerreiter
    check(rig.menu.is_open(), "offen");
    re::menu::Menu mirror(settings_menu_entries(), settings_menu_hooks());
    mirror.set_developer(true);
    mirror.open();
    const size_t tab_count = rig.geometry().tabs.size();
    check(tab_count == 6 && mirror.tabs().size() == 6, "sechs Reiter mit Dev (" + std::to_string(tab_count) + ")");
    for (size_t t = 0; t < tab_count; ++t, mirror.nav(Nav::NextTab)) {
        rig.to_tab(static_cast<int>(t));
        check(rig.menu.tab() == static_cast<int>(t) && mirror.tab() == static_cast<int>(t),
              "Reiter " + std::to_string(t) + " gewählt");
        const re::menu::Layout g = rig.geometry();
        const Recording rec = record_real_draw(mirror, rig.assets);
        const std::string where = "Reiter " + mirror.tabs()[t] + ": ";
        check(same_rect(g.window, rec.panel), where + "Fenster gleich der ersten gezeichneten Fläche");
        check(g.tabs.size() == tab_count && g.rows.size() == mirror.rows().size(),
              where + "Zahl der Reiter und Zeilen");
        if (g.tabs.size() != tab_count || g.rows.size() != mirror.rows().size()) continue;
        for (size_t i = 0; i < tab_count; ++i)
            check(g.tabs[i].x == rec.texts[i].x && g.tabs[i].y == rec.texts[i].y,
                  where + "Reiter " + std::to_string(i));
        for (size_t i = 0; i < g.rows.size(); ++i) {
            const RecordedText& label = rec.texts[tab_count + 2 * i];
            check(g.rows[i].y == label.y && g.rows[i].x == g.window.x && g.rows[i].w == g.window.w,
                  where + "Zeile " + std::to_string(i) + " auf der Höhe ihres Textes, über die Fensterbreite");
            if (i > 0) check(g.rows[i].y == bottom(g.rows[i - 1]), where + "Zeilen stoßen aneinander");
            check(g.window.contains(g.rows[i].x, g.rows[i].y) && bottom(g.rows[i]) <= bottom(g.window),
                  where + "Zeile " + std::to_string(i) + " liegt im Fenster");
        }
    }
}

// Gegen Pixel statt gegen Aufrufe: wechselt die Auswahl von Zeile n-1 auf Zeile n, ändern sich genau die Pixel der
// Texte in diesen beiden Zeilen (Farbe), in jeder der beiden mindestens eines, und sonst keines.
SILVER_TEST_DATA(menu_mouse_pixels) {
    Rig rig(game_dir);
    rig.ctx.load_ok = rig.ctx.save_ok = true;  // greyed rows of the tab Saves take no selection
    Surface base(kScreenW, kScreenH);
    base.clear(0);
    for (int tab = 0; tab < 5; ++tab) {
        rig.to_tab(tab);
        const re::menu::Layout g = rig.geometry();
        Surface prev = rig.drawn(base);
        for (size_t n = 1; n < g.rows.size(); ++n) {
            rig.send(key(ui::kKeyDown));
            const Surface cur = rig.drawn(base);
            const re::menu::Rect none;
            const Diff both = differing(prev, cur, g.rows[n - 1], g.rows[n]);
            const Diff old_row = differing(prev, cur, g.rows[n - 1], none);
            const Diff new_row = differing(prev, cur, g.rows[n], none);
            const std::string where = "Reiter " + std::to_string(tab) + ", Zeile " + std::to_string(n) + ": ";
            check(both.in > 0 && both.out == 0, where + "geändert nur in den Zeilen " + std::to_string(n - 1) +
                                                    " und " + std::to_string(n) + " (außerhalb " +
                                                    std::to_string(both.out) + ")");
            check(old_row.in > 0 && new_row.in > 0, where + "beide Zeilen ändern sich");
            prev = cur;
        }
    }
}

// Klick auf Zeile n wählt Zeile n und löst sie aus.
SILVER_TEST_DATA(menu_mouse_click_rows) {
    Rig rig(game_dir);
    // Reiter Game: sieben Zeilen. Von unten nach oben klicken, damit jede Zeile erst durch den Klick gewählt wird.
    for (int n = 6; n >= 0; --n) {
        const InternalMenu::Result r = rig.click(rig.row(n));
        check(rig.menu.row() == n && r.consumed && r.settings_changed,
              "Klick auf Zeile " + std::to_string(n) + " wählt und schaltet sie");
    }
    const Settings& s = rig.settings;
    check(!s.energy_always && !s.auto_change_weapons && !s.menu_auto_close && s.dialogue == Settings::Dialogue::Both &&
              s.left_hand_mouse && s.controls == Settings::ControlScheme::Modern && !s.save_anywhere,
          "jede der sieben Zeilen hat auf ihren Klick reagiert (Schalter umgelegt, Auswahlen weiter)");
    rig.click(rig.row(3));
    check(s.dialogue == Settings::Dialogue::Text, "Auswahl: Klick schaltet weiter");
    rig.click(rig.row(3));
    rig.click(rig.row(3));
    check(s.dialogue == Settings::Dialogue::Both, "Auswahl: ringsum");

    rig.to_tab(1);  // Graphics: Helligkeit, Zahl in Fünferschritten
    check(rig.menu.tab() == 1 && rig.menu.row() == 0, "Reiter Graphics, erste Zeile");
    const re::menu::Rect brightness = rig.row(0);
    rig.click_at(left_x(brightness), cy(brightness));
    check(s.brightness == 45, "Zahl: Klick links der Mitte einen Schritt zurück");
    rig.click_at(right_x(brightness), cy(brightness));
    rig.click_at(right_x(brightness), cy(brightness));
    check(s.brightness == 55, "Zahl: Klick rechts der Mitte einen Schritt vor");

    rig.to_tab(2);  // Sound
    const re::menu::Rect effects = rig.row(0);
    rig.click_at(right_x(effects), cy(effects));
    check(s.sfx_volume == 100, "Zahl: am oberen Ende bleibt es");
    rig.click_at(left_x(effects), cy(effects));
    check(s.sfx_volume == 90 && rig.menu.row() == 0, "Sound: Zehnerschritte");
    check(s.music_volume == 100, "andere Zeilen bleiben");
}

// Reiter anklicken, Aktionen, Tastenzeile.
SILVER_TEST_DATA(menu_mouse_tabs_actions_keys) {
    Rig rig(game_dir);
    for (const int t : {3, 1, 4, 0, 2}) {
        rig.to_tab(t);
        check(rig.menu.tab() == t && rig.menu.row() == 0, "Klick auf Reiter " + std::to_string(t));
    }
    rig.click(rig.row(1));
    rig.to_tab(0);
    check(rig.menu.row() == 0, "ein anderer Reiter beginnt oben");

    rig.to_tab(3);  // Controls: Tastenzeile
    InternalMenu::Result r = rig.click(rig.row(0));
    check(!r.settings_changed && rig.menu.is_open(), "Klick auf die Tastenzeile wartet auf eine Taste");
    rig.send(key(0x73));  // F4
    check(rig.settings.menu_key == 0x73, "die nächste Taste ist gebunden");
    rig.click(rig.row(0));
    r = rig.click_at(5, 5, Button::Right);
    check(rig.menu.is_open() && r.consumed && rig.settings.menu_key == 0x73,
          "Rechtsklick beim Tastenfang bricht nur das Binden ab");
    rig.click(rig.row(0));
    rig.click_at(5, 5);
    check(rig.menu.is_open() && rig.settings.menu_key == 0x73, "Linksklick beim Tastenfang bricht ab, auch außerhalb");

    rig.to_tab(4);  // Saves
    r = rig.click(rig.row(0));
    check(rig.menu.is_open() && r.action == InternalMenu::Action::None, "Laden nicht erreichbar: nichts geschieht");
    rig.ctx.load_ok = true;
    const re::menu::Rect load_row = rig.row(0);  // nach dem Schließen gibt es keine Flächen mehr
    r = rig.click(load_row);
    check(!rig.menu.is_open() && r.action == InternalMenu::Action::LoadGame && r.consumed,
          "Laden erreichbar: Aktion, das Menü schließt");
    InputFrame held = mouse_frame(cx(load_row), cy(load_row));
    held.ui.left_down = true;
    check(rig.send(held).consumed, "die Taste hält noch: das Spiel bekommt nichts");
    InputFrame released = held;
    released.ui.left_down = false, released.ui.left_released = true;
    check(rig.send(released).consumed, "Loslassen gehört auch noch dem Menü");
    check(!rig.send(mouse_frame(10, 10)).consumed, "danach wieder dem Spiel");
}

// Zurück: Rechtsklick, Klick außerhalb; Mäuse bei geschlossenem Menü und ohne Schriftmaße; Hover.
SILVER_TEST_DATA(menu_mouse_back_and_hover) {
    Rig rig(game_dir);
    const re::menu::Layout g = rig.geometry();
    check(g.window.x > 0 && g.window.y > 0 && g.window.contains(320, 240), "das Fenster liegt in der Mitte");

    rig.click_at(g.window.x + 1, g.window.y + 1);
    check(rig.menu.is_open(), "Klick auf den Rand des Fensters tut nichts");
    check(rig.click_at(g.window.x - 1, 240).consumed && !rig.menu.is_open(), "Klick links außerhalb schließt");
    InputFrame still = mouse_frame(g.window.x - 1, 240);
    still.ui.left_down = true;
    check(rig.send(still).consumed, "Taste hält noch: gehört dem Menü");
    still.ui.left_down = false, still.ui.left_released = true;
    check(rig.send(still).consumed, "Loslassen auch");
    check(!rig.send(mouse_frame(1, 1)).consumed, "danach dem Spiel");
    check(!rig.click_at(1, 1).consumed, "ein Klick bei geschlossenem Menü gehört dem Spiel");

    rig.send(key(kF10));
    check(rig.menu.is_open(), "F10 öffnet wieder");
    check(rig.click_at(320, 100, Button::Right).consumed && !rig.menu.is_open(),
          "Rechtsklick schließt, auch im Fenster");

    rig.send(key(kF10));
    rig.send(mouse_frame(5, 5));  // die Maus liegt irgendwo
    const re::menu::Rect third = rig.row(3);
    rig.send(mouse_frame(cx(third), cy(third)));
    check(rig.menu.row() == 3, "die Maus über einer Zeile wählt sie");
    InputFrame up = key(ui::kKeyUp);  // die Maus liegt dabei, wo sie lag
    up.ui.mouse_x = cx(third), up.ui.mouse_y = cy(third);
    rig.send(up);
    check(rig.menu.row() == 2, "die Tastatur geht von dort weiter");
    rig.send(mouse_frame(cx(third), cy(third)));
    check(rig.menu.row() == 2, "ruht die Maus, ändert sich nichts");

    Rig opened(game_dir);
    opened.send(key(kF10));
    opened.send(key(kF10));
    const re::menu::Rect row2 = opened.row(2);
    opened.send(mouse_frame(cx(row2), cy(row2)));  // Maus schon über der Zeile beim Öffnen
    check(opened.menu.row() == 0, "die Maus über einer Zeile beim Öffnen wählt sie nicht von selbst");

    InternalMenu blind;  // ohne set_assets: keine Maus
    Settings s;
    const MenuContext ctx;
    blind.update(key(kF10), s, ctx);
    const InternalMenu::Result r = blind.update(press(5, 5, Button::Right), s, ctx);
    check(blind.is_open() && !r.settings_changed && blind.geometry(kScreenW, kScreenH).rows.empty(),
          "ohne Schriftmaße bedient nur die Tastatur");
}

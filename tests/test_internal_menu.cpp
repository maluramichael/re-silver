// Internes Menü (engine/game/settings_menu, internal_menu, key_names, ui/menu_canvas; docs/module-ablauf.md): die
// Tabelle gegen Settings und silver.ini, Original-Modus, wann es öffnet, Bedienung, Zeichnen. Filter: menu_
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/image.h"
#include "check.h"
#include "core/file.h"
#include "game/internal_menu.h"
#include "game/key_names.h"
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

using re::menu::Entry;
using re::menu::Kind;
using re::menu::Menu;
using re::menu::Nav;

constexpr int kF4 = 0x73, kF10 = 0x79, kKeyA = 0x41, kKeyE = 0x45, kKeyQ = 0x51;

Menu fresh_menu() {
    return Menu(settings_menu_entries(), settings_menu_hooks());
}

bool has_key(const Entry& e) {
    return e.section != nullptr && e.key != nullptr;
}

// Alle Werte einer Zeile, die das Menü annehmen kann: Schalter 0 und 1, Auswahl alle Namen, Zahl an den Grenzen, in
// der Mitte und ein Wert zwischen den Schritten (der Launcher schreibt auch 35).
std::vector<int> sample_values(const Entry& e) {
    if (e.kind == Kind::Toggle) return {0, 1};
    if (e.kind == Kind::Choice) {
        std::vector<int> v;
        for (int i = 0; i <= e.max; ++i) v.push_back(i);
        return v;
    }
    if (e.kind == Kind::Number) return {e.min, e.min + 35, (e.min + e.max) / 2, e.max};
    return menu_key_choices();
}

InputFrame pressed(int vk) {
    InputFrame f;
    f.ui.key_pressed[vk] = true;
    return f;
}

// Ein Menü mit seinen Einstellungen; jeder Aufruf von press ist ein Takt mit einer gedrückten Taste.
struct Run {
    InternalMenu menu;
    Settings settings;
    MenuContext ctx;

    InternalMenu::Result press(int vk) { return menu.update(pressed(vk), settings, ctx); }
    void press_times(int vk, int times) {
        for (int i = 0; i < times; ++i) press(vk);
    }
    bool open() const { return menu.is_open(); }
};

// ---- Tabelle gegen Settings und silver.ini ----

Settings odd_settings() {  // alles anders als die Vorgaben, auch Felder, die das Menü nicht kennt
    Settings odd;
    odd.brightness = 35, odd.menu_auto_close = true, odd.energy_always = false, odd.auto_change_weapons = false;
    odd.dialogue = Settings::Dialogue::Speech, odd.left_hand_mouse = true;
    odd.sfx_volume = 0, odd.music_volume = 35, odd.speech_volume = 80;
    odd.save_anywhere = false, odd.controls = Settings::ControlScheme::Modern, odd.menu_key = kF4;
    odd.fullscreen = true, odd.integer_scaling = false, odd.blur_borders = false;
    odd.performance_display = re::perf::Level::Detailed, odd.performance_corner = re::perf::Corner::BottomLeft;
    odd.window_scale = 3, odd.original_mode = true, odd.skip_intro = false, odd.developer_tabs = true;
    return odd;
}

// Zeilen, deren Vorgabe in der Tabelle nicht die von Settings{} ist.
std::string default_mismatches() {
    const Menu from_table = fresh_menu();
    Menu from_settings = fresh_menu();
    settings_to_menu(Settings(), from_settings);
    std::string out;
    for (const Entry& e : settings_menu_entries())
        if (has_key(e) && from_table.value(e.id) != from_settings.value(e.id)) out += std::string(" ") + e.id;
    return out;
}

// Zeilen, deren Abschnitt oder Schlüssel nicht in der silver.ini steht, die Settings{} schreibt.
std::string missing_ini_keys() {
    const std::string ini = format_settings(Settings());
    std::string out;
    for (const Entry& e : settings_menu_entries()) {
        if (!has_key(e)) continue;
        const size_t section = ini.find(std::string("[") + e.section + "]");
        if (section == std::string::npos || ini.find(std::string("\n") + e.key + "=", section) == std::string::npos)
            out += std::string(" ") + e.id;
    }
    return out;
}

// Jeder Wert jeder Zeile über Menü, Settings, silver.ini, Settings und Menü; die Werte, die dabei verloren gehen.
std::string lost_values() {
    std::string out;
    for (const Entry& e : settings_menu_entries()) {
        if (!has_key(e)) continue;
        for (const int v : sample_values(e)) {
            Menu m = fresh_menu();
            m.set(e.id, v);
            Settings s;
            settings_from_menu(m, s);
            const Settings reread = parse_settings(format_settings(s));
            Menu again = fresh_menu();
            settings_to_menu(reread, again);
            if (reread != s || again.value(e.id) != v) out += " " + std::string(e.id) + "=" + std::to_string(v);
        }
    }
    return out;
}

// Auswahlen, deren Namen in der ini anders stehen als in der Tabelle.
std::string wrong_choice_names() {
    std::string out;
    for (const Entry& e : settings_menu_entries()) {
        if (e.kind != Kind::Choice) continue;
        for (int i = 0; i <= e.max; ++i) {
            Menu m = fresh_menu();
            m.set(e.id, i);
            Settings s;
            settings_from_menu(m, s);
            const std::string line = std::string("\n") + e.key + "=" + e.names[i] + "\r\n";
            if (format_settings(s).find(line) == std::string::npos) out += " " + std::string(e.id) + "/" + e.names[i];
        }
    }
    return out;
}

size_t keyed_rows() {
    size_t n = 0;
    for (const Entry& e : settings_menu_entries()) n += has_key(e) ? 1 : 0;
    return n;
}

bool has_tab(const std::vector<std::string>& tabs, const char* name) {
    return std::find(tabs.begin(), tabs.end(), name) != tabs.end();
}

std::vector<std::string> tabs_for(const Settings& s) {
    Menu m = fresh_menu();
    m.set_developer(s.menu_developer());
    return m.tabs();
}

}  // namespace

// (1) Settings -> Menü -> Settings ist die Identität, die Vorgaben der Tabelle sind die von Settings, die Schlüssel
// stehen so in silver.ini.
SILVER_TEST(menu_settings_roundtrip) {
    check(keyed_rows() == 18 && default_mismatches().empty(),
          "Standardwerte der 18 Zeilen mit ini-Schlüssel stimmen mit Settings{} überein:" + default_mismatches());
    check(missing_ini_keys().empty(), "jeder Schlüssel steht in seinem Abschnitt der silver.ini:" + missing_ini_keys());
    check(lost_values().empty(), "jeder Wert jeder Zeile: Menü, Settings, silver.ini, Settings, Menü:" + lost_values());
    check(wrong_choice_names().empty(), "Namen der Auswahlen stehen so in silver.ini:" + wrong_choice_names());

    const Settings def;
    const Settings odd = odd_settings();
    for (const Settings& s : {def, odd}) {
        Menu m = fresh_menu();
        settings_to_menu(s, m);
        const Settings other = s == def ? odd : def;
        Settings back = other;  // Felder ohne Zeile bleiben, wie sie waren
        settings_from_menu(m, back);
        Settings expect = s;
        expect.window_scale = other.window_scale, expect.original_mode = other.original_mode;
        expect.skip_intro = other.skip_intro, expect.developer_tabs = other.developer_tabs;
        check(back == expect, "Settings -> Menü -> Settings ändert nur die Felder mit Zeile");
    }
}

// (2) Original-Modus: das Menü bleibt, aber ohne Entwicklerzeilen und Entwicklerreiter.
SILVER_TEST(menu_original_mode) {
    size_t developer = 0, normal = 0;
    for (const Entry& e : settings_menu_entries()) {
        check((std::string(e.tab) == "Dev") == e.developer,
              std::string("Zeile ") + e.id + ": Entwicklerzeile genau im Reiter Dev");
        (e.developer ? developer : normal)++;
    }
    check(developer >= 1 && normal >= 15, "Tabelle hat Entwicklerzeilen und Einstellungen");

    Settings s;
    check(!has_tab(tabs_for(s), "Dev"), "ohne Haken im Launcher kein Entwicklerreiter");
    s.developer_tabs = true;
    check(has_tab(tabs_for(s), "Dev") && s.menu_developer(), "mit Haken erscheint der Entwicklerreiter");
    s.original_mode = true;
    const std::vector<std::string> original = tabs_for(s);
    check(!s.menu_developer() && !has_tab(original, "Dev"), "Original-Modus: nie ein Entwicklerreiter, auch mit Haken");
    check(has_tab(original, "Game") && has_tab(original, "Graphics") && has_tab(original, "Sound") &&
              has_tab(original, "Controls") && has_tab(original, "Saves") && original.size() == 5,
          "Original-Modus: die Einstellungen sind da (Game, Graphics, Sound, Controls, Saves)");

    Menu m = fresh_menu();
    m.set_developer(s.menu_developer());
    m.open();
    size_t rows = 0;
    for (size_t t = 0; t < original.size(); ++t, m.nav(Nav::NextTab))
        for (const Entry* e : m.rows()) rows += e->developer ? 1000 : 1;
    check(rows == normal, "Original-Modus: keine Entwicklerzeile in irgendeinem Reiter (" + std::to_string(rows) + ")");
}

// (3) Nicht erlaubt: das Menü öffnet nie.
SILVER_TEST(menu_not_allowed) {
    const MenuRun free_run;
    check(internal_menu_allowed(free_run), "ohne Besonderheit erlaubt");
    MenuRun background, autopilot, bot, scripted, headless;
    background.background = true, autopilot.autopilot = true, bot.combat_bot = true;
    scripted.scripted = true, headless.headless = true;
    check(!internal_menu_allowed(background) && !internal_menu_allowed(autopilot) && !internal_menu_allowed(bot) &&
              !internal_menu_allowed(scripted) && !internal_menu_allowed(headless),
          "Hintergrundmodus, Autopilot, Kampfbot, Eingabefolge und Kopflos: nie");
    // Der Test-Schalter (SILVER_MENU_TEST) hebt nur den Hintergrundmodus auf.
    for (MenuRun* r : {&background, &autopilot, &bot, &scripted, &headless}) r->test_switch = true;
    check(internal_menu_allowed(background), "Hintergrundmodus mit Test-Schalter: erlaubt");
    check(!internal_menu_allowed(autopilot) && !internal_menu_allowed(bot) && !internal_menu_allowed(scripted) &&
              !internal_menu_allowed(headless),
          "Autopilot, Kampfbot, Eingabefolge und Kopflos bleiben auch mit Test-Schalter gesperrt");
    MenuRun free_with_switch;
    free_with_switch.test_switch = true;
    check(internal_menu_allowed(free_with_switch), "Test-Schalter allein sperrt nichts");

    Run run;
    run.menu.set_allowed(false);
    const InternalMenu::Result closed = run.press(run.settings.menu_key);
    check(!run.open() && !closed.consumed && !closed.settings_changed, "nicht erlaubt: die Menütaste öffnet nichts");
    run.menu.set_allowed(true);
    const InternalMenu::Result opened = run.press(run.settings.menu_key);
    check(run.open() && opened.consumed, "erlaubt: sie öffnet");
    run.menu.set_allowed(false);
    check(!run.open(), "wird es verboten, schließt es");
}

// (4) Menütaste: Vorgabe F10, ini-Name.
SILVER_TEST(menu_key_ini) {
    const Settings def;
    check(def.menu_key == kF10 && key_name(kF10) == "F10", "Vorgabe F10");
    check(format_settings(def).find("menu_key=F10\r\n") != std::string::npos, "silver.ini nennt die Taste mit Namen");
    std::string broken;
    for (const int vk : menu_key_choices()) {
        Settings s;
        s.menu_key = vk;
        if (parse_settings(format_settings(s)).menu_key != vk) broken += " " + key_name(vk);
    }
    check(broken.empty() && menu_key_choices().size() == 9, "jede wählbare Taste übersteht silver.ini:" + broken);
    std::string names;
    for (int vk = 1; vk < 256; ++vk) {
        const std::string n = key_name(vk);
        if (n.empty() ? key_code(std::to_string(vk)) != -1 : key_code(n) != vk) names += " " + std::to_string(vk);
    }
    check(names.empty() && key_code("f4") == kF4,
          "Name und Code gehören zusammen, ohne Groß-/Kleinschreibung:" + names);
    check(key_name(0x70).empty() && key_name(0x72).empty() && key_name(0x74).empty() && key_name(0x77).empty(),
          "F1 bis F3 (Kugelwahl) und F5 bis F8 (Schüsse) gehören im klassischen Schema dem Spiel, keine Menütaste");
    check(key_code("F13") == -1 && key_code("Esc") == -1 && key_code("") == -1, "Esc und F13 sind keine Menütaste");
    std::vector<std::string> warnings;
    const Settings bad = parse_settings("[steuerung]\nmenuetaste=Escape\nentwicklerreiter=ja\n", &warnings);
    check(bad.menu_key == kF10 && warnings.size() == 1 && bad.developer_tabs,
          "unlesbare Taste: Vorgabe und eine Meldung");
    Settings dev;
    dev.developer_tabs = true;
    check(!Settings().developer_tabs && parse_settings(format_settings(dev)).developer_tabs &&
              format_settings(dev).find("developer_tabs=yes\r\n") != std::string::npos,
          "Haken für die Entwicklerreiter: Vorgabe aus, steht in silver.ini");
}

// Bedienung: öffnen, schalten, schließen.
SILVER_TEST(menu_input_rows) {
    Run run;
    check(!run.open() && !run.press(ui::kKeyEscape).consumed, "zu: Esc gehört dem Spiel");
    InternalMenu::Result r = run.press(kF10);
    check(run.open() && r.consumed && !r.settings_changed, "F10 öffnet");
    r = run.press(ui::kKeyReturn);  // erste Zeile: Energieanzeige, Vorgabe an
    check(r.settings_changed && !run.settings.energy_always, "Enter schaltet die Zeile, Settings ändern sich sofort");
    r = run.press(ui::kKeyRight);
    check(r.settings_changed && run.settings.energy_always, "Pfeil rechts schaltet zurück");
    run.press(ui::kKeyDown);
    r = run.press(ui::kKeySpace);
    check(!run.settings.auto_change_weapons && r.consumed, "Pfeil ab, Leertaste: nächste Zeile");
    r = run.press(ui::kKeyEscape);
    check(!run.open() && r.consumed, "Esc schließt und gehört noch dem Menü");
    check(!run.press(ui::kKeyEscape).consumed, "danach wieder dem Spiel");
    run.press(kF10);
    check(run.open(), "F10 öffnet wieder");
    run.press(kF10);
    check(!run.open(), "F10 schließt");

    run.settings.brightness = 20;  // außerhalb geändert (Alt+Enter, Optionsseite): gilt beim nächsten Öffnen
    run.press(kF10);
    run.press(kKeyE);  // Reiter Graphics, erste Zeile Helligkeit
    run.press(ui::kKeyLeft);
    check(run.settings.brightness == 15, "beim Öffnen kommen die Zeilen aus Settings, Helligkeit in Fünferschritten");
}

// Bedienung: Reiter.
SILVER_TEST(menu_input_tabs) {
    Run run;
    run.press(kF10);
    run.press(kKeyE);  // Graphics
    run.press(ui::kKeyReturn);
    check(run.settings.brightness == 55, "Reiter Graphics: Enter zählt die Helligkeit hoch");
    run.press(ui::kKeyTab);  // Sound
    run.press(ui::kKeyRight);
    check(run.settings.sfx_volume == 100 && run.settings.music_volume == 100, "Zahl bleibt am oberen Ende");
    run.press(ui::kKeyLeft);
    check(run.settings.sfx_volume == 90, "Sound: Zehnerschritte");
    InputFrame back = pressed(ui::kKeyTab);
    back.shift = true;
    run.menu.update(back, run.settings, run.ctx);  // Graphics
    run.press(kKeyQ);                              // Game
    run.press(ui::kKeyReturn);
    check(!run.settings.energy_always, "Umschalt+Tab und Q führen zurück zum Reiter Game");
}

// Bedienung: Menütaste binden.
SILVER_TEST(menu_input_bind_key) {
    Run run;
    run.press(kF10);
    run.press_times(kKeyE, 3);  // Controls
    InternalMenu::Result r = run.press(ui::kKeyReturn);
    check(!r.settings_changed, "Enter auf der Tastenzeile wartet auf eine Taste");
    r = run.press(kKeyA);
    check(run.settings.menu_key == kF10 && r.consumed, "ein Buchstabe ist keine Menütaste, es wird weiter gewartet");
    run.press(ui::kKeyEscape);
    check(run.open() && run.settings.menu_key == kF10, "Esc bricht das Binden ab, das Menü bleibt offen");
    run.press(ui::kKeyReturn);
    r = run.press(kF10);
    check(run.open() && !r.settings_changed, "beim Binden schließt die Menütaste nicht, sie wird gebunden");
    run.press(ui::kKeyReturn);
    r = run.press(kF4);
    check(r.settings_changed && run.settings.menu_key == kF4, "F4 gebunden, sofort in Settings");
    run.press(kF10);
    check(run.open(), "die alte Taste tut nichts mehr");
    run.press(kF4);
    check(!run.open(), "die neue schließt");
    run.press(kF4);
    check(run.open(), "und öffnet");
}

// Zeilen "Load game" und "Save game", Entwicklerzeilen.
SILVER_TEST(menu_input_actions) {
    Run run;
    run.press(kF10);
    run.press_times(kKeyE, 4);  // Reiter Saves, erste Zeile "Load game"
    InternalMenu::Result r = run.press(ui::kKeyReturn);
    check(run.open() && r.action == InternalMenu::Action::None, "beide Zeilen gesperrt: nichts geschieht");
    run.press(ui::kKeyDown);
    r = run.press(ui::kKeyReturn);
    check(run.open() && r.action == InternalMenu::Action::None, "beide Zeilen gesperrt: auch nach Runter nichts");
    run.ctx.load_ok = true;
    run.press(ui::kKeyDown);  // "Save game" ist gesperrt und wird übersprungen
    r = run.press(ui::kKeyReturn);
    check(!run.open() && r.action == InternalMenu::Action::LoadGame && r.consumed,
          "Runter überspringt die gesperrte Zeile: Aktion Laden, das Menü schließt");
    run.ctx.save_ok = true;
    run.press(kF10);  // das Menü merkt sich Reiter und Zeile
    run.press(ui::kKeyDown);
    r = run.press(ui::kKeyReturn);
    check(!run.open() && r.action == InternalMenu::Action::SaveGame, "Speichern erlaubt: Aktion Speichern");

    Run dev;
    dev.press(kF10);
    check(!dev.menu.combat_bot() && !dev.menu.autopilot(), "Entwicklerzeilen aus");
    dev.press(ui::kKeyEscape);
    dev.settings.developer_tabs = true;
    dev.press(kF10);
    dev.press_times(kKeyE, 5);  // Reiter Dev
    r = dev.press(ui::kKeyReturn);
    check(r.dev_changed && !r.settings_changed && dev.menu.combat_bot() && !dev.menu.autopilot(),
          "Reiter Dev: Kampfbot an, keine Einstellung geändert");

    Run original;
    original.settings.developer_tabs = true, original.settings.original_mode = true;
    original.press(kF10);
    original.press_times(kKeyE, 5);  // fünf Reiter: zurück bei Game
    r = original.press(ui::kKeyReturn);
    check(!r.dev_changed && !original.menu.combat_bot() && !original.menu.autopilot(),
          "Original-Modus: kein Entwicklerreiter, keine Entwicklerzeile erreichbar");

    const InputFrame held = InternalMenu::withheld(pressed(kF10));
    check(!held.ui.key(kF10) && held.output_w == 640, "dem Spiel wird nichts gedrückt gezeigt");
}

namespace {

// Wo Text steht, wenn Menu::draw in einen Mitschnitt statt in ein Bild malt.
struct TextRun {
    int x, y, w;
    std::string text;
};

size_t changed_pixels(const Surface& a, const Surface& b) {
    size_t n = 0;
    for (size_t i = 0; i < size_t(a.width()) * size_t(a.height()); ++i) n += a.pixels()[i] != b.pixels()[i] ? 1 : 0;
    return n;
}

// Reiter, deren Zeilen nicht ins Fenster passen oder sich überlappen (alle Reiter, auch der Entwicklerreiter).
std::string layout_trouble(const ui::UiAssets& assets) {
    Menu m = fresh_menu();
    m.set_developer(true);
    m.open();
    Surface dummy(640, 480);
    const re::menu::Canvas real = ui::make_menu_canvas(dummy, assets, 3);
    const int line = (real.char_h + 2) * 3;
    std::string trouble;
    for (size_t tab = 0; tab < m.tabs().size(); ++tab, m.nav(Nav::NextTab)) {
        std::vector<TextRun> runs;
        int panel_x = 640, panel_right = 0, bottom = 0;
        re::menu::Canvas rec = real;
        rec.fill = [&](int x, int y, int w, int h, std::uint32_t) { panel_x = x, panel_right = x + w, bottom = y + h; };
        rec.text = [&](int x, int y, const std::string& text, std::uint32_t) {
            runs.push_back({x, y, real.text_width(text), text});
        };
        m.draw(rec, 640, 480, 3);
        for (const TextRun& r : runs)
            if (r.x < panel_x || r.x + r.w > panel_right || r.y + line > bottom)
                trouble += " " + m.tabs()[tab] + ":" + r.text;
        for (size_t i = 0; i + 1 < runs.size(); ++i)
            if (runs[i].y == runs[i + 1].y && runs[i].x + runs[i].w >= runs[i + 1].x)
                trouble += " " + m.tabs()[tab] + ":" + runs[i].text + "|" + runs[i + 1].text;
    }
    return trouble;
}

}  // namespace

// (5) Zeichnen: offen unterscheidet sich das Bild vom leeren, zu ändert es nichts; jede Zeile passt in das Fenster.
SILVER_TEST_DATA(menu_draw) {
    const GameData data(game_dir);
    const ui::UiAssets assets(data);
    const std::vector<uint8_t> file = read_file(data.path("levels/menu.raw"));
    const RawImage title = parse_raw({file.data(), file.size()});
    Surface empty(640, 480);
    empty.clear(0);
    empty.blit(title.image, title.palette, (640 - title.image.width) / 2, (480 - title.image.height) / 2);

    Run run;
    run.settings.developer_tabs = true;
    run.ctx.load_ok = true;
    Surface closed = empty;
    run.menu.draw(closed, assets);
    check(changed_pixels(closed, empty) == 0, "zu: das Bild bleibt, wie es war");

    run.press(kF10);
    Surface open = empty;
    run.menu.draw(open, assets);
    const size_t changed = changed_pixels(open, empty);
    check(changed > 640 * 480 / 2, "offen: Pixel unterscheiden sich vom leeren Bild (" + std::to_string(changed) + ")");
    if (const char* shot = std::getenv("SILVER_MENU_SHOT")) open.save_bmp(shot);  // Bildbeleg (docs/images)

    const std::string trouble = layout_trouble(assets);
    check(trouble.empty(), "alle Reiter passen ins Fenster, nichts überlappt:" + trouble);
}

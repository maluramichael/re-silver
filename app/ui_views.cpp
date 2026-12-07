#include "ui_views.h"

#include <windows.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/room_pak.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "platform/window.h"
#include "ui/cursor.h"
#include "ui/dialog_box.h"
#include "ui/hud.h"
#include "ui/inventory.h"
#include "ui/main_menu.h"
#include "ui/pie_menu.h"
#include "ui/ui_assets.h"
#include "ui/world_map.h"

namespace silver {
namespace {

using namespace silver::ui;

struct ViewOptions {
    std::string data;
    std::string view;  // menu, demo, dialog, font, map
    std::string arg;   // Dialog oder Schrift
    std::string page;  // -menu-page / -ui-page
    int steps = 0;     // -ui-steps
    int scale = 1;
    double quit_after = 0;
    std::string shot;
    double shot_at = 1;
    int mouse_x = -1, mouse_y = -1;
};

ViewOptions parse_view_options() {
    ViewOptions o;
    for (int i = 1; i < __argc; ++i) {
        std::string a = __argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= __argc) throw std::runtime_error("Wert fehlt nach " + a);
            return __argv[++i];
        };
        if (a == "-data")
            o.data = next();
        else if (a == "-menu")
            o.view = "menu";
        else if (a == "-ui-demo")
            o.view = "demo";
        else if (a == "-map")
            o.view = "map";
        else if (a == "-dialog") {
            o.view = "dialog";
            o.arg = next();
        } else if (a == "-font") {
            o.view = "font";
            o.arg = next();
        } else if (a == "-menu-page" || a == "-ui-page")
            o.page = next();
        else if (a == "-ui-steps")
            o.steps = std::atoi(next().c_str());
        else if (a == "-scale")
            o.scale = std::atoi(next().c_str());
        else if (a == "-quit")
            o.quit_after = std::atof(next().c_str());
        else if (a == "-shot")
            o.shot = next();
        else if (a == "-shot-at")
            o.shot_at = std::atof(next().c_str());
        else if (a == "-mouse")
            std::sscanf(next().c_str(), "%d,%d", &o.mouse_x, &o.mouse_y);
        else if (a == "-background")
            continue;  // wirkt über SILVER_BACKGROUND (app/main.cpp)
        else
            throw std::runtime_error("unbekannte Option " + a);
    }
    if (o.data.empty()) o.data = exe_directory();
    if (o.scale < 1) o.scale = 1;
    return o;
}

// Liest Maus und Tasten aus dem Fenster und bildet daraus die Flanken eines Takts.
class InputTracker {
public:
    UiInput poll(const Window& win, int screen_w, int screen_h, const ViewOptions& o, double t) {
        UiInput in;
        in.time = t;
        if (win.mouse_seen()) {
            win.mouse_in(screen_w, screen_h, in.mouse_x, in.mouse_y);
        } else {
            in.mouse_x = o.mouse_x >= 0 ? o.mouse_x : screen_w / 2;
            in.mouse_y = o.mouse_y >= 0 ? o.mouse_y : screen_h / 2;
        }
        in.left_down = win.mouse_left();
        in.right_down = win.mouse_right();
        in.left_pressed = in.left_down && !left_;
        in.right_pressed = in.right_down && !right_;
        in.left_released = !in.left_down && left_;
        in.right_released = !in.right_down && right_;
        left_ = in.left_down;
        right_ = in.right_down;
        for (int k = 1; k < 256; ++k) {
            bool d = win.key_down(k);
            in.key_pressed[k] = d && !keys_[k];
            keys_[k] = d;
        }
        return in;
    }

private:
    bool left_ = false, right_ = false;
    bool keys_[256] = {};
};

// Hintergrund für Spieloberfläche und Dialog: Raumbild aus dem PAK (Ausschnitt 640x480 aus der Mitte).
bool load_room_background(const GameData& data, const std::string& room, RawImage* out) {
    std::string pak = data.room_pak(room);
    if (!file_exists(pak)) return false;
    std::vector<uint8_t> file = read_file(pak);
    RoomPak p = parse_room_pak({file.data(), file.size()});
    *out = p.background;
    return true;
}

void draw_background(Surface& s, const RawImage& bg) {
    s.clear(0);
    if (bg.image.width > 0)
        s.blit(bg.image, bg.palette, (s.width() - bg.image.width) / 2, (s.height() - bg.image.height) / 2);
}

// Beispielgruppe für -ui-demo. Porträts nach Ansicht von c_ports.spr (2 blonder Held wie auf der Packung, 3
// rothaarige Frau, 4 kahler Kämpfer); die Namen dazu sind vermutet.
PartyView demo_party() {
    PartyView p;
    HeroView david;
    david.name = "David";
    david.portrait = 2;
    david.hp = 46;
    david.hp_max = 50;
    david.mp = 21;
    david.mp_max = 30;
    david.shield = 30;
    david.shield_max = 40;
    david.primary = david.selected = true;
    david.orb = 0;
    david.level = 4;
    david.strength = 18;
    david.dexterity = 14;
    david.ranged_skill = 9;
    david.constitution = 16;
    david.wisdom = 11;
    david.armour = 6;
    HeroView sek;
    sek.name = "Sekune";
    sek.portrait = 3;
    sek.hp = 21;
    sek.hp_max = 45;
    sek.mp = 27;
    sek.mp_max = 30;
    sek.selected = true;
    sek.effect = 5;
    HeroView jug;
    jug.name = "Jug";
    jug.portrait = 4;
    jug.hp = 9;
    jug.hp_max = 60;
    jug.mp = 2;
    jug.mp_max = 20;
    jug.shield = 5;
    jug.shield_max = 30;
    p.heroes = {david, sek, jug};
    auto item = [](int id, const char* sheet, int frame, const char* key, int count = -1, bool eq = false) {
        ItemView v;
        v.id = id;
        v.icon = {sheet, frame};
        v.name_key = key;
        v.count = count;
        v.equipped = eq;
        return v;
    };
    using C = PieCategory;
    p.items[size_t(C::HandWeapons)] = {item(1, "p_main", 17, "S_SWORD", -1, true), item(2, "p_main", 40, "B_SWORD"),
                                       item(3, "p_main", 20, "BAT_AXE"), item(4, "p_main", 34, "WAR_HAM")};
    ItemView bow = item(10, "p_main", 19, "SHORTBOW", 2);
    bow.charge = 70;
    bow.shots = 3;
    p.items[size_t(C::Ranged)] = {item(9, "p_main", 16, "CATAPULT", 1), bow};
    for (int i = 0; i < 8; ++i) {
        ItemView orb = item(20 + i, "p_main", kOrbs[i].pie_frame, kOrbs[i].name_key);
        orb.level = 1 + i % 3;
        orb.equipped = i == 0;
        if (i < 6) p.items[size_t(C::MagicOrbs)].push_back(orb);  // zwei Kugeln noch nicht gefunden
    }
    ItemView horn = item(30, "p_misc", 8, "M_HORN");
    horn.charge = 35;
    p.items[size_t(C::MagicItems)] = {horn, item(31, "p_main", 28, "R_O_SEE")};
    p.items[size_t(C::Shields)] = {item(40, "p_pack", 24, "W_SHIELD", -1, true), item(41, "p_pack", 27, "S_SHIELD")};
    ItemView sp = item(50, "p_main", 7, "BERSERK");
    sp.charge = 100;
    p.items[size_t(C::Specials)] = {sp};
    p.items[size_t(C::Food)] = {item(60, "p_pack", 16, "APPLE", 3), item(61, "p_pack", 18, "BREAD", 1),
                                item(62, "p_pack", 19, "CHEESE", 2)};
    p.potions = {item(70, "p_pack", 8, "H_POTION", 2), item(71, "p_pack", 9, "M_POTION", 1)};
    p.keys = {item(80, "p_pack", 32, "GOLD_KEY"), item(81, "p_pack", 33, "SILV_KEY")};
    p.story = {item(90, "p_misc", 4, "T_BEAR")};
    // Inventar: dieselben Gegenstände in den zehn Spalten
    const std::vector<ItemView>* columns[kInventoryColumns] = {&p.items[size_t(C::MagicOrbs)],
                                                              &p.items[size_t(C::Ranged)],
                                                              &p.items[size_t(C::MagicItems)],
                                                              &p.story,
                                                              &p.items[size_t(C::Shields)],
                                                              &p.items[size_t(C::HandWeapons)],
                                                              &p.items[size_t(C::Specials)],
                                                              &p.potions,
                                                              &p.items[size_t(C::Food)],
                                                              &p.keys};
    for (int c = 0; c < kInventoryColumns; ++c)
        for (ItemView it : *columns[c]) {
            it.column = c;
            p.inventory.push_back(it);
        }
    p.map = true;
    p.gold = 137;
    p.arrows = 24;
    p.picked_up = {"p_pack", 16};
    p.special_ready = true;
    return p;
}

struct Session {
    explicit Session(const ViewOptions& o) : opt(o), data(o.data), assets(data), cursor(assets.sprites("mouse")) {}
    ViewOptions opt;
    GameData data;
    UiAssets assets;
    MouseCursor cursor;
};

// Zeichentabelle einer Schrift: 16x16 Felder mit Code (hex, smalfont) und Bild, darunter Beispieltext.
void draw_font_table(Surface& s, const UiAssets& a, const std::string& name) {
    const Font& f = a.font(name);
    const Font& label = a.font("smalfont");
    const Palette& pal = a.palette();
    s.clear(0x202838);
    const int cw = 40, ch = 26;
    for (int c = 0; c < 256; ++c) {
        const int x = (c % 16) * cw, y = (c / 16) * ch;
        s.fill_rect(x, y, cw, 1, 0x303848);
        s.fill_rect(x, y, 1, ch, 0x303848);
        char hex[4];
        std::snprintf(hex, sizeof(hex), "%02X", c);
        label.draw(s, a.text_palette(TextColor::Blue1), x + 3, y + 3, hex);
        int g = f.charset() == Font::Charset::Direct ? c : -1;
        if (f.charset() != Font::Charset::Direct) {
            // Bildnummer statt Zeichencode
            g = c < int(f.sheet().size()) ? c : -1;
        }
        if (g >= 0 && f.sheet().valid(g) && !f.sheet().placeholder(g)) {
            const SpriteFrame& fr = f.sheet().frame(g);
            f.sheet().draw_at_corner(s, pal, g, x + cw - 2 - fr.width, y + ch - 1 - fr.height);
        }
    }
    const char* sample =
        "\xc4rger \xfc"
        "ber \xd6l? Gr\xfc\xdf"
        "e aus Jarrah: \xe4\xf6\xfc \xc4\xd6\xdc \xdf 0123456789";
    const char* sample2 = "Hallo...? Ist hier jemand? W\xfcrde ich schon.";
    int y = 16 * ch + 6;
    f.draw(s, pal, 6, y, std::string(sample));
    f.draw(s, a.text_palette(TextColor::Red), 6, y + f.line_height(), std::string(sample2));
    std::string footer = "SPRITES/" + name + ".SPR  " + std::to_string(f.sheet().size()) + " BILDER";
    for (char& c : footer) c = char(std::toupper(static_cast<unsigned char>(c)));  // smalfont: nur Großbuchstaben
    label.draw(s, a.text_palette(TextColor::Green), 6, 480 - 12, footer);
}

}  // namespace

bool ui_view_requested() {
    for (int i = 1; i < __argc; ++i) {
        std::string a = __argv[i];
        if (a == "-menu" || a == "-ui-demo" || a == "-dialog" || a == "-font" || a == "-map") return true;
    }
    return false;
}

int run_ui_view() {
    ViewOptions opt = parse_view_options();
    log_open(path_join(exe_directory(), "silver.log"));
    Session ss(opt);
    const UiAssets& assets = ss.assets;
    log_line("silver.exe Oberfläche (%s), Daten: %s", opt.view.c_str(), ss.data.root().c_str());
    Surface screen(640, 480);

    // Zustand der Ansichten
    std::unique_ptr<MainMenu> menu;
    std::unique_ptr<Hud> hud;
    std::unique_ptr<PieMenu> pie;
    std::unique_ptr<InventoryWindow> inventory;
    std::unique_ptr<WorldMap> map;
    std::unique_ptr<DialogPanel> dialog;
    RawImage background;
    PartyView party;
    std::vector<std::string> demo_pages = {"hud", "pie", "orbs", "backpack", "inventar", "map"};
    size_t demo_page = 0;
    std::vector<std::string> fonts = {"font", "systfont", "smalfont", "mapfont", "medfont", "sysfont2"};
    size_t font_index = 0;
    DialogScript dialog_script;

    auto set_demo_page = [&](const std::string& p) {
        pie->open();
        if (p == "orbs") pie->enter(PieCategory::MagicOrbs);
        if (p == "backpack") pie->enter(PieCategory::Backpack);
        for (size_t i = 0; i < demo_pages.size(); ++i)
            if (demo_pages[i] == p) demo_page = i;
    };

    if (opt.view == "menu") {
        menu.reset(new MainMenu(assets));
        std::vector<SaveSlot> slots(10);
        slots[0] = {"Haven - " + assets.strings().get("REB_CAMP"), true};
        slots[1] = {"Gno - " + assets.strings().get("LIB_ENT"), true};
        menu->set_save_slots(slots);
        const std::string& p = opt.page;
        if (p == "load")
            menu->open(MainMenu::Page::Load);
        else if (p == "options")
            menu->open(MainMenu::Page::Options);
        else if (p == "prefs")
            menu->open(MainMenu::Page::Prefs);
        else if (p == "sound")
            menu->open(MainMenu::Page::Sound);
        else if (p == "quit")
            menu->open(MainMenu::Page::ConfirmQuit);
    } else if (opt.view == "demo") {
        hud.reset(new Hud(assets));
        pie.reset(new PieMenu(assets));
        inventory.reset(new InventoryWindow(assets));
        map.reset(new WorldMap(assets));
        party = demo_party();
        if (!load_room_background(ss.data, "verdante/davhouse", &background))
            load_room_background(ss.data, "gno/boilarea", &background);
        set_demo_page(opt.page.empty() ? "pie" : opt.page);
    } else if (opt.view == "map") {
        map.reset(new WorldMap(assets));
    } else if (opt.view == "dialog") {
        // gebiet/raum[:ereignis[:auslöser[:thema]]]
        std::vector<std::string> parts;
        size_t st = 0;
        while (true) {
            size_t c = opt.arg.find(':', st);
            parts.push_back(opt.arg.substr(st, c == std::string::npos ? std::string::npos : c - st));
            if (c == std::string::npos) break;
            st = c + 1;
        }
        const std::string room = parts[0];
        const std::string name = room.substr(room.find_last_of('/') + 1);
        std::vector<uint8_t> eng = read_file(ss.data.path("levels/" + room + "/" + name + ".eng"));
        Dialog d = parse_dialog({eng.data(), eng.size()});
        std::string event = parts.size() > 1 ? parts[1] : (d.events.empty() ? "" : d.events[0].name);
        std::string trigger = parts.size() > 2 ? parts[2] : "";
        size_t topic = parts.size() > 3 ? size_t(std::atoi(parts[3].c_str())) : 0;
        for (const std::string& e : dialog_events(d)) log_line("  Ereignis %s", e.c_str());
        dialog_script = build_dialog(d, event, trigger, topic);
        dialog.reset(new DialogPanel(assets));
        dialog->start(dialog_script);
        load_room_background(ss.data, room, &background);
        for (const DialogStep& s : dialog_script.steps)
            log_line("  %s %s %s: %s", s.kind == DialogStep::Action ? "Aktion" : "Antwort", s.name.c_str(),
                     s.speaker.c_str(), s.text.c_str());
        for (int i = 0; i < opt.steps && dialog->active(); ++i) {
            DialogAction a = dialog->advance();
            while (dialog->active() && a.kind == DialogAction::Action) a = dialog->advance();
        }
    } else if (opt.view == "font") {
        std::string n = opt.arg;
        size_t slash = n.find_last_of("/\\");
        if (slash != std::string::npos) n = n.substr(slash + 1);
        size_t dot = n.find_last_of('.');
        if (dot != std::string::npos) n = n.substr(0, dot);
        fonts.insert(fonts.begin(), n);
        assets.font(n);  // früh laden, damit Fehler vor dem Fenster kommen
    }

    Window win("Silver (re-silver) Oberfläche", 640 * opt.scale, 480 * opt.scale);
    win.set_escape_closes(opt.view == "font" || opt.view == "dialog");
    ShowCursor(FALSE);
    InputTracker tracker;
    const DWORD start = GetTickCount();
    bool shot_done = opt.shot.empty();
    bool running = true;
    while (running && win.pump_messages()) {
        const double t = (GetTickCount() - start) / 1000.0;
        UiInput in = tracker.poll(win, screen.width(), screen.height(), opt, t);
        ss.cursor.set_kind(MouseCursor::Arrow);

        if (menu) {
            const bool on_main = menu->page() == MainMenu::Page::Main;
            MenuAction a = menu->update(in);
            if (a.kind == MenuAction::Quit) running = false;
            if (a.kind == MenuAction::NewGame) log_line("Menü: Neues Spiel");
            if (a.kind == MenuAction::Load) log_line("Menü: Laden Platz %d", a.slot);
            if (a.kind == MenuAction::SettingsChanged)
                log_line("Menü: Einstellungen Helligkeit %d, Dialog %d", menu->settings().brightness,
                         menu->settings().dialogue);
            if (on_main && in.key(kKeyEscape)) running = false;
            menu->draw(screen);
        } else if (hud) {
            if (in.key(kKeyNext) || in.key(kKeyPrior)) {
                size_t n = demo_pages.size();
                demo_page = (demo_page + (in.key(kKeyNext) ? 1 : n - 1)) % n;
                set_demo_page(demo_pages[demo_page]);
            }
            const std::string& page = demo_pages[demo_page];
            if (page == "map") {
                MapAction a = map->update(in);
                if (a.kind == MapAction::Travel)
                    log_line("Karte: Reise nach %s/%s", map->locations()[size_t(a.location)].area.c_str(),
                             map->locations()[size_t(a.location)].room.c_str());
                if (a.kind == MapAction::Close) set_demo_page("hud");
                if (map->location_at(in.mouse_x, in.mouse_y) >= 0) ss.cursor.set_kind(MouseCursor::Point);
                map->draw(screen);
            } else {
                draw_background(screen, background);
                if (page == "hud") {
                    HudAction a = hud->update(in, party);
                    if (a.kind == HudAction::SelectHero)
                        for (size_t i = 0; i < party.heroes.size(); ++i) {
                            party.heroes[i].primary = int(i) == a.hero;
                            party.heroes[i].selected = party.heroes[i].selected || int(i) == a.hero;
                        }
                    if (in.right_pressed) set_demo_page("pie");
                    if (in.key(kKeyM)) set_demo_page("map");
                    if (in.key(kKeyEscape)) running = false;
                    for (int i = 0; i < int(party.heroes.size()); ++i)
                        if (hud->portrait_rect(i).contains(in.mouse_x, in.mouse_y))
                            ss.cursor.set_kind(MouseCursor::Point);
                    hud->draw(screen, party, t);
                } else if (page == "inventar") {
                    hud->draw(screen, party, t);
                    InventoryAction a = inventory->update(in, party);
                    if (a.kind == InventoryAction::Close) set_demo_page("pie");
                    if (a.kind == InventoryAction::OpenMap) set_demo_page("map");
                    if (a.kind == InventoryAction::CycleHero)
                        party.current = (party.current + 1) % int(party.heroes.size());
                    inventory->draw(screen, party);
                } else {
                    hud->draw(screen, party, t);
                    PieAction a = pie->update(in, party);
                    if (a.kind == PieAction::Close) set_demo_page("hud");
                    if (a.kind == PieAction::OpenInventory) set_demo_page("inventar");
                    if (a.kind == PieAction::CycleHero) party.current = (party.current + 1) % int(party.heroes.size());
                    if (a.kind == PieAction::Use) {
                        // Demo-Logik: Ausrüsten schaltet um (bei Waffen, Schilden, Kugeln nur eins zugleich)
                        log_line("Kreismenü: benutze %d", a.item_id);
                        auto& list = a.backpack ? party.potions : party.items[size_t(a.category)];
                        for (ItemView& it : list) it.equipped = it.id == a.item_id ? !it.equipped : false;
                    }
                    pie->draw(screen, party, t);
                }
            }
        } else if (map) {
            MapAction a = map->update(in);
            if (a.kind == MapAction::Close) running = false;
            if (a.kind == MapAction::Travel)
                log_line("Karte: Reise nach %s/%s", map->locations()[size_t(a.location)].area.c_str(),
                         map->locations()[size_t(a.location)].room.c_str());
            if (map->location_at(in.mouse_x, in.mouse_y) >= 0) ss.cursor.set_kind(MouseCursor::Point);
            map->draw(screen);
        } else if (dialog) {
            DialogAction a = dialog->update(in);
            if (a.kind == DialogAction::Action) log_line("Dialog: Aktion %s", a.name.c_str());
            if (a.kind == DialogAction::Answer)
                log_line("Dialog: Antwort %s %s", a.name.c_str(), a.yes ? "ja" : "nein");
            if (a.kind == DialogAction::Finished || (!dialog->active() && in.left_pressed))
                dialog->start(dialog_script);
            draw_background(screen, background);
            dialog->draw(screen);
            ss.cursor.set_kind(MouseCursor::Talk);
        } else if (opt.view == "font") {
            if (in.key(kKeyNext) || in.key(kKeyPrior)) {
                font_index = (font_index + (in.key(kKeyNext) ? 1 : fonts.size() - 1)) % fonts.size();
            }
            draw_font_table(screen, assets, fonts[font_index]);
        }

        ss.cursor.update(t);
        ss.cursor.draw(screen, assets.palette(), in.mouse_x, in.mouse_y);
        win.present(screen);
        if (!shot_done && t >= opt.shot_at) {
            screen.save_bmp(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && t >= opt.quit_after) break;
        Sleep(15);
    }
    ShowCursor(TRUE);
    return 0;
}

}  // namespace silver

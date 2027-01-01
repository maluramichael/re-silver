#include "ui_views.h"

#include "platform/args.h"
#include "platform/clock.h"
#include "platform/os.h"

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
#include "start_options.h"
#include "ui/cursor.h"
#include "ui/dialog_box.h"
#include "ui/hud.h"
#include "ui/inventory.h"
#include "ui/main_menu.h"
#include "ui/pie_menu.h"
#include "ui/ui_assets.h"
#include "ui/world_map.h"
#include "view_loop.h"

namespace silver {
namespace {

using namespace silver::ui;

struct ViewOptions {
    std::string data;
    std::string log;
    std::string view;  // menu, demo, dialog, font, map
    std::string arg;   // Dialog oder Schrift
    std::string page;  // -menu-page / -ui-page
    int steps = 0;     // -ui-steps
    ViewShot out;      // -scale, -quit, -shot, -shot-at
    int mouse_x = -1, mouse_y = -1;
};

ViewOptions parse_view_options() {
    ViewOptions o;
    for (int i = 1; i < process_argc(); ++i) {
        std::string a = process_argv()[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= process_argc()) throw BadOption("Wert fehlt nach " + a);
            return process_argv()[++i];
        };
        if (a == "-data")
            o.data = next();
        else if (a == "-log")
            o.log = option_path(a, next());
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
        else if (parse_view_shot(a, next, o.out))
            continue;
        else if (a == "-mouse")
            std::sscanf(next().c_str(), "%d,%d", &o.mouse_x, &o.mouse_y);
        else if (a == "-background")
            continue;  // wirkt über SILVER_BACKGROUND (app/main.cpp)
        else
            throw BadOption("unbekannte Option " + a);
    }
    if (o.data.empty()) o.data = executable_dir();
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
    david.shots = 3;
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
    bow.shows_shots = true;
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
    for (auto& list : p.items)
        for (size_t i = 0; i < list.size(); ++i) list[i].slot = int(i);
    for (size_t i = 0; i < p.potions.size(); ++i) p.potions[i].slot = int(i);
    // Inventar: dieselben Gegenstände in den zehn Spalten
    const std::vector<ItemView>* columns[kInventoryColumns] = {
        &p.items[size_t(C::MagicOrbs)],  &p.items[size_t(C::Ranged)],
        &p.items[size_t(C::MagicItems)], &p.story,
        &p.items[size_t(C::Shields)],    &p.items[size_t(C::HandWeapons)],
        &p.items[size_t(C::Specials)],   &p.potions,
        &p.items[size_t(C::Food)],       &p.keys};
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

// Die Ansichten von run_ui_view: was die Befehlszeile verlangt, je Takt Eingabe und Bild.
class UiViewer {
public:
    explicit UiViewer(const ViewOptions& opt);
    int run();

private:
    void open_menu();
    void open_demo();
    void open_dialog();
    void open_font();
    void set_demo_page(const std::string& p);
    void update(const UiInput& in, double t);
    void update_menu(const UiInput& in);
    void update_demo(const UiInput& in, double t);
    void update_demo_map(const UiInput& in);
    void update_hud(const UiInput& in, double t);
    void update_inventory(const UiInput& in, double t);
    void update_pie(const UiInput& in, double t);
    void update_map(const UiInput& in);
    void update_dialog(const UiInput& in);

    Session ss_;
    ViewOptions& opt_;
    const UiAssets& assets_;
    Surface screen_{640, 480};
    std::unique_ptr<MainMenu> menu_;
    std::unique_ptr<Hud> hud_;
    std::unique_ptr<PieMenu> pie_;
    std::unique_ptr<InventoryWindow> inventory_;
    std::unique_ptr<WorldMap> map_;
    std::unique_ptr<DialogPanel> dialog_;
    RawImage background_;
    PartyView party_;
    std::vector<std::string> demo_pages_ = {"hud", "pie", "orbs", "backpack", "inventar", "map"};
    size_t demo_page_ = 0;
    std::vector<std::string> fonts_ = {"font", "systfont", "smalfont", "mapfont", "medfont", "sysfont2"};
    size_t font_index_ = 0;
    DialogScript dialog_script_;
    bool running_ = true;
};

UiViewer::UiViewer(const ViewOptions& o) : ss_(o), opt_(ss_.opt), assets_(ss_.assets) {
    log_line("silver.exe Oberfläche (%s), Daten: %s", opt_.view.c_str(), ss_.data.root().c_str());
    if (opt_.view == "menu")
        open_menu();
    else if (opt_.view == "demo")
        open_demo();
    else if (opt_.view == "map")
        map_.reset(new WorldMap(assets_));
    else if (opt_.view == "dialog")
        open_dialog();
    else if (opt_.view == "font")
        open_font();
}

int UiViewer::run() {
    Window win("Silver (re-silver) Oberfläche", 640 * opt_.out.scale, 480 * opt_.out.scale);
    win.set_escape_closes(opt_.view == "font" || opt_.view == "dialog");
    win.set_cursor_hidden(true);
    InputTracker tracker;
    const uint32_t start = tick_ms();
    while (running_ && win.pump_messages()) {
        const double t = seconds_between(start, tick_ms());
        const UiInput in = tracker.poll(win, screen_.width(), screen_.height(), opt_, t);
        ss_.cursor.set_kind(MouseCursor::Arrow);
        update(in, t);
        ss_.cursor.update(t);
        ss_.cursor.draw(screen_, assets_.palette(), in.mouse_x, in.mouse_y);
        if (!finish_view_frame(win, screen_, t, opt_.out)) break;
    }
    win.set_cursor_hidden(false);
    return 0;
}

void UiViewer::open_menu() {
    menu_.reset(new MainMenu(assets_));
    std::vector<SaveSlot> slots(10);
    slots[0] = {"Haven - " + assets_.strings().get("REB_CAMP"), true};
    slots[1] = {"Gno - " + assets_.strings().get("LIB_ENT"), true};
    menu_->set_save_slots(slots);
    const std::string& p = opt_.page;
    if (p == "load")
        menu_->open(MainMenu::Page::Load);
    else if (p == "options")
        menu_->open(MainMenu::Page::Options);
    else if (p == "prefs")
        menu_->open(MainMenu::Page::Prefs);
    else if (p == "sound")
        menu_->open(MainMenu::Page::Sound);
    else if (p == "quit")
        menu_->open(MainMenu::Page::ConfirmQuit);
}

void UiViewer::open_demo() {
    hud_.reset(new Hud(assets_));
    pie_.reset(new PieMenu(assets_));
    inventory_.reset(new InventoryWindow(assets_));
    map_.reset(new WorldMap(assets_));
    party_ = demo_party();
    if (!load_room_background(ss_.data, "verdante/davhouse", &background_))
        load_room_background(ss_.data, "gno/boilarea", &background_);
    set_demo_page(opt_.page.empty() ? "pie" : opt_.page);
}

// -dialog gebiet/raum[:ereignis[:auslöser[:thema]]]
void UiViewer::open_dialog() {
    std::vector<std::string> parts;
    size_t st = 0;
    while (true) {
        size_t c = opt_.arg.find(':', st);
        parts.push_back(opt_.arg.substr(st, c == std::string::npos ? std::string::npos : c - st));
        if (c == std::string::npos) break;
        st = c + 1;
    }
    const std::string room = parts[0];
    const std::string name = room.substr(room.find_last_of('/') + 1);
    std::vector<uint8_t> eng = read_file(ss_.data.path("levels/" + room + "/" + name + ".eng"));
    Dialog d = parse_dialog({eng.data(), eng.size()});
    std::string event = parts.size() > 1 ? parts[1] : (d.events.empty() ? "" : d.events[0].name);
    std::string trigger = parts.size() > 2 ? parts[2] : "";
    size_t topic = parts.size() > 3 ? size_t(std::atoi(parts[3].c_str())) : 0;
    for (const std::string& e : dialog_events(d)) log_line("  Ereignis %s", e.c_str());
    dialog_script_ = build_dialog(d, event, trigger, topic);
    dialog_.reset(new DialogPanel(assets_));
    dialog_->start(dialog_script_);
    load_room_background(ss_.data, room, &background_);
    for (const DialogStep& s : dialog_script_.steps)
        log_line("  %s %s %s: %s", s.kind == DialogStep::Action ? "Aktion" : "Antwort", s.name.c_str(),
                 s.speaker.c_str(), s.text.c_str());
    for (int i = 0; i < opt_.steps && dialog_->active(); ++i) {
        DialogAction a = dialog_->advance();
        while (dialog_->active() && a.kind == DialogAction::Action) a = dialog_->advance();
    }
}

void UiViewer::open_font() {
    std::string n = opt_.arg;
    size_t slash = n.find_last_of("/\\");
    if (slash != std::string::npos) n = n.substr(slash + 1);
    size_t dot = n.find_last_of('.');
    if (dot != std::string::npos) n = n.substr(0, dot);
    fonts_.insert(fonts_.begin(), n);
    assets_.font(n);  // früh laden, damit Fehler vor dem Fenster kommen
}

void UiViewer::set_demo_page(const std::string& p) {
    pie_->open(320, 240);
    if (p == "orbs") pie_->enter(PieCategory::MagicOrbs);
    if (p == "backpack") pie_->enter(PieCategory::Backpack);
    for (size_t i = 0; i < demo_pages_.size(); ++i)
        if (demo_pages_[i] == p) demo_page_ = i;
}

void UiViewer::update(const UiInput& in, double t) {
    if (menu_) {
        update_menu(in);
    } else if (hud_) {
        update_demo(in, t);
    } else if (map_) {
        update_map(in);
    } else if (dialog_) {
        update_dialog(in);
    } else if (opt_.view == "font") {
        if (in.key(kKeyNext) || in.key(kKeyPrior))
            font_index_ = (font_index_ + (in.key(kKeyNext) ? 1 : fonts_.size() - 1)) % fonts_.size();
        draw_font_table(screen_, assets_, fonts_[font_index_]);
    }
}

void UiViewer::update_menu(const UiInput& in) {
    const bool on_main = menu_->page() == MainMenu::Page::Main;
    MenuAction a = menu_->update(in);
    if (a.kind == MenuAction::Quit) running_ = false;
    if (a.kind == MenuAction::NewGame) log_line("Menü: Neues Spiel");
    if (a.kind == MenuAction::Load) log_line("Menü: Laden Platz %d", a.slot);
    if (a.kind == MenuAction::SettingsChanged)
        log_line("Menü: Einstellungen Helligkeit %d, Dialog %d", menu_->settings().brightness,
                 menu_->settings().dialogue);
    if (on_main && in.key(kKeyEscape)) running_ = false;
    menu_->draw(screen_);
}

void UiViewer::update_demo(const UiInput& in, double t) {
    if (in.key(kKeyNext) || in.key(kKeyPrior)) {
        size_t n = demo_pages_.size();
        demo_page_ = (demo_page_ + (in.key(kKeyNext) ? 1 : n - 1)) % n;
        set_demo_page(demo_pages_[demo_page_]);
    }
    const std::string& page = demo_pages_[demo_page_];
    if (page == "map") {
        update_demo_map(in);
        return;
    }
    draw_background(screen_, background_);
    if (page == "hud")
        update_hud(in, t);
    else if (page == "inventar")
        update_inventory(in, t);
    else
        update_pie(in, t);
}

void UiViewer::update_demo_map(const UiInput& in) {
    MapAction a = map_->update(in);
    if (a.kind == MapAction::Travel)
        log_line("Karte: Reise nach %s/%s", map_->locations()[size_t(a.location)].area.c_str(),
                 map_->locations()[size_t(a.location)].room.c_str());
    if (a.kind == MapAction::Close) set_demo_page("hud");
    if (map_->location_at(in.mouse_x, in.mouse_y) >= 0) ss_.cursor.set_kind(MouseCursor::Point);
    map_->draw(screen_);
}

void UiViewer::update_hud(const UiInput& in, double t) {
    HudAction a = hud_->update(in, party_);
    if (a.kind == HudAction::SelectHero)
        for (size_t i = 0; i < party_.heroes.size(); ++i) {
            party_.heroes[i].primary = int(i) == a.hero;
            party_.heroes[i].selected = party_.heroes[i].selected || int(i) == a.hero;
        }
    if (in.right_pressed) set_demo_page("pie");
    if (in.key(kKeyM)) set_demo_page("map");
    if (in.key(kKeyEscape)) running_ = false;
    for (int i = 0; i < int(party_.heroes.size()); ++i)
        if (hud_->portrait_rect(i).contains(in.mouse_x, in.mouse_y)) ss_.cursor.set_kind(MouseCursor::Point);
    hud_->draw(screen_, party_, t);
}

void UiViewer::update_inventory(const UiInput& in, double t) {
    hud_->draw(screen_, party_, t);
    InventoryAction a = inventory_->update(in, party_);
    if (a.kind == InventoryAction::Close) set_demo_page("pie");
    if (a.kind == InventoryAction::OpenMap) set_demo_page("map");
    if (a.kind == InventoryAction::CycleHero) party_.current = (party_.current + 1) % int(party_.heroes.size());
    inventory_->draw(screen_, party_);
}

void UiViewer::update_pie(const UiInput& in, double t) {
    hud_->draw(screen_, party_, t);
    PieAction a = pie_->update(in, party_);
    if (pie_->over_center()) ss_.cursor.set_kind(MouseCursor::Hero);
    if (a.kind == PieAction::Close) set_demo_page("hud");
    if (a.kind == PieAction::OpenInventory) set_demo_page("inventar");
    if (a.kind == PieAction::CycleHero) party_.current = (party_.current + 1) % int(party_.heroes.size());
    if (a.kind == PieAction::Use) {
        // Demo-Logik: Ausrüsten schaltet um (bei Waffen, Schilden, Kugeln nur eins zugleich)
        log_line("Kreismenü: benutze %d", a.item_id);
        auto& list = a.backpack ? party_.potions : party_.items[size_t(a.category)];
        for (ItemView& it : list) it.equipped = it.id == a.item_id ? !it.equipped : false;
    }
    pie_->draw(screen_, party_);
}

void UiViewer::update_map(const UiInput& in) {
    MapAction a = map_->update(in);
    if (a.kind == MapAction::Close) running_ = false;
    if (a.kind == MapAction::Travel)
        log_line("Karte: Reise nach %s/%s", map_->locations()[size_t(a.location)].area.c_str(),
                 map_->locations()[size_t(a.location)].room.c_str());
    if (map_->location_at(in.mouse_x, in.mouse_y) >= 0) ss_.cursor.set_kind(MouseCursor::Point);
    map_->draw(screen_);
}

void UiViewer::update_dialog(const UiInput& in) {
    DialogAction a = dialog_->update(in);
    if (a.kind == DialogAction::Action) log_line("Dialog: Aktion %s", a.name.c_str());
    if (a.kind == DialogAction::Answer) log_line("Dialog: Antwort %s %s", a.name.c_str(), a.yes ? "ja" : "nein");
    if (a.kind == DialogAction::Finished || (!dialog_->active() && in.left_pressed)) dialog_->start(dialog_script_);
    draw_background(screen_, background_);
    dialog_->draw(screen_);
    ss_.cursor.set_kind(MouseCursor::Talk);
}

}  // namespace

bool ui_view_requested() {
    for (int i = 1; i < process_argc(); ++i) {
        std::string a = process_argv()[i];
        if (a == "-menu" || a == "-ui-demo" || a == "-dialog" || a == "-font" || a == "-map") return true;
    }
    return false;
}

int run_ui_view() {
    const ViewOptions opt = parse_view_options();
    open_start_log(opt.log);
    UiViewer viewer(opt);
    return viewer.run();
}

}  // namespace silver

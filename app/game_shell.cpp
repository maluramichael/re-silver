#include "game_shell.h"

#include "platform/args.h"
#include "platform/clock.h"
#include "platform/os.h"
#include "platform/start_mode.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/image.h"
#include "audio/audio_device.h"
#include "coop/protocol.h"
#include "core/file.h"
#include "core/log.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/input_script.h"
#include "game/internal_menu.h"
#include "game/magic.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game/shell_flow.h"
#include "game/snapshots.h"
#include "game/story.h"
#include "game/teleport.h"
#include "game/window_input.h"
#include "game_coop.h"
#include "game_items_ui.h"
#include "game_story.h"
#include "game_view.h"
#include "gfx/surface.h"
#include "log_head.h"
#include "mods/mod_set.h"
#include "platform/window.h"
#include "re/perf.h"
#include "re/timeline.h"
#include "ui/credits.h"
#include "ui/cursor.h"
#include "ui/game_menu.h"
#include "ui/main_menu.h"
#include "ui/ui_assets.h"
#include "video_view.h"
#include "world/exits.h"
#ifdef _WIN32
#include "game_check.h"
#endif

namespace silver {

using namespace silver::game;
using State = ShellFlow::State;

// Ohne -data: neben der Exe, sonst launcher.ini oder GOG (setup/game_check.h, Karte 4030). macOS: neben dem Programm.
std::string default_data_dir() {
#ifdef _WIN32
    std::string exe = exe_directory();
    wchar_t wide[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, exe.c_str(), -1, wide, MAX_PATH);
    const std::wstring dir = setup::pick_game_dir(wide, setup::find_gog_dir());
    if (dir == wide) return exe;
    char narrow[MAX_PATH * 3] = {};  // UTF-8 (app/utf8.manifest): up to three bytes per character
    WideCharToMultiByte(CP_ACP, 0, dir.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
    return narrow;
#else
    return exe_directory();
#endif
}

namespace {

struct Options {
    std::string data;
    bool direct = false;  // -game: sofort im Spiel, ohne Menüs und silver.ini
    GameStart start;
    bool skip_intro = false;  // -skipintro (auch -no-intro): Firmenlogo und Intro überspringen, überstimmt silver.ini
    bool play_intro = false;  // -playintro: Filme wie im Original, überstimmt silver.ini
    std::string saves;
    std::string ini;
    bool ini_given = false;
    bool mute = false;
    int scale = 0;  // 0: aus silver.ini, bei -game 1
    std::string input;
    double quit_after = 0;
    std::string shot;
    double shot_at = 1;
    // Zeitraffer und Aufnahme an festen Takten (docs/module-ablauf.md, Speed-Modus)
    int speed = 1;             // -speed n: n Logikschritte je Bild
    bool headless = false;     // -headless: kein Warten, kein Ton, gezeichnet nur an Aufnahme-Takten
    long long shot_tick = -1;  // -shot-tick n: -shot nach Logiktakt n statt nach der Uhr
    long long quit_tick = -1;  // -quit-tick n: Ende nach Logiktakt n
    std::string snapshot;      // -snapshot datei.sav: Stand an -snapshot-tick, ohne ihn am Ende
    long long snapshot_tick = -1;
    std::string snapshot_dir;  // -snapshot-dir ordner: ein Stand je Raumwechsel
    bool autopilot = false;    // -autopilot: Filme, Dialoge und Fragen durchklicken (game/autopilot.h)
    uint32_t seed = 1;         // -autopilot-seed n: Startwert des Zufalls (game/game_session.h), 1 ist die Vorgabe
    bool combat_bot = false;   // -combat-bot: Autopilot im Spiel (app/game_combat.h), für Bildbelege
    bool magic_modern = false;
    std::string controls;    // -controls classic|modern: überschreibt "controls" aus silver.ini
    std::string output;      // -output gdi|d3d9: überschreibt "renderer" aus silver.ini
    std::string res;         // -res WxH: überschreibt "width" und "height"
    bool coop_host = false;  // -coop-host: open the game for others at once (docs/coop.md)
    std::string coop_join;   // -coop-join <address>: into the game of this host, without the menus
    int sharp = 0;           // -sharp 2..4|auto: überschreibt "scharf" aus silver.ini (Szene in Ausgabeauflösung)
};

Options parse_options() {
    Options o;
    for (int i = 1; i < process_argc(); ++i) {
        const std::string a = process_argv()[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= process_argc()) throw std::runtime_error("Wert fehlt nach " + a);
            return process_argv()[++i];
        };
        auto number = [&]() { return std::atoi(next().c_str()); };
        if (a == "-shell")
            continue;
        else if (a == "-game") {
            o.direct = true;
            if (i + 1 < process_argc() && process_argv()[i + 1][0] != '-') o.start.room = process_argv()[++i];
        } else if (a == "-data")
            o.data = next();
        else if (a == "-skipintro" || a == "-no-intro")
            o.skip_intro = true;
        else if (a == "-playintro")
            o.play_intro = true;
        else if (a == "-saves")
            o.saves = next();
        else if (a == "-ini")
            o.ini = next(), o.ini_given = true;
        else if (a == "-mute")
            o.mute = true;
        else if (a == "-scale")
            o.scale = number();
        else if (a == "-input")
            o.input = next();
        else if (a == "-quit")
            o.quit_after = std::atof(next().c_str());
        else if (a == "-shot")
            o.shot = next();
        else if (a == "-shot-at")
            o.shot_at = std::atof(next().c_str());
        else if (a == "-load")
            o.direct = true, o.start.load = next();
        else if (a == "-snapshot")
            o.snapshot = next();
        else if (a == "-snapshot-tick")
            o.snapshot_tick = std::atoll(next().c_str());
        else if (a == "-snapshot-dir")
            o.snapshot_dir = next();
        else if (a == "-speed")
            o.speed = std::max(1, number());
        else if (a == "-headless")
            o.headless = true;
        else if (a == "-shot-tick")
            o.shot_tick = std::atoll(next().c_str());
        else if (a == "-quit-tick")
            o.quit_tick = std::atoll(next().c_str());
        else if (a == "-combat-bot")
            o.combat_bot = true;
        else if (a == "-autopilot")
            o.autopilot = true;
        else if (a == "-autopilot-seed")
            o.seed = uint32_t(std::strtoul(next().c_str(), nullptr, 10));
        else if (a == "-output")
            o.output = next();
        else if (a == "-res")
            o.res = next();
        else if (a == "-sharp") {
            const std::string v = next();
            o.sharp = v == "auto" ? -1 : std::atoi(v.c_str());
        } else if (a == "-coop-host")
            o.coop_host = true;
        else if (a == "-coop-join")
            o.coop_join = next();
        else if (a == "-controls")
            o.controls = next();
        else if (a == "-background")
            continue;  // wirkt über SILVER_BACKGROUND (app/main.cpp)
        else if (a == "-arrive")
            o.start.arrive = number();
        else if (a == "-state")
            o.start.state = number();
        else if (a == "-hero")
            o.start.heroes.push_back(next());
        else if (a == "-enemy")
            o.start.enemies.push_back(next());
        else if (GameItemsUi::is_option(a))
            o.start.items.push_back(a), o.start.items.push_back(next());
        else if (a == "-orbs") {
            const std::string v = next();
            if (v == "all")
                for (int k = 0; k < kOrbCount; ++k) o.start.orbs.push_back(k);
            else {
                std::stringstream ss(v);
                std::string item;
                while (std::getline(ss, item, ',')) o.start.orbs.push_back(std::atoi(item.c_str()));
            }
        } else if (a == "-orb-level")
            o.start.orb_level = number();
        else if (a == "-magic-modern")
            o.magic_modern = true;
        else
            throw std::runtime_error("unbekannte Option für das Spiel: " + a);
    }
    if (o.snapshot_tick >= 0 && o.snapshot.empty())
        throw std::runtime_error("-snapshot-tick braucht -snapshot datei.sav");
    if (o.shot_tick >= 0 && o.shot.empty()) throw std::runtime_error("-shot-tick braucht -shot datei.bmp");
    if (o.data.empty()) o.data = default_data_dir();
    if (o.saves.empty()) o.saves = SaveStore::default_dir();
    if (o.ini.empty()) o.ini = default_settings_path();
    return o;
}

// ---------------------------------------------------------------------------------------------------------

// Getippte Zeichen aus den Tasten dieses Bilds (Namen der Spielstände). Windows-1252 wie die Schriften.
std::string typed_from_keys(const ui::UiInput& in, bool shift) {
    std::string s;
    for (int k = 'A'; k <= 'Z'; ++k)
        if (in.key(k)) s += char(shift ? k : k - 'A' + 'a');
    for (int k = '0'; k <= '9'; ++k)
        if (in.key(k) || in.key(k - '0' + VK_NUMPAD0)) s += char(k);
    if (in.key(VK_SPACE)) s += ' ';
    if (in.key(VK_OEM_MINUS)) s += shift ? '_' : '-';
    if (in.key(VK_OEM_PERIOD) || in.key(VK_DECIMAL)) s += '.';
    if (in.key(VK_OEM_COMMA)) s += ',';
    return s;
}

// Lesbarer Ort zu "gebiet/raum": Raumname aus global.eng, wenn es ihn gibt (DAVHOUSE "Davids Haus"), sonst das Gebiet
// (VERDANTE, GNO, ...) mit dem Ordnernamen des Raums.
std::string place_name(const ui::UiStrings& t, const std::string& room) {
    const size_t slash = room.find('/');
    std::string zone = room.substr(0, slash),
                name = slash == std::string::npos ? std::string() : room.substr(slash + 1);
    auto upper = [](std::string s) {
        for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
        return s;
    };
    if (!name.empty() && t.has(upper(name))) return t.get(upper(name));
    const std::string z = t.has(upper(zone)) ? t.get(upper(zone)) : zone;
    return name.empty() ? z : z + " (" + name + ")";
}

std::vector<ui::SaveSlotView> slot_views(const SaveStore& store, const ui::UiStrings& t) {
    std::vector<ui::SaveSlotView> out;
    for (const SaveStore::Entry& e : store.list()) {
        ui::SaveSlotView v;
        v.used = e.used;
        v.broken = e.broken;
        v.name = e.info.name;
        v.place = place_name(t, e.info.room);
        v.date = format_save_time(e.info.saved_at);
        v.play_time = format_play_time(e.info.ticks);
        v.preview_w = e.preview.width, v.preview_h = e.preview.height;
        v.preview = e.preview.pixels;
        if (e.broken) log_line("Spielstand %s: %s", store.path(int(out.size())).c_str(), e.error.c_str());
        out.push_back(std::move(v));
    }
    return out;
}

// Meldung der Speichern- und Laden-Seite: deutsch die der Ausnahme, sonst ein englischer Satz (Einzelheit im Log).
std::string failure_message(const ui::UiAssets& assets, ui::Own own, const std::exception& e) {
    return assets.lang() == ui::Lang::German ? std::string(e.what()) : assets.own(own);
}

void apply_brightness(const Surface& in, Surface& out, const unsigned char lut[256], bool identity) {
    const uint32_t* s = in.pixels();
    uint32_t* d = out.pixels();
    const size_t n = size_t(in.width()) * in.height();
    if (identity) {
        std::copy(s, s + n, d);
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        const uint32_t c = s[i];
        d[i] = (uint32_t(lut[(c >> 16) & 0xff]) << 16) | (uint32_t(lut[(c >> 8) & 0xff]) << 8) | lut[c & 0xff];
    }
}

}  // namespace

// The game unless the command line asks for a viewer (platform/start_mode.h).
bool game_requested() {
    return starts_game(std::vector<std::string>(process_argv() + 1, process_argv() + process_argc()));
}

int run_game() {
    const Options opt = parse_options();
    log_open(path_join(exe_directory(), "silver.log"));
    for (const std::string& line : setup::log_head(opt.data)) log_line("%s", line.c_str());
    // The last "Step:" line of a log that ends early says where the start stopped.
    log_line("Step: settings and mods");
    GameData data(opt.data);
    std::vector<std::string> warnings;
    // Hintergrundmodus ohne ausdrückliches -ini: silver.ini neben der Exe weder lesen noch schreiben, Testläufe
    // sollen die Einstellungen des Spielers nicht ändern (re-playbook Abschnitt 18). -game liest sie nie.
    const bool persist = opt.ini_given || (!opt.direct && !background_mode());
    Settings settings = persist ? load_settings(opt.ini, &warnings) : Settings();
    for (const std::string& w : warnings) log_line("%s: %s", opt.ini.c_str(), w.c_str());
    if ((opt.sharp >= 2 && opt.sharp <= 4) || opt.sharp == -1) settings.sharp = std::max(opt.sharp, 0);
    if (opt.output == "gdi" || opt.output == "d3d9") settings.direct3d = opt.output == "d3d9";
    parse_resolution(opt.res, settings.output_width, settings.output_height);
    if (opt.controls == "modern")
        settings.controls = Settings::ControlScheme::Modern;
    else if (opt.controls == "classic")
        settings.controls = Settings::ControlScheme::Classic;
    // Mods (docs/modding.md): im Original-Modus nichts. Die Dateien überlagern vor dem ersten Lesen der Spieldaten, die
    // Lua-Skripte gehen an jedes neue GameView (configure). Entscheidung beim Start, eine Änderung gilt ab dem
    // nächsten.
    const std::shared_ptr<const mods::ModSet> mod_set = mods::ModSet::load(
        mods::default_mods_dir(), settings.original_mode ? mods::LoadMode::Original : mods::LoadMode::Normal);
    mod_set->log_summary();
    data.set_overlay(mod_set->overlay());
    if (opt.direct)
        log_line("silver.exe Spiel, Daten: %s, Raum %s", data.root().c_str(),
                 !opt.start.load.empty()  ? opt.start.load.c_str()
                 : opt.start.room.empty() ? "(neues Spiel)"
                                          : opt.start.room.c_str());
    else
        log_line("silver.exe Ablauf, Daten %s, Spielstände %s, Einstellungen %s", data.root().c_str(),
                 opt.saves.c_str(), opt.ini.c_str());

    const int out_w = 640, out_h = 480;  // Menüs, Filme, Seiten; das Spiel darf breiter sein (Settings::aspect)
    const int scale = opt.scale > 0               ? opt.scale
                      : opt.direct                ? 1
                      : settings.window_scale > 0 ? settings.window_scale
                                                  : Window::fitting_scale(settings.view_max_width(), out_h);
    const bool sized = opt.scale <= 0 && settings.output_width > 0 && settings.output_height > 0;
    log_line("Step: window");
    re::perf::Display perf;  // before the window, which draws it
    Window win("Silver (re-silver)", sized ? settings.output_width : settings.view_max_width() * scale,
               sized ? settings.output_height : out_h * scale);
    win.set_exclusive_size(settings.output_width, settings.output_height);
    if (!opt.direct) win.set_escape_closes(false);  // -game: Esc beendet
    // Anzeige aus silver.ini (docs/module-anzeige.md); Alt+Enter schaltet um, gespeichert unten im Spielbild.
    win.set_presentation(settings.integer_scaling, settings.blur_borders);
    win.set_output(settings.direct3d, settings.filter == Settings::Filter::Smooth);
    win.set_content_size(settings.view_max_width(), out_h);
    win.set_overlay(&perf);
    perf.set_target_fps(kTicksPerSecond);  // the rate of the game's logic
    auto apply_performance_display = [&]() {
        perf.set_level(settings.performance_display);
        perf.set_corner(settings.performance_corner);
    };
    apply_performance_display();
    win.set_cursor_hidden(true);  // das Spiel zeichnet seinen Zeiger selbst (ui::MouseCursor, GameView::draw)
    win.set_fullscreen_kind(settings.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless);
    if (settings.fullscreen)
        win.set_mode(settings.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless);
    log_line("Step: sound");
    std::unique_ptr<AudioDevice> device;
    if (!opt.mute && !opt.headless) {
        device.reset(new AudioDevice(win.handle(), data));
        apply_audio_settings(settings, *device);
    }

    log_line("Step: menu data");
    ui::UiAssets assets(data);
    ui::MainMenu menu(assets);
    menu.set_key_rows(menu_key_rows(assets.lang()));
    menu.set_settings(to_menu(settings));
    ui::MainMenu options(assets);  // Optionen im Spiel: dieselben Seiten über dem Spiel
    options.set_key_rows(menu_key_rows(assets.lang()));
    options.set_show_title(false);
    ui::GameMenu game_menu(assets);
    ui::SaveLoadPage page(assets);
    CoopShell coop(assets);
    std::string host_movie;  // guest: the movie the host is showing
    ui::MouseCursor cursor(assets.sprites("mouse"));
    SaveStore store(opt.saves);
    const std::vector<uint8_t> title_file = read_file(data.path("levels/menu.raw"));
    const RawImage title = parse_raw({title_file.data(), title_file.size()});

    // Eine Zeitbasis: Logiktakte zu 1/30 s. Eingabefolge, Oberfläche und Filme richten sich danach, nicht nach der Uhr;
    // die Uhr bestimmt nur, wie viele Takte fällig sind. Der Zähler läuft auch, wenn die Spiellogik steht.
    re::Timeline clock(kTicksPerSecond, 10);
    ShellFlow flow;
    flow.set_save_allowed(settings.save_allowed());
    if (opt.coop_host) coop.host(settings);
    if (!opt.coop_join.empty()) {
        flow.open_coop();
        coop.open_page(ui::CoopPage::Mode::MainMenu, settings);
        coop.join(opt.coop_join, coop::kGamePort, settings);
    } else if (opt.direct)
        flow.new_game();
    else
        flow.start(!skip_startup_movies(settings, opt.skip_intro, opt.play_intro));

    std::unique_ptr<GameView> game;
    std::unique_ptr<VideoView> video;
    std::unique_ptr<ui::Credits> credits;
    // Filme und Spielende aus den Raumskripten (MovieSink, docs/module-handlung.md).
    MovieRequests story_movies;
    std::vector<InputEvent> pending;  // Eingriffe in die Session aus der Eingabefolge: im nächsten Spieltakt

    double video_start = 0;
    bool movie_failed = false;
    Snapshots snapshots(opt.snapshot_dir);
    SavePreview preview;  // Bild des Spiels beim Öffnen des Spielmenüs, für den nächsten Spielstand

    Surface screen(out_w, out_h), shown(out_w, out_h);
    bool output_logged = false;
    // Bildbeleg: unter Direct3D 9 das, was die Ausgabe zeigt (Fenstergröße), sonst das Spielbild.
    auto save_shot = [&](const std::string& f) {
        if (!opt.headless) win.present(shown);
        Surface out(1, 1);
        (win.read_presented(out) ? out : shown).save_bmp(f);
    };
    unsigned char lut[256];
    brightness_table(settings.brightness, lut);

    const bool scripted = !opt.input.empty();
    // Internes Menü (F10, game/internal_menu.h): nie im Hintergrundmodus (nur mit SILVER_MENU_TEST, für Tests), im
    // Autopiloten oder bei Eingabefolge.
    InternalMenu imenu;
    imenu.set_assets(assets);
    MenuRun menu_run;
    menu_run.background = background_mode(), menu_run.autopilot = opt.autopilot, menu_run.combat_bot = opt.combat_bot;
    menu_run.scripted = scripted, menu_run.headless = opt.headless, menu_run.test_switch = internal_menu_test_switch();
    imenu.set_allowed(internal_menu_allowed(menu_run));
    perf.set_allowed(performance_display_allowed(menu_run, !opt.shot.empty()));
    if (settings.menu_cheats()) imenu.set_teleporter(teleport_areas(data, load_level_table(data)));
    InputPlayer player(scripted ? parse_input_script(read_input_script(opt.input)) : std::vector<InputEvent>());
    // Feste Schritte (Eingabefolge, Zeitraffer, Takt-Schalter): je Schritt genau ein Logiktakt, die Uhr bremst nur. So
    // ergibt dieselbe Eingabe am selben Takt dasselbe Bild, bei jedem Tempo und kopflos.
    const bool fixed =
        scripted || opt.speed > 1 || opt.headless || opt.shot_tick >= 0 || opt.quit_tick >= 0 || opt.snapshot_tick >= 0;
    if (opt.headless && opt.quit_tick < 0 && opt.quit_after <= 0 && !player.quits())
        throw std::runtime_error("-headless braucht ein Ende: -quit-tick, -quit oder quit in der Eingabefolge");

    double start = now_seconds();
    auto wall_now = [&]() { return now_seconds() - start; };
    double last_wall = 0;
    bool shot_done = opt.shot.empty() || opt.shot_tick >= 0;  // -shot nach der Uhr (-shot-at)
    State logged = State::Quit;
    bool running = true;
    log_line("Step: running");
    // Log des internen Menüs: Öffnen und Schließen mit Takt und Spieltakt, Trefferflächen bei Änderung (menu-smoke.py).
    bool menu_was_on = false;
    std::string menu_layout;
    auto log_menu = [&](bool menu_on) {
        if (menu_on != menu_was_on) {
            log_line("Internes Menü %s (Takt %llu, Spieltakt %lld)", menu_on ? "geöffnet" : "geschlossen",
                     (unsigned long long)clock.tick(), game ? (long long)game->session().ticks() : -1LL);
            menu_was_on = menu_on, menu_layout.clear();
        }
        if (!menu_on) return;
        std::string layout = geometry_text(imenu.geometry(out_w, out_h));
        if (layout != menu_layout) log_line("Internes Menü %s", layout.c_str()), menu_layout.swap(layout);
    };

    // Eine Stelle für Sprünge (neues Spiel, Laden, Raumwechsel auch durch goto, Film zu Ende oder übersprungen):
    // angesammelte Zeit verfällt, nichts wird nachgeholt. Wer eine eigene Position führt, hängt sich an on_jump.
    int rooms_seen = 0;
    clock.on_jump([&](const re::Timeline&) {
        last_wall = wall_now();
        rooms_seen = game ? game->session().room_changes() : 0;
    });
    auto jump = [&]() { clock.jump(clock.tick()); };

    auto persist_settings = [&]() {
        if (!persist) return;
        try {
            save_settings(opt.ini, settings);  // Handbuch S. 5: "all settings are automatically saved"
        } catch (const std::exception& e) {
            log_line("Einstellungen: %s", e.what());
        }
    };
    // Eine Änderung der Einstellungen wirkt sofort, aus dem Optionsmenü des Originals wie aus dem internen Menü.
    auto apply_settings = [&]() {
        menu.set_settings(to_menu(settings));
        options.set_settings(to_menu(settings));
        brightness_table(settings.brightness, lut);
        if (device) apply_audio_settings(settings, *device);
        if (game) game->set_energy_bars(settings.energy_always);
        if (game) game->set_menu_auto_close(settings.menu_auto_close);
        if (game) game->session().set_party_limit(settings.party_limit());
        if (game) game->set_dialogue(settings.subtitles(), settings.speech());
        if (game) game->set_modern_controls(opt.controls == "modern" || settings.modern_controls(), opt.magic_modern);
        if (game) game->set_key_bindings(settings.keys);
        flow.set_save_allowed(settings.save_allowed());
        win.set_presentation(settings.integer_scaling, settings.blur_borders);
        win.set_output(settings.direct3d, settings.filter == Settings::Filter::Smooth);
        apply_performance_display();
        const WindowMode fullscreen_kind =
            settings.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless;
        win.set_fullscreen_kind(fullscreen_kind);
        if (settings.fullscreen != (win.mode() != WindowMode::Windowed))
            win.set_mode(settings.fullscreen ? fullscreen_kind : WindowMode::Windowed);
        persist_settings();
    };
    // Breite des Bildes: im Spiel die Spielansicht (Breitbild), sonst 640.
    auto view_width = [&]() {
        return game && flow.state() == State::Playing && !imenu.is_open() ? game->play_width(settings.view_max_width())
                                                                          : out_w;
    };
    // Faktor, in dem die Szene gerastert wird (Settings::sharp): nur im laufenden Spiel ohne internes Menü.
    auto sharp_factor = [&]() {
        return game && flow.state() == State::Playing && !imenu.is_open() ? settings.sharp_factor(win.height()) : 1;
    };
    auto settings_changed = [&](const ui::MenuSettings& m) {
        from_menu(settings, m);
        apply_settings();
    };
    auto open_page = [&](ui::SaveLoadPage::Mode m) {
        if (game && game->session().has_room())
            page.set_default_name(place_name(assets.strings(), game->session().room().name));
        page.open(m, slot_views(store, assets.strings()));
    };
    auto capture_preview = [&](const InputFrame& in) {
        if (!game) return;
        // In Spielgröße zeichnen, nicht auf screen: das ist im scharfen Spiel (Faktor über 1) größer.
        Surface frame(view_width(), out_h);
        game->draw(frame, in, false);
        preview = make_preview(frame.pixels(), frame.width(), frame.height());
    };
    // Was die Zeilen "Load game" und "Save game" des internen Menüs jetzt dürfen (nicht bei -game: dort gibt es kein
    // Spielmenü).
    auto menu_context = [&]() {
        MenuContext c;
        const State st = flow.state();
        const bool in_game_menu = st == State::Playing || st == State::GameMenu;
        if (coop.is_guest()) return c;
        c.load_ok = !opt.direct && (in_game_menu || st == State::MainMenu || st == State::GameOver);
        c.save_ok = !opt.direct && in_game_menu && flow.save_allowed() && game && can_save(game->session());
        return c;
    };
    // Gewählte Zeile des internen Menüs: aus dem Spiel wie Esc zum Spielmenü, von dort die Seite (Zurück führt ins
    // Spielmenü).
    auto menu_action = [&](InternalMenu::Action a, const InputFrame& in) {
        const bool saving = a == InternalMenu::Action::SaveGame;
        if (flow.state() == State::Playing) {
            capture_preview(in);
            flow.escape();
        }
        if (saving)
            flow.open_save();
        else
            flow.open_load();
        open_page(saving ? ui::SaveLoadPage::Mode::Save : ui::SaveLoadPage::Mode::Load);
    };
    // Beim Chronisten (Skriptfunktion 302): Seite "Speichern", danach zurück ins Spiel. Gilt auch ohne
    // save_anywhere.
    auto chronicler_save = [&](const InputFrame& in) {
        capture_preview(in);
        flow.open_chronicler_save();
        open_page(ui::SaveLoadPage::Mode::Save);
    };
    // Alter Zustand verlassen: alle Stimmen enden, bevor der neue Musik und Schleifen anwirft.
    auto stop_sounds = [&]() {
        if (!device) return;
        device->stop_all();
        device->set_hold(false);
    };
    // Entwicklerzeilen des internen Menüs gelten neben den Schaltern -combat-bot und -autopilot.
    auto apply_dev = [&](GameView& v) {
        v.set_combat_bot(opt.combat_bot || imenu.combat_bot());
        v.set_autopilot(opt.autopilot || imenu.autopilot());
        v.session().set_seed(opt.seed);
    };
    auto configure = [&](GameView& v) {
        v.set_energy_bars(settings.energy_always);
        v.set_menu_auto_close(settings.menu_auto_close);
        v.session().set_party_limit(settings.party_limit());
        v.set_dialogue(settings.subtitles(), settings.speech());
        v.set_modern_controls(opt.controls == "modern" || settings.modern_controls(), opt.magic_modern);
        apply_dev(v);
        v.set_speed(opt.speed);
        story_movies = MovieRequests();
        host_movie.clear();
        v.session().set_movie_sink(&story_movies);
        if (!coop.is_guest()) v.use_mods(mod_set, settings.menu_key);  // they change the game, that is up to the host
        coop.attach(v);
    };
    auto end_game = [&]() {
        stop_sounds();
        if (game) game->log_summary();
        game.reset();
    };
    // Teleporter (game/teleport.h): into any room, from the menus as well. Writes no savegame. "As carried" keeps the
    // running game; without one, or with a dead party, it is a new one.
    auto teleport = [&](const std::string& room, Gear gear) {
        if (coop.is_guest()) return;
        const bool carried = gear != Gear::NewGame && flow.in_game() && flow.state() != State::GameOver && game &&
                             game->session().primary_actor() && !party_defeated(game->session());
        const bool from_play = flow.state() == State::Playing;
        try {
            if (carried) {
                if (!from_play) stop_sounds();
                story_movies = MovieRequests();
                game->session().debug_goto(room);
            } else {
                std::unique_ptr<GameView> v(new GameView(data, device.get()));
                stop_sounds();
                configure(*v);
                GameStart s;
                s.room = room;
                v->start(s);
                game = std::move(v);
            }
            if (gear == Gear::Everything) give_everything(game->session(), game->items());
            log_line("Teleporter: %s, equipment %d", game->session().room().name.c_str(), int(gear));
            menu.open(ui::MainMenu::Page::Main);
            flow.jumped();
            jump();
        } catch (const std::exception& e) {
            log_line("Teleporter %s: %s", room.c_str(), e.what());
            if (carried) flow.jumped(), flow.escape(), flow.main_menu();  // the game may be half way out of its room
        }
    };
    // Aufträge der Zustandsmaschine; `t` ist die Spielzeit, ab der ein Film läuft.
    auto run_requests = [&](double t) {
        for (const ShellFlow::Request& r : flow.take_requests()) {
            switch (r.kind) {
                case ShellFlow::Request::Kind::PlayMovie:
                    video.reset();
                    movie_failed = false;
                    try {
                        video.reset(new VideoView(data, r.movie, false, false));
                        if (device && opt.speed == 1) {  // ab Tempo 2 ist auch das Spiel stumm
                            // Die AVI bringen eigenen Ton mit: Musik und Stimmen des Raums enden, die Smacker
                            // (ohne Ton) lassen sie weiterlaufen.
                            if (r.movie.size() > 4 && r.movie.compare(r.movie.size() - 4, 4, ".avi") == 0)
                                stop_sounds();
                            video->start_audio(*device, fixed ? VideoView::Clock::Update : VideoView::Clock::Sound);
                        }
                        video_start = t;
                        log_line("Film %s", r.movie.c_str());
                    } catch (const std::exception& e) {
                        log_line("Film %s: %s", r.movie.c_str(), e.what());
                        movie_failed = true;  // fehlender oder kaputter Film: im nächsten Takt weiter
                    }
                    break;
                case ShellFlow::Request::Kind::NewGame:
                    stop_sounds();
                    game.reset(new GameView(data, device.get()));
                    configure(*game);
                    game->start(opt.start);
                    if (opt.start.load.empty()) log_line("Neues Spiel in %s", game->session().room().name.c_str());
                    jump();
                    break;
                case ShellFlow::Request::Kind::LoadGame:
                    try {
                        SaveGame g = store.read(r.slot);
                        std::unique_ptr<GameView> v(new GameView(data, device.get()));
                        stop_sounds();
                        v->load(g.session);
                        game = std::move(v);
                        configure(*game);
                        log_line("Spielstand %d geladen: \"%s\", %s, Takt %lld", r.slot + 1, g.info.name.c_str(),
                                 g.info.room.c_str(), (long long)g.info.ticks);
                        jump();
                    } catch (const std::exception& e) {
                        log_line("Laden: %s", e.what());
                        flow.load_failed();
                        open_page(ui::SaveLoadPage::Mode::Load);
                        page.set_message(failure_message(assets, ui::Own::LoadFailed, e));
                    }
                    break;
                case ShellFlow::Request::Kind::JoinGame:
                    stop_sounds();
                    game = std::make_unique<GameView>(data, device.get());
                    configure(*game);
                    jump();
                    break;
                case ShellFlow::Request::Kind::EndGame:
                    if (game) coop.close(game.get());
                    end_game();
                    break;
                case ShellFlow::Request::Kind::Quit:
                    running = false;
                    break;
                case ShellFlow::Request::Kind::GameMovieDone:
                    if (game && !coop.is_guest()) game->session().finish_movie();  // die Logik läuft weiter
                    jump();
                    break;
            }
        }
        if (flow.state() != State::Movie && video) video.reset();
        if (flow.state() == State::Credits && !credits) {
            try {
                credits.reset(new ui::Credits(data));
                // Musiktabelle der Exe (0x6c6708): CREDITS, volle Lautstärke, einmal (belegt).
                if (device) device->play_music("credits", 1.0f, false);
            } catch (const std::exception& e) {
                log_line("Abspann: %s", e.what());
                flow.credits_finished();
            }
        } else if (flow.state() != State::Credits && credits) {
            credits.reset();
            stop_sounds();
        }
        if (opt.direct && flow.state() == State::MainMenu) running = false;  // -game: Abspann gezeigt
        if (flow.state() != logged) {
            log_line("Ablauf: %s (Takt %llu)", state_name(flow.state()), (unsigned long long)clock.tick());
            logged = flow.state();
        }
    };
    // Co-op, once per step in every state: orders in, states out, or the other way round.
    auto exchange = [&](bool playing) {
        if (!game)
            coop.wait();
        else
            game->exchange(playing);
        if (scripted && game) coop.log_state(*game);
        if (coop.lost()) {
            flow.host_gone();
            return;
        }
        if (!game || !coop.is_guest() || host_movie == game->session().story().movie()) return;
        host_movie = game->session().story().movie();
        if (host_movie.empty())
            flow.movie_finished();  // the host has seen it or skipped it
        else
            flow.play_game_movie(host_movie);
    };
    // Bild des Zustands nach `shown` (mit Helligkeit).
    auto render = [&](const InputFrame& in) {
        const State ds = flow.state();
        const double t = in.ui.time;
        bool menu_cursor = true;
        const int width = view_width();
        const int factor = sharp_factor();
        if (screen.width() != width * factor || screen.height() != out_h * factor)
            screen = Surface(width * factor, out_h * factor), shown = Surface(width * factor, out_h * factor);
        switch (ds) {
            case State::Movie:
                screen.clear(0);
                if (video) {
                    try {
                        video->update(t - video_start);
                        video->draw(screen);
                    } catch (const std::exception& e) {
                        log_line("Film %s: %s", flow.movie().c_str(), e.what());
                        video.reset();
                        movie_failed = true;  // broken further in: skipped like one that does not open
                    }
                }
                menu_cursor = false;
                break;
            case State::MainMenu:
            case State::MainOptions:
                menu.draw(screen);
                break;
            case State::MainLoad:
                screen.clear(0);  // nur das Titelbild, ohne die Einträge des Hauptmenüs
                screen.blit(title.image, title.palette, (out_w - title.image.width) / 2,
                            (out_h - title.image.height) / 2);
                page.draw(screen);
                break;
            case State::MainCoop:
                screen.clear(0);
                screen.blit(title.image, title.palette, (out_w - title.image.width) / 2,
                            (out_h - title.image.height) / 2);
                coop.draw_page(screen);
                break;
            case State::Playing:
                if (game && factor > 1)
                    game->draw_sharp(screen, factor, in);
                else if (game)
                    game->draw(screen, in, !imenu.is_open());
                menu_cursor = false;
                break;
            case State::GameMenu:
            case State::GameOver:
            case State::GameSave:
            case State::GameLoad:
            case State::GameOptions:
            case State::GameCoop:
                if (game)
                    game->draw(screen, in, false);
                else
                    screen.clear(0);
                if (ds == State::GameMenu || ds == State::GameOver)
                    game_menu.draw(screen);
                else if (ds == State::GameOptions)
                    options.draw(screen);
                else if (ds == State::GameCoop)
                    coop.draw_page(screen);
                else
                    page.draw(screen);
                break;
            case State::Credits:
                if (credits) credits->draw(screen);
                menu_cursor = false;
                break;
            case State::Quit:
                break;
        }
        imenu.draw(screen, assets);
        if (menu_cursor || imenu.is_open()) {  // der Zeiger des Spiels bleibt auch über dem Menü (es bedient die Maus)
            cursor.set_kind(ui::MouseCursor::Arrow);
            cursor.update(t);
            cursor.draw(screen, assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
        }
        // Der Abspann setzt die Palettenstufe der Exe auf 5 (0x49b0b0), vermutet: Helligkeit in der Mitte.
        apply_brightness(screen, shown, lut, settings.brightness == 50 || ds == State::Credits);
    };
    WindowInput window_in;  // Eingabe aus dem Fenster (game/window_input.h)

    run_requests(0);
    // -quit, -shot-at und das Bremsen zählen ab hier: das Laden des ersten Spiels gehört nicht zur Laufzeit.
    start = now_seconds();
    last_wall = 0;
    InputFrame last_in;
    last_in.output_w = out_w, last_in.output_h = out_h;
    while (running && win.pump_messages()) {
        if (win.take_mode_changed()) {  // Alt+Enter: Vollbild bleibt für den nächsten Start gespeichert
            settings.fullscreen = win.mode() != WindowMode::Windowed;
            persist_settings();
        }
        // Maus nur im laufenden Spiel einfangen; Menüs, Filme und Seiten lassen sie frei.
        win.set_mouse_confined(!opt.direct && flow.state() == State::Playing && !imenu.is_open());
        // -game: Esc beendet, im Menü und im Handel ist es "zurück"
        if (opt.direct) win.set_escape_closes(!imenu.is_open() && !(game && game->trade_open()));
        const double wall = wall_now();
        int steps = fixed ? opt.speed : 1, ticks = 1;
        if (!fixed) ticks = frame_ticks(clock, last_wall, wall);
        last_wall = wall;

        for (int step = 0; step < steps && running; ++step) {
            // ---- Eingabe ----
            InputFrame in;
            in.output_w = view_width(), in.output_h = out_h;
            std::string typed;
            std::vector<InputEvent> events;
            std::vector<std::string> shots;
            bool ev_die = false, ev_end = false, ev_chron = false;
            if (scripted) {
                player.step(int64_t(clock.tick()), in, typed, events);
            } else {  // Flanken und getippte Zeichen nur im ersten Schritt eines Bilds: ein Tastendruck gilt einmal
                window_in.read(win, in, step == 0 ? WindowInput::Edges::Yes : WindowInput::Edges::No,
                               settings.left_hand_mouse);
                if (step == 0) typed = typed_from_keys(in.ui, in.shift);
            }
            in.ui.time = clock.seconds();
            if (in.ui.key(VK_F11) && perf.key(VK_F11, in.ctrl)) {  // the press is used up, game and menu do not see it
                in.ui.key_pressed[VK_F11] = false;
                in.key_down[VK_F11] = false;
                settings.performance_display = perf.level();
                imenu.refresh(settings);
                persist_settings();
            }
            for (const InputEvent& e : events) {
                switch (e.kind) {
                    case InputKind::Shot:
                        shots.push_back(e.text);
                        break;
                    case InputKind::Die:
                        ev_die = true;
                        break;
                    case InputKind::End:
                        ev_end = true;
                        break;
                    case InputKind::Chronicler:
                        ev_chron = true;
                        break;
                    case InputKind::Quit:
                        running = false;
                        break;
                    case InputKind::Snapshot:
                        snapshots.request(e.text);
                        break;
                    default:
                        pending.push_back(e);
                        break;
                }
            }
            if (opt.snapshot_tick == (long long)clock.tick()) snapshots.request(opt.snapshot);
            // Internes Menü (F10): offen gehört ihm die Eingabe, Spiel, Filme und Abspann stehen, die Uhr läuft weiter.
            const InternalMenu::Result im = imenu.update(in, settings, menu_context());
            if (im.settings_changed) apply_settings();
            if (im.dev_changed && game) apply_dev(*game);
            if (im.action == InternalMenu::Action::Teleport)
                teleport(im.room, im.gear);
            else if (im.action != InternalMenu::Action::None)
                menu_action(im.action, in);
            const bool menu_on = imenu.is_open();
            log_menu(menu_on);
            if (im.consumed) {
                in = InternalMenu::withheld(in);
                typed.clear();
            }
            if (menu_on && video) video_start += ticks / double(kTicksPerSecond);
            const bool esc = in.ui.key(VK_ESCAPE);
            const double t = in.ui.time;

            // ---- Ereignisse an den Ablauf ----
            const State st = flow.state();
            switch (st) {
                case State::Movie: {
                    const bool skip =
                        opt.autopilot || esc || in.ui.key(VK_SPACE) || in.ui.key(VK_RETURN) || in.ui.left_pressed;
                    if (skip) {
                        log_line("Film %s übersprungen", flow.movie().c_str());
                        flow.movie_finished();
                    } else if (!video) {
                        if (movie_failed)
                            flow.movie_finished();  // sonst kommt der Film erst mit den Aufträgen dieses Takts
                    } else if (t - video_start >= video->duration()) {
                        flow.movie_finished();  // dekodiert wird erst beim Zeichnen
                    }
                    break;
                }
                case State::MainMenu:
                case State::MainOptions: {
                    const ui::MenuAction a = menu.update(in.ui);
                    if (a.kind == ui::MenuAction::NewGame)
                        flow.new_game();
                    else if (a.kind == ui::MenuAction::Coop) {
                        flow.open_coop();
                        coop.open_page(ui::CoopPage::Mode::MainMenu, settings);
                    } else if (a.kind == ui::MenuAction::Quit)
                        flow.quit();
                    else if (a.kind == ui::MenuAction::SettingsChanged)
                        settings_changed(menu.settings());
                    const ui::MainMenu::Page p = menu.page();
                    if (p == ui::MainMenu::Page::Load) {
                        menu.open(ui::MainMenu::Page::Main);
                        flow.open_load();
                        open_page(ui::SaveLoadPage::Mode::Load);
                    } else if (flow.state() == State::MainMenu &&
                               (p == ui::MainMenu::Page::Options || p == ui::MainMenu::Page::Prefs ||
                                p == ui::MainMenu::Page::Sound)) {
                        flow.open_options();
                    } else if (flow.state() == State::MainOptions && p == ui::MainMenu::Page::Main) {
                        flow.back();
                    }
                    break;
                }
                case State::MainLoad:
                case State::GameLoad:
                case State::GameSave: {
                    const ui::SavePageAction a = page.update(in.ui, typed);
                    if (a.kind == ui::SavePageAction::Back) {
                        flow.back();
                        if (flow.state() == State::GameMenu)
                            game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
                        if (flow.state() == State::GameOver) game_menu.open(ui::GameMenu::Mode::GameOver, false);
                    } else if (a.kind == ui::SavePageAction::Load) {
                        flow.load(a.slot);
                    } else if (a.kind == ui::SavePageAction::Delete) {
                        const bool ok = store.remove(a.slot);
                        log_line("Spielstand %d gelöscht: %s", a.slot + 1, ok ? "ja" : "nein");
                        page.set_slots(slot_views(store, assets.strings()));
                    } else if (a.kind == ui::SavePageAction::Save && game) {
                        try {
                            const SaveGame g = save_to_slot(game->session(), store, a.slot, a.name, preview);
                            log_line("Spielstand %d gespeichert: \"%s\", %s, Takt %lld, %zu Byte Zustand", a.slot + 1,
                                     a.name.c_str(), g.info.room.c_str(), (long long)g.info.ticks, g.session.size());
                            flow.saved();
                            if (flow.state() == State::GameMenu)
                                game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
                        } catch (const std::exception& e) {
                            log_line("Speichern: %s", e.what());
                            page.set_message(failure_message(assets, ui::Own::SaveFailed, e));
                        }
                    }
                    break;
                }
                case State::Playing:
                    if (esc && !opt.direct && !(game && game->trade_open())) {
                        capture_preview(in);
                        flow.escape();
                        const bool guest = coop.is_guest();
                        game_menu.open(ui::GameMenu::Mode::Pause,
                                       !guest && flow.save_allowed() && game && can_save(game->session()), !guest);
                    } else if (ev_chron) {
                        chronicler_save(in);
                    } else if (ev_end) {
                        flow.game_completed();
                    } else if (game && !menu_on) {
                        for (const InputEvent& e : pending) {
                            try {
                                apply_input_event(game->session(), e, in);
                            } catch (const std::exception& ex) {
                                log_line("Eingabefolge: %s", ex.what());
                            }
                        }
                        pending.clear();
                        game->update(in, ticks);
                        if (game->take_pointer(in.output_w, in.ui.mouse_x, in.ui.mouse_y)) {
                            if (scripted)
                                player.set_mouse(in.ui.mouse_x, in.ui.mouse_y);
                            else
                                win.set_mouse_in(in.output_w, in.output_h, in.ui.mouse_x, in.ui.mouse_y);
                        }
                        if (game->session().room_changes() != rooms_seen) jump();
                        snapshots.step(game->session());
                        // Der Autopilot speichert nicht: die Anforderung verfällt, die Seite hielte den Lauf an.
                        if (coop.is_guest()) break;  // what follows is up to the host
                        if (game->session().story().take_save_request() && !opt.autopilot) chronicler_save(in);
                        if (!story_movies.movie.empty()) {
                            flow.play_game_movie(story_movies.movie);
                            story_movies.movie.clear();
                        } else if (story_movies.ended) {
                            story_movies.ended = false;
                            flow.game_completed();
                            break;
                        }
                        // Tod der Gruppe (CombatSystem, nach der Todesanimation) oder Ereignis "die" im Eingabeskript.
                        if (!opt.direct && (ev_die || game->party_dead() || party_defeated(game->session()))) {
                            flow.party_defeated();
                            game_menu.open(ui::GameMenu::Mode::GameOver, false);
                        }
                    }
                    break;
                case State::GameMenu:
                case State::GameOver: {
                    const ui::GameMenuAction a = game_menu.update(in.ui);
                    switch (a.kind) {
                        case ui::GameMenuAction::Resume:
                            flow.resume();
                            break;
                        case ui::GameMenuAction::Save:
                            flow.open_save();
                            open_page(ui::SaveLoadPage::Mode::Save);
                            break;
                        case ui::GameMenuAction::Load:
                            flow.open_load();
                            open_page(ui::SaveLoadPage::Mode::Load);
                            break;
                        case ui::GameMenuAction::Coop:
                            flow.open_coop();
                            coop.open_page(ui::CoopPage::Mode::ClosedGame, settings);
                            break;
                        case ui::GameMenuAction::Options:
                            flow.open_options();
                            options.set_settings(to_menu(settings));
                            options.open(ui::MainMenu::Page::Options);
                            break;
                        case ui::GameMenuAction::MainMenu:
                            flow.main_menu();
                            break;
                        case ui::GameMenuAction::Quit:
                            flow.quit();
                            break;
                        case ui::GameMenuAction::None:
                            break;
                    }
                    break;
                }
                case State::GameOptions: {
                    const ui::MenuAction a = options.update(in.ui);
                    if (a.kind == ui::MenuAction::SettingsChanged) settings_changed(options.settings());
                    if (options.page() == ui::MainMenu::Page::Main) {
                        flow.back();
                        game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
                    }
                    break;
                }
                case State::MainCoop:
                case State::GameCoop: {
                    const Settings before = settings;
                    const CoopShell::Next next = coop.update_page(in.ui, typed, settings, game.get());
                    if (!(settings == before)) persist_settings();
                    if (next == CoopShell::Next::Back) {
                        flow.back();
                        if (flow.state() == State::GameMenu)
                            game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
                    } else if (next == CoopShell::Next::NewGame) {
                        flow.new_game();
                    } else if (next == CoopShell::Next::SavedGame) {
                        flow.open_load();
                        open_page(ui::SaveLoadPage::Mode::Load);
                    } else if (coop.may_enter()) {
                        flow.join_game();
                    }
                    break;
                }
                case State::Credits:
                    // Abbrechen ist eigene Zugabe wie bei den Filmen, die Exe liest hier keine Eingabe.
                    if (opt.autopilot || esc || in.ui.key(VK_SPACE) || in.ui.key(VK_RETURN) || in.ui.left_pressed) {
                        log_line("Abspann übersprungen");
                        flow.credits_finished();
                    } else if (credits && !menu_on) {
                        for (int i = 0; i < ticks; ++i) credits->tick();
                        if (credits->done()) flow.credits_finished();
                    }
                    break;
                case State::Quit:
                    running = false;
                    break;
            }
            if (flow.state() == State::MainMenu && !game) coop.close(nullptr);  // nobody plays any more
            exchange(flow.state() == State::Playing && !menu_on);
            run_requests(t);
            if (game) game->set_running(flow.state() == State::Playing && !menu_on);
            last_in = in;
            if (opt.shot_tick == (long long)clock.tick()) shots.push_back(opt.shot);
            if (opt.quit_tick == (long long)clock.tick()) running = false;
            if (!shots.empty()) render(in);
            for (const std::string& f : shots) {
                save_shot(f);
                log_line("Bild gespeichert: %s (%s, Takt %llu%s%s)", f.c_str(), state_name(flow.state()),
                         (unsigned long long)clock.tick(), game ? ", " : "",
                         game && game->session().has_room() ? game->session().room().name.c_str() : "");
            }
            for (int i = 0; i < ticks; ++i) clock.step();
        }
        if (!opt.headless) {
            render(last_in);
            perf.frame();
            win.present(shown);
            if (!output_logged) output_logged = true, log_line("Ausgabe: %s", win.output_info().c_str());
        }

        if (!shot_done && wall >= opt.shot_at) {
            if (opt.headless) render(last_in);
            save_shot(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && wall >= opt.quit_after) break;
        if (opt.headless) {
            // so schnell die CPU kann
        } else if (fixed) {
            const double ahead = clock.seconds() / opt.speed - wall_now();
            if (ahead > 0) sleep_ms(uint32_t(ahead * 1000.0));
        } else {
            sleep_ms(5);
        }
    }
    if (!opt.snapshot.empty() && opt.snapshot_tick < 0) snapshots.request(opt.snapshot);  // am Ende des Laufs
    if (game) snapshots.step(game->session());
    if (snapshots.waiting())
        log_line("Schnappschuss nicht geschrieben: seit der Anforderung konnte nicht gespeichert werden");
    log_line("%.1f s Spielzeit in %.2f s (%llu Takte)", clock.seconds(), wall_now(), (unsigned long long)clock.tick());
    end_game();
    log_line("Ablauf beendet in %s", state_name(flow.state()));
    return 0;
}

}  // namespace silver

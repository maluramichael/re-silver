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
    std::string exe = executable_dir();
    wchar_t wide[MAX_PATH] = {};
    MultiByteToWideChar(CP_UTF8, 0, exe.c_str(), -1, wide, MAX_PATH);
    const std::wstring dir = setup::pick_game_dir(wide, setup::find_gog_dir());
    if (dir == wide) return exe;
    char narrow[MAX_PATH * 3] = {};  // UTF-8: up to three bytes per character
    WideCharToMultiByte(CP_UTF8, 0, dir.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
    return narrow;
#else
    return executable_dir();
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

constexpr int kOutW = 640, kOutH = 480;  // Menüs, Filme, Seiten; das Spiel darf breiter sein (Settings::aspect)

void apply_performance_display(re::perf::Display& perf, const Settings& settings) {
    perf.set_level(settings.performance_display);
    perf.set_corner(settings.performance_corner);
}

// silver.ini (only with `persist`), then what the command line overrides.
Settings start_settings(const Options& opt, bool persist) {
    std::vector<std::string> warnings;
    Settings settings = persist ? load_settings(opt.ini, &warnings) : Settings();
    for (const std::string& w : warnings) log_line("%s: %s", opt.ini.c_str(), w.c_str());
    if ((opt.sharp >= 2 && opt.sharp <= 4) || opt.sharp == -1) settings.sharp = std::max(opt.sharp, 0);
    if (opt.output == "gdi" || opt.output == "d3d9") settings.direct3d = opt.output == "d3d9";
    parse_resolution(opt.res, settings.output_width, settings.output_height);
    if (opt.controls == "modern")
        settings.controls = Settings::ControlScheme::Modern;
    else if (opt.controls == "classic")
        settings.controls = Settings::ControlScheme::Classic;
    return settings;
}

// Mods (docs/modding.md): im Original-Modus nichts. Die Dateien überlagern vor dem ersten Lesen der Spieldaten, die
// Lua-Skripte gehen an jedes neue GameView (configure). Entscheidung beim Start, eine Änderung gilt ab dem nächsten.
std::shared_ptr<const mods::ModSet> load_mods(const Settings& settings, GameData& data) {
    std::shared_ptr<const mods::ModSet> mod_set = mods::ModSet::load(
        mods::default_mods_dir(), settings.original_mode ? mods::LoadMode::Original : mods::LoadMode::Normal);
    mod_set->log_summary();
    data.set_overlay(mod_set->overlay());
    return mod_set;
}

void log_start(const Options& opt, const GameData& data) {
    if (opt.direct)
        log_line("silver.exe Spiel, Daten: %s, Raum %s", data.root().c_str(),
                 !opt.start.load.empty()  ? opt.start.load.c_str()
                 : opt.start.room.empty() ? "(neues Spiel)"
                                          : opt.start.room.c_str());
    else
        log_line("silver.exe Ablauf, Daten %s, Spielstände %s, Einstellungen %s", data.root().c_str(),
                 opt.saves.c_str(), opt.ini.c_str());
}

int window_scale(const Options& opt, const Settings& settings) {
    if (opt.scale > 0) return opt.scale;
    if (opt.direct) return 1;
    return settings.window_scale > 0 ? settings.window_scale : Window::fitting_scale(settings.view_max_width(), kOutH);
}

void configure_window(Window& win, re::perf::Display& perf, const Settings& settings, bool direct) {
    win.set_exclusive_size(settings.output_width, settings.output_height);
    if (!direct) win.set_escape_closes(false);  // -game: Esc beendet
    // Anzeige aus silver.ini (docs/module-anzeige.md); Alt+Enter schaltet um, gespeichert unten im Spielbild.
    win.set_presentation(settings.integer_scaling, settings.blur_borders);
    win.set_output(settings.direct3d, settings.filter == Settings::Filter::Smooth);
    win.set_content_size(settings.view_max_width(), kOutH);
    win.set_overlay(&perf);
    perf.set_target_fps(kTicksPerSecond);  // the rate of the game's logic
    apply_performance_display(perf, settings);
    win.set_cursor_hidden(true);  // das Spiel zeichnet seinen Zeiger selbst (ui::MouseCursor, GameView::draw)
    win.set_fullscreen_kind(settings.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless);
    if (settings.fullscreen)
        win.set_mode(settings.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless);
}

RawImage load_title(const GameData& data) {
    const std::vector<uint8_t> file = read_file(data.path("levels/menu.raw"));
    return parse_raw({file.data(), file.size()});
}

// What run_game sets up before the shell: settings, mods, window, sound and the menu data.
struct ShellStart {
    const Options& opt;
    GameData& data;
    bool persist;
    Settings& settings;
    std::shared_ptr<const mods::ModSet> mod_set;
    re::perf::Display& perf;
    Window& win;
    AudioDevice* device;
    ui::UiAssets& assets;
};

// One logic step: its input and the events of the input script that the shell handles itself.
struct StepInput {
    InputFrame in;
    std::string typed;
    std::vector<std::string> shots;
    bool die = false, end = false, chronicler = false;
    bool menu_on = false;  // the internal menu owns the input
    bool esc = false;
    double t = 0;
    int ticks = 1;
};

// Spielablauf und -game in einer Schleife (game_shell.h).
class GameShell {
public:
    explicit GameShell(const ShellStart& start);
    int run();

private:
    double wall_now() const { return now_seconds() - start_; }
    void jump() { clock.jump(clock.tick()); }
    void persist_settings();
    void apply_settings();
    int view_width() const;
    int sharp_factor() const;
    void settings_changed(const ui::MenuSettings& m);
    void open_page(ui::SaveLoadPage::Mode m);
    void capture_preview(const InputFrame& in);
    MenuContext menu_context() const;
    void menu_action(InternalMenu::Action a, const InputFrame& in);
    void chronicler_save(const InputFrame& in);
    void stop_sounds();
    void apply_dev(GameView& v);
    void configure(GameView& v);
    void end_game();
    void teleport(const std::string& room, Gear gear);
    void log_menu(bool menu_on);
    void save_shot(const std::string& f);

    void run_requests(double t);
    void run_request(const ShellFlow::Request& r, double t);
    void play_movie(const std::string& movie, double t);
    void load_game(int slot);
    void open_or_close_credits();
    void exchange(bool playing);

    void prepare_window();
    InputFrame logic_step(int step, int ticks);
    StepInput read_input(int step);
    void take_events(const std::vector<InputEvent>& events, StepInput& s);
    void update_internal_menu(StepInput& s);
    void update_state(StepInput& s);
    bool skip_pressed(const StepInput& s) const;
    void update_movie(const StepInput& s);
    void update_main_menu(const StepInput& s);
    void update_save_page(const StepInput& s);
    void save_game(int slot, const std::string& name);
    void update_playing(StepInput& s);
    void play(StepInput& s);
    void update_game_menu(const StepInput& s);
    void update_game_options(const StepInput& s);
    void update_coop_page(const StepInput& s);
    void update_credits(const StepInput& s);
    void save_shots(const StepInput& s);

    void render(const InputFrame& in);
    bool draw_state(State ds, const InputFrame& in, int factor);
    void draw_title();
    void draw_over_game(State ds, const InputFrame& in);
    void show_frame(const InputFrame& last_in, double wall);
    void wait_for_next_frame();
    void finish();

    const Options& opt;
    GameData& data;
    const bool persist;
    Settings& settings;
    const std::shared_ptr<const mods::ModSet> mod_set;
    re::perf::Display& perf;
    Window& win;
    AudioDevice* const device;
    ui::UiAssets& assets;

    ui::MainMenu menu;
    ui::MainMenu options;  // Optionen im Spiel: dieselben Seiten über dem Spiel
    ui::GameMenu game_menu;
    ui::SaveLoadPage page;
    CoopShell coop;
    std::string host_movie;  // guest: the movie the host is showing
    ui::MouseCursor cursor;
    SaveStore store;
    const RawImage title;
    // Eine Zeitbasis: Logiktakte zu 1/30 s. Eingabefolge, Oberfläche und Filme richten sich danach, nicht nach der
    // Uhr; die Uhr bestimmt nur, wie viele Takte fällig sind. Der Zähler läuft auch, wenn die Spiellogik steht.
    re::Timeline clock{kTicksPerSecond, 10};
    ShellFlow flow;
    std::unique_ptr<GameView> game;
    std::unique_ptr<VideoView> video;
    std::unique_ptr<ui::Credits> credits;
    // Filme und Spielende aus den Raumskripten (MovieSink, docs/module-handlung.md).
    MovieRequests story_movies;
    std::vector<InputEvent> pending;  // Eingriffe in die Session aus der Eingabefolge: im nächsten Spieltakt
    double video_start = 0;
    bool movie_failed = false;
    Snapshots snapshots;
    SavePreview preview;  // Bild des Spiels beim Öffnen des Spielmenüs, für den nächsten Spielstand
    Surface screen{kOutW, kOutH}, shown{kOutW, kOutH};
    bool output_logged = false;
    unsigned char lut[256] = {};
    const bool scripted;
    // Internes Menü (F10, game/internal_menu.h): nie im Hintergrundmodus (nur mit SILVER_MENU_TEST, für Tests), im
    // Autopiloten oder bei Eingabefolge.
    InternalMenu imenu;
    InputPlayer player;
    // Feste Schritte (Eingabefolge, Zeitraffer, Takt-Schalter): je Schritt genau ein Logiktakt, die Uhr bremst nur. So
    // ergibt dieselbe Eingabe am selben Takt dasselbe Bild, bei jedem Tempo und kopflos.
    const bool fixed;
    double start_ = 0;
    double last_wall = 0;
    bool shot_done;  // -shot nach der Uhr (-shot-at)
    State logged = State::Quit;
    bool running = true;
    // Log des internen Menüs: Öffnen und Schließen mit Takt und Spieltakt, Trefferflächen bei Änderung (menu-smoke.py).
    bool menu_was_on = false;
    std::string menu_layout;
    int rooms_seen = 0;
    WindowInput window_in;
};

GameShell::GameShell(const ShellStart& start)
    : opt(start.opt),
      data(start.data),
      persist(start.persist),
      settings(start.settings),
      mod_set(start.mod_set),
      perf(start.perf),
      win(start.win),
      device(start.device),
      assets(start.assets),
      menu(assets),
      options(assets),
      game_menu(assets),
      page(assets),
      coop(assets),
      cursor(assets.sprites("mouse")),
      store(opt.saves),
      title(load_title(data)),
      snapshots(opt.snapshot_dir),
      scripted(!opt.input.empty()),
      fixed(scripted || opt.speed > 1 || opt.headless || opt.shot_tick >= 0 || opt.quit_tick >= 0 ||
            opt.snapshot_tick >= 0),
      shot_done(opt.shot.empty() || opt.shot_tick >= 0) {
    menu.set_key_rows(menu_key_rows(assets.lang()));
    menu.set_settings(to_menu(settings));
    options.set_key_rows(menu_key_rows(assets.lang()));
    options.set_show_title(false);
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
    brightness_table(settings.brightness, lut);

    imenu.set_assets(assets);
    MenuRun menu_run;
    menu_run.background = background_mode(), menu_run.autopilot = opt.autopilot, menu_run.combat_bot = opt.combat_bot;
    menu_run.scripted = scripted, menu_run.headless = opt.headless, menu_run.test_switch = internal_menu_test_switch();
    imenu.set_allowed(internal_menu_allowed(menu_run));
    perf.set_allowed(performance_display_allowed(menu_run, !opt.shot.empty()));
    if (settings.menu_cheats()) imenu.set_teleporter(teleport_areas(data, load_level_table(data)));
    if (scripted) player = InputPlayer(parse_input_script(read_input_script(opt.input)));
    if (opt.headless && opt.quit_tick < 0 && opt.quit_after <= 0 && !player.quits())
        throw std::runtime_error("-headless braucht ein Ende: -quit-tick, -quit oder quit in der Eingabefolge");

    start_ = now_seconds();
    log_line("Step: running");
    // Eine Stelle für Sprünge (neues Spiel, Laden, Raumwechsel auch durch goto, Film zu Ende oder übersprungen):
    // angesammelte Zeit verfällt, nichts wird nachgeholt. Wer eine eigene Position führt, hängt sich an on_jump.
    clock.on_jump([this](const re::Timeline&) {
        last_wall = wall_now();
        rooms_seen = game ? game->session().room_changes() : 0;
    });
}

int GameShell::run() {
    run_requests(0);
    // -quit, -shot-at und das Bremsen zählen ab hier: das Laden des ersten Spiels gehört nicht zur Laufzeit.
    start_ = now_seconds();
    last_wall = 0;
    InputFrame last_in;
    last_in.output_w = kOutW, last_in.output_h = kOutH;
    while (running && win.pump_messages()) {
        prepare_window();
        const double wall = wall_now();
        const int steps = fixed ? opt.speed : 1;
        const int ticks = fixed ? 1 : frame_ticks(clock, last_wall, wall);
        last_wall = wall;
        for (int step = 0; step < steps && running; ++step) last_in = logic_step(step, ticks);
        show_frame(last_in, wall);
        if (opt.quit_after > 0 && wall >= opt.quit_after) break;
        wait_for_next_frame();
    }
    finish();
    return 0;
}

void GameShell::persist_settings() {
    if (!persist) return;
    try {
        save_settings(opt.ini, settings);  // Handbuch S. 5: "all settings are automatically saved"
    } catch (const std::exception& e) {
        log_line("Einstellungen: %s", e.what());
    }
}

// Eine Änderung der Einstellungen wirkt sofort, aus dem Optionsmenü des Originals wie aus dem internen Menü.
void GameShell::apply_settings() {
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
    apply_performance_display(perf, settings);
    const WindowMode fullscreen_kind = settings.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless;
    win.set_fullscreen_kind(fullscreen_kind);
    if (settings.fullscreen != (win.mode() != WindowMode::Windowed))
        win.set_mode(settings.fullscreen ? fullscreen_kind : WindowMode::Windowed);
    persist_settings();
}

// Breite des Bildes: im Spiel die Spielansicht (Breitbild), sonst 640.
int GameShell::view_width() const {
    return game && flow.state() == State::Playing && !imenu.is_open() ? game->play_width(settings.view_max_width())
                                                                      : kOutW;
}

// Faktor, in dem die Szene gerastert wird (Settings::sharp): nur im laufenden Spiel ohne internes Menü.
int GameShell::sharp_factor() const {
    return game && flow.state() == State::Playing && !imenu.is_open() ? settings.sharp_factor(win.height()) : 1;
}

void GameShell::settings_changed(const ui::MenuSettings& m) {
    from_menu(settings, m);
    apply_settings();
}

void GameShell::open_page(ui::SaveLoadPage::Mode m) {
    if (game && game->session().has_room())
        page.set_default_name(place_name(assets.strings(), game->session().room().name));
    page.open(m, slot_views(store, assets.strings()));
}

void GameShell::capture_preview(const InputFrame& in) {
    if (!game) return;
    // In Spielgröße zeichnen, nicht auf screen: das ist im scharfen Spiel (Faktor über 1) größer.
    Surface frame(view_width(), kOutH);
    game->draw(frame, in, false);
    preview = make_preview(frame.pixels(), frame.width(), frame.height());
}

// Was die Zeilen "Load game" und "Save game" des internen Menüs jetzt dürfen (nicht bei -game: dort gibt es kein
// Spielmenü).
MenuContext GameShell::menu_context() const {
    MenuContext c;
    const State st = flow.state();
    const bool in_game_menu = st == State::Playing || st == State::GameMenu;
    if (coop.is_guest()) return c;
    c.load_ok = !opt.direct && (in_game_menu || st == State::MainMenu || st == State::GameOver);
    c.save_ok = !opt.direct && in_game_menu && flow.save_allowed() && game && can_save(game->session());
    return c;
}

// Gewählte Zeile des internen Menüs: aus dem Spiel wie Esc zum Spielmenü, von dort die Seite (Zurück führt ins
// Spielmenü).
void GameShell::menu_action(InternalMenu::Action a, const InputFrame& in) {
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
}

// Beim Chronisten (Skriptfunktion 302): Seite "Speichern", danach zurück ins Spiel. Gilt auch ohne save_anywhere.
void GameShell::chronicler_save(const InputFrame& in) {
    capture_preview(in);
    flow.open_chronicler_save();
    open_page(ui::SaveLoadPage::Mode::Save);
}

// Alter Zustand verlassen: alle Stimmen enden, bevor der neue Musik und Schleifen anwirft.
void GameShell::stop_sounds() {
    if (!device) return;
    device->stop_all();
    device->set_hold(false);
}

// Entwicklerzeilen des internen Menüs gelten neben den Schaltern -combat-bot und -autopilot.
void GameShell::apply_dev(GameView& v) {
    v.set_combat_bot(opt.combat_bot || imenu.combat_bot());
    v.set_autopilot(opt.autopilot || imenu.autopilot());
    v.session().set_seed(opt.seed);
}

void GameShell::configure(GameView& v) {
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
}

void GameShell::end_game() {
    stop_sounds();
    if (game) game->log_summary();
    game.reset();
}

// Teleporter (game/teleport.h): into any room, from the menus as well. Writes no savegame. "As carried" keeps the
// running game; without one, or with a dead party, it is a new one.
void GameShell::teleport(const std::string& room, Gear gear) {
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
            std::unique_ptr<GameView> v(new GameView(data, device));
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
}

void GameShell::log_menu(bool menu_on) {
    if (menu_on != menu_was_on) {
        log_line("Internes Menü %s (Takt %llu, Spieltakt %lld)", menu_on ? "geöffnet" : "geschlossen",
                 (unsigned long long)clock.tick(), game ? (long long)game->session().ticks() : -1LL);
        menu_was_on = menu_on, menu_layout.clear();
    }
    if (!menu_on) return;
    std::string layout = geometry_text(imenu.geometry(kOutW, kOutH));
    if (layout != menu_layout) log_line("Internes Menü %s", layout.c_str()), menu_layout.swap(layout);
}

// Bildbeleg: unter Direct3D 9 das, was die Ausgabe zeigt (Fenstergröße), sonst das Spielbild.
void GameShell::save_shot(const std::string& f) {
    if (!opt.headless) win.present(shown);
    Surface out(1, 1);
    (win.read_presented(out) ? out : shown).save_bmp(f);
}

// Aufträge der Zustandsmaschine; `t` ist die Spielzeit, ab der ein Film läuft.
void GameShell::run_requests(double t) {
    for (const ShellFlow::Request& r : flow.take_requests()) run_request(r, t);
    if (flow.state() != State::Movie && video) video.reset();
    open_or_close_credits();
    if (opt.direct && flow.state() == State::MainMenu) running = false;  // -game: Abspann gezeigt
    if (flow.state() != logged) {
        log_line("Ablauf: %s (Takt %llu)", state_name(flow.state()), (unsigned long long)clock.tick());
        logged = flow.state();
    }
}

void GameShell::run_request(const ShellFlow::Request& r, double t) {
    switch (r.kind) {
        case ShellFlow::Request::Kind::PlayMovie:
            play_movie(r.movie, t);
            break;
        case ShellFlow::Request::Kind::NewGame:
            stop_sounds();
            game.reset(new GameView(data, device));
            configure(*game);
            game->start(opt.start);
            if (opt.start.load.empty()) log_line("Neues Spiel in %s", game->session().room().name.c_str());
            jump();
            break;
        case ShellFlow::Request::Kind::LoadGame:
            load_game(r.slot);
            break;
        case ShellFlow::Request::Kind::JoinGame:
            stop_sounds();
            game = std::make_unique<GameView>(data, device);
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

void GameShell::play_movie(const std::string& movie, double t) {
    video.reset();
    movie_failed = false;
    try {
        video.reset(new VideoView(data, movie, false, false));
        if (device && opt.speed == 1) {  // ab Tempo 2 ist auch das Spiel stumm
            // Die AVI bringen eigenen Ton mit: Musik und Stimmen des Raums enden, die Smacker (ohne Ton) lassen sie
            // weiterlaufen.
            if (movie.size() > 4 && movie.compare(movie.size() - 4, 4, ".avi") == 0) stop_sounds();
            video->start_audio(*device, fixed ? VideoView::Clock::Update : VideoView::Clock::Sound);
        }
        video_start = t;
        log_line("Film %s", movie.c_str());
    } catch (const std::exception& e) {
        log_line("Film %s: %s", movie.c_str(), e.what());
        movie_failed = true;  // fehlender oder kaputter Film: im nächsten Takt weiter
    }
}

void GameShell::load_game(int slot) {
    try {
        SaveGame g = store.read(slot);
        std::unique_ptr<GameView> v(new GameView(data, device));
        stop_sounds();
        v->load(g.session);
        game = std::move(v);
        configure(*game);
        log_line("Spielstand %d geladen: \"%s\", %s, Takt %lld", slot + 1, g.info.name.c_str(), g.info.room.c_str(),
                 (long long)g.info.ticks);
        jump();
    } catch (const std::exception& e) {
        log_line("Laden: %s", e.what());
        flow.load_failed();
        open_page(ui::SaveLoadPage::Mode::Load);
        page.set_message(failure_message(assets, ui::Own::LoadFailed, e));
    }
}

void GameShell::open_or_close_credits() {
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
}

// Co-op, once per step in every state: orders in, states out, or the other way round.
void GameShell::exchange(bool playing) {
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
}

void GameShell::prepare_window() {
    if (win.take_mode_changed()) {  // Alt+Enter: Vollbild bleibt für den nächsten Start gespeichert
        settings.fullscreen = win.mode() != WindowMode::Windowed;
        persist_settings();
    }
    // Maus nur im laufenden Spiel einfangen; Menüs, Filme und Seiten lassen sie frei.
    win.set_mouse_confined(!opt.direct && flow.state() == State::Playing && !imenu.is_open());
    // -game: Esc beendet, im Menü und im Handel ist es "zurück"
    if (opt.direct) win.set_escape_closes(!imenu.is_open() && !(game && game->trade_open()));
}

InputFrame GameShell::logic_step(int step, int ticks) {
    StepInput s = read_input(step);
    s.ticks = ticks;
    if (opt.snapshot_tick == (long long)clock.tick()) snapshots.request(opt.snapshot);
    update_internal_menu(s);
    if (s.menu_on && video) video_start += ticks / double(kTicksPerSecond);
    s.esc = s.in.ui.key(VK_ESCAPE);
    s.t = s.in.ui.time;
    update_state(s);
    if (flow.state() == State::MainMenu && !game) coop.close(nullptr);  // nobody plays any more
    exchange(flow.state() == State::Playing && !s.menu_on);
    run_requests(s.t);
    if (game) game->set_running(flow.state() == State::Playing && !s.menu_on);
    if (opt.shot_tick == (long long)clock.tick()) s.shots.push_back(opt.shot);
    if (opt.quit_tick == (long long)clock.tick()) running = false;
    save_shots(s);
    for (int i = 0; i < ticks; ++i) clock.step();
    return s.in;
}

StepInput GameShell::read_input(int step) {
    StepInput s;
    s.in.output_w = view_width(), s.in.output_h = kOutH;
    std::vector<InputEvent> events;
    if (scripted) {
        player.step(int64_t(clock.tick()), s.in, s.typed, events);
    } else {  // Flanken und getippte Zeichen nur im ersten Schritt eines Bilds: ein Tastendruck gilt einmal
        window_in.read(win, s.in, step == 0 ? WindowInput::Edges::Yes : WindowInput::Edges::No,
                       settings.left_hand_mouse);
        if (step == 0) s.typed = typed_from_keys(s.in.ui, s.in.shift);
    }
    s.in.ui.time = clock.seconds();
    if (s.in.ui.key(VK_F11) && perf.key(VK_F11, s.in.ctrl)) {  // the press is used up, game and menu do not see it
        s.in.ui.key_pressed[VK_F11] = false;
        s.in.key_down[VK_F11] = false;
        settings.performance_display = perf.level();
        imenu.refresh(settings);
        persist_settings();
    }
    take_events(events, s);
    return s;
}

void GameShell::take_events(const std::vector<InputEvent>& events, StepInput& s) {
    for (const InputEvent& e : events) {
        switch (e.kind) {
            case InputKind::Shot:
                s.shots.push_back(e.text);
                break;
            case InputKind::Die:
                s.die = true;
                break;
            case InputKind::End:
                s.end = true;
                break;
            case InputKind::Chronicler:
                s.chronicler = true;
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
}

// Internes Menü (F10): offen gehört ihm die Eingabe, Spiel, Filme und Abspann stehen, die Uhr läuft weiter.
void GameShell::update_internal_menu(StepInput& s) {
    const InternalMenu::Result im = imenu.update(s.in, settings, menu_context());
    if (im.settings_changed) apply_settings();
    if (im.dev_changed && game) apply_dev(*game);
    if (im.action == InternalMenu::Action::Teleport)
        teleport(im.room, im.gear);
    else if (im.action != InternalMenu::Action::None)
        menu_action(im.action, s.in);
    s.menu_on = imenu.is_open();
    log_menu(s.menu_on);
    if (im.consumed) {
        s.in = InternalMenu::withheld(s.in);
        s.typed.clear();
    }
}

void GameShell::update_state(StepInput& s) {
    switch (flow.state()) {
        case State::Movie:
            update_movie(s);
            break;
        case State::MainMenu:
        case State::MainOptions:
            update_main_menu(s);
            break;
        case State::MainLoad:
        case State::GameLoad:
        case State::GameSave:
            update_save_page(s);
            break;
        case State::Playing:
            update_playing(s);
            break;
        case State::GameMenu:
        case State::GameOver:
            update_game_menu(s);
            break;
        case State::GameOptions:
            update_game_options(s);
            break;
        case State::MainCoop:
        case State::GameCoop:
            update_coop_page(s);
            break;
        case State::Credits:
            update_credits(s);
            break;
        case State::Quit:
            running = false;
            break;
    }
}

bool GameShell::skip_pressed(const StepInput& s) const {
    return opt.autopilot || s.esc || s.in.ui.key(VK_SPACE) || s.in.ui.key(VK_RETURN) || s.in.ui.left_pressed;
}

void GameShell::update_movie(const StepInput& s) {
    if (skip_pressed(s)) {
        log_line("Film %s übersprungen", flow.movie().c_str());
        flow.movie_finished();
    } else if (!video) {
        if (movie_failed) flow.movie_finished();  // sonst kommt der Film erst mit den Aufträgen dieses Takts
    } else if (s.t - video_start >= video->duration()) {
        flow.movie_finished();  // dekodiert wird erst beim Zeichnen
    }
}

void GameShell::update_main_menu(const StepInput& s) {
    const ui::MenuAction a = menu.update(s.in.ui);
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
               (p == ui::MainMenu::Page::Options || p == ui::MainMenu::Page::Prefs || p == ui::MainMenu::Page::Sound)) {
        flow.open_options();
    } else if (flow.state() == State::MainOptions && p == ui::MainMenu::Page::Main) {
        flow.back();
    }
}

void GameShell::update_save_page(const StepInput& s) {
    const ui::SavePageAction a = page.update(s.in.ui, s.typed);
    if (a.kind == ui::SavePageAction::Back) {
        flow.back();
        if (flow.state() == State::GameMenu) game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
        if (flow.state() == State::GameOver) game_menu.open(ui::GameMenu::Mode::GameOver, false);
    } else if (a.kind == ui::SavePageAction::Load) {
        flow.load(a.slot);
    } else if (a.kind == ui::SavePageAction::Delete) {
        const bool ok = store.remove(a.slot);
        log_line("Spielstand %d gelöscht: %s", a.slot + 1, ok ? "ja" : "nein");
        page.set_slots(slot_views(store, assets.strings()));
    } else if (a.kind == ui::SavePageAction::Save && game) {
        save_game(a.slot, a.name);
    }
}

void GameShell::save_game(int slot, const std::string& name) {
    try {
        const SaveGame g = save_to_slot(game->session(), store, slot, name, preview);
        log_line("Spielstand %d gespeichert: \"%s\", %s, Takt %lld, %zu Byte Zustand", slot + 1, name.c_str(),
                 g.info.room.c_str(), (long long)g.info.ticks, g.session.size());
        flow.saved();
        if (flow.state() == State::GameMenu) game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
    } catch (const std::exception& e) {
        log_line("Speichern: %s", e.what());
        page.set_message(failure_message(assets, ui::Own::SaveFailed, e));
    }
}

void GameShell::update_playing(StepInput& s) {
    if (s.esc && !opt.direct && !(game && game->trade_open())) {
        capture_preview(s.in);
        flow.escape();
        const bool guest = coop.is_guest();
        game_menu.open(ui::GameMenu::Mode::Pause, !guest && flow.save_allowed() && game && can_save(game->session()),
                       !guest);
    } else if (s.chronicler) {
        chronicler_save(s.in);
    } else if (s.end) {
        flow.game_completed();
    } else if (game && !s.menu_on) {
        play(s);
    }
}

void GameShell::play(StepInput& s) {
    for (const InputEvent& e : pending) {
        try {
            apply_input_event(game->session(), e, s.in);
        } catch (const std::exception& ex) {
            log_line("Eingabefolge: %s", ex.what());
        }
    }
    pending.clear();
    game->update(s.in, s.ticks);
    if (game->take_pointer(s.in.output_w, s.in.ui.mouse_x, s.in.ui.mouse_y)) {
        if (scripted)
            player.set_mouse(s.in.ui.mouse_x, s.in.ui.mouse_y);
        else
            win.set_mouse_in(s.in.output_w, s.in.output_h, s.in.ui.mouse_x, s.in.ui.mouse_y);
    }
    if (game->session().room_changes() != rooms_seen) jump();
    snapshots.step(game->session());
    if (coop.is_guest()) return;  // what follows is up to the host
    // Der Autopilot speichert nicht: die Anforderung verfällt, die Seite hielte den Lauf an.
    if (game->session().story().take_save_request() && !opt.autopilot) chronicler_save(s.in);
    if (!story_movies.movie.empty()) {
        flow.play_game_movie(story_movies.movie);
        story_movies.movie.clear();
    } else if (story_movies.ended) {
        story_movies.ended = false;
        flow.game_completed();
        return;
    }
    // Tod der Gruppe (CombatSystem, nach der Todesanimation) oder Ereignis "die" im Eingabeskript.
    if (!opt.direct && (s.die || game->party_dead() || party_defeated(game->session()))) {
        flow.party_defeated();
        game_menu.open(ui::GameMenu::Mode::GameOver, false);
    }
}

void GameShell::update_game_menu(const StepInput& s) {
    switch (game_menu.update(s.in.ui).kind) {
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
}

void GameShell::update_game_options(const StepInput& s) {
    const ui::MenuAction a = options.update(s.in.ui);
    if (a.kind == ui::MenuAction::SettingsChanged) settings_changed(options.settings());
    if (options.page() == ui::MainMenu::Page::Main) {
        flow.back();
        game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
    }
}

void GameShell::update_coop_page(const StepInput& s) {
    const Settings before = settings;
    const CoopShell::Next next = coop.update_page(s.in.ui, s.typed, settings, game.get());
    if (!(settings == before)) persist_settings();
    if (next == CoopShell::Next::Back) {
        flow.back();
        if (flow.state() == State::GameMenu) game_menu.open(ui::GameMenu::Mode::Pause, flow.save_allowed());
    } else if (next == CoopShell::Next::NewGame) {
        flow.new_game();
    } else if (next == CoopShell::Next::SavedGame) {
        flow.open_load();
        open_page(ui::SaveLoadPage::Mode::Load);
    } else if (coop.may_enter()) {
        flow.join_game();
    }
}

void GameShell::update_credits(const StepInput& s) {
    // Abbrechen ist eigene Zugabe wie bei den Filmen, die Exe liest hier keine Eingabe.
    if (skip_pressed(s)) {
        log_line("Abspann übersprungen");
        flow.credits_finished();
    } else if (credits && !s.menu_on) {
        for (int i = 0; i < s.ticks; ++i) credits->tick();
        if (credits->done()) flow.credits_finished();
    }
}

void GameShell::save_shots(const StepInput& s) {
    if (!s.shots.empty()) render(s.in);
    for (const std::string& f : s.shots) {
        save_shot(f);
        log_line("Bild gespeichert: %s (%s, Takt %llu%s%s)", f.c_str(), state_name(flow.state()),
                 (unsigned long long)clock.tick(), game ? ", " : "",
                 game && game->session().has_room() ? game->session().room().name.c_str() : "");
    }
}

// Bild des Zustands nach `shown` (mit Helligkeit).
void GameShell::render(const InputFrame& in) {
    const State ds = flow.state();
    const int width = view_width();
    const int factor = sharp_factor();
    if (screen.width() != width * factor || screen.height() != kOutH * factor)
        screen = Surface(width * factor, kOutH * factor), shown = Surface(width * factor, kOutH * factor);
    const bool menu_cursor = draw_state(ds, in, factor);
    imenu.draw(screen, assets);
    if (menu_cursor || imenu.is_open()) {  // der Zeiger des Spiels bleibt auch über dem Menü (es bedient die Maus)
        cursor.set_kind(ui::MouseCursor::Arrow);
        cursor.update(in.ui.time);
        cursor.draw(screen, assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
    }
    // Der Abspann setzt die Palettenstufe der Exe auf 5 (0x49b0b0), vermutet: Helligkeit in der Mitte.
    apply_brightness(screen, shown, lut, settings.brightness == 50 || ds == State::Credits);
}

// Draws state `ds` to `screen`; true if the menu pointer belongs on top.
bool GameShell::draw_state(State ds, const InputFrame& in, int factor) {
    switch (ds) {
        case State::Movie:
            screen.clear(0);
            // broken further in: skipped like one that does not open
            if (video && !video->show(in.ui.time - video_start, screen)) video.reset(), movie_failed = true;
            return false;
        case State::MainMenu:
        case State::MainOptions:
            menu.draw(screen);
            return true;
        case State::MainLoad:
            draw_title();
            page.draw(screen);
            return true;
        case State::MainCoop:
            draw_title();
            coop.draw_page(screen);
            return true;
        case State::Playing:
            if (game && factor > 1)
                game->draw_sharp(screen, factor, in);
            else if (game)
                game->draw(screen, in, !imenu.is_open());
            return false;
        case State::GameMenu:
        case State::GameOver:
        case State::GameSave:
        case State::GameLoad:
        case State::GameOptions:
        case State::GameCoop:
            draw_over_game(ds, in);
            return true;
        case State::Credits:
            if (credits) credits->draw(screen);
            return false;
        case State::Quit:
            break;
    }
    return true;
}

// Nur das Titelbild, ohne die Einträge des Hauptmenüs.
void GameShell::draw_title() {
    screen.clear(0);
    screen.blit(title.image, title.palette, (kOutW - title.image.width) / 2, (kOutH - title.image.height) / 2);
}

void GameShell::draw_over_game(State ds, const InputFrame& in) {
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
}

void GameShell::show_frame(const InputFrame& last_in, double wall) {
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
}

void GameShell::wait_for_next_frame() {
    if (opt.headless) return;  // so schnell die CPU kann
    if (!fixed) {
        sleep_ms(5);
        return;
    }
    const double ahead = clock.seconds() / opt.speed - wall_now();
    if (ahead > 0) sleep_ms(uint32_t(ahead * 1000.0));
}

void GameShell::finish() {
    if (!opt.snapshot.empty() && opt.snapshot_tick < 0) snapshots.request(opt.snapshot);  // am Ende des Laufs
    if (game) snapshots.step(game->session());
    if (snapshots.waiting())
        log_line("Schnappschuss nicht geschrieben: seit der Anforderung konnte nicht gespeichert werden");
    log_line("%.1f s Spielzeit in %.2f s (%llu Takte)", clock.seconds(), wall_now(), (unsigned long long)clock.tick());
    end_game();
    log_line("Ablauf beendet in %s", state_name(flow.state()));
}

}  // namespace

// The game unless the command line asks for a viewer (platform/start_mode.h).
bool game_requested() {
    return starts_game(std::vector<std::string>(process_argv() + 1, process_argv() + process_argc()));
}

int run_game() {
    const Options opt = parse_options();
    log_open(join_path(executable_dir(), "silver.log"));
    for (const std::string& line : setup::log_head(opt.data)) log_line("%s", line.c_str());
    // The last "Step:" line of a log that ends early says where the start stopped.
    log_line("Step: settings and mods");
    GameData data(opt.data);
    // Hintergrundmodus ohne ausdrückliches -ini: silver.ini neben der Exe weder lesen noch schreiben, Testläufe
    // sollen die Einstellungen des Spielers nicht ändern (re-playbook Abschnitt 18). -game liest sie nie.
    const bool persist = opt.ini_given || (!opt.direct && !background_mode());
    Settings settings = start_settings(opt, persist);
    const std::shared_ptr<const mods::ModSet> mod_set = load_mods(settings, data);
    log_start(opt, data);

    const int scale = window_scale(opt, settings);
    const bool sized = opt.scale <= 0 && settings.output_width > 0 && settings.output_height > 0;
    log_line("Step: window");
    re::perf::Display perf;  // before the window, which draws it
    Window win("Silver (re-silver)", sized ? settings.output_width : settings.view_max_width() * scale,
               sized ? settings.output_height : kOutH * scale);
    configure_window(win, perf, settings, opt.direct);
    log_line("Step: sound");
    std::unique_ptr<AudioDevice> device;
    if (!opt.mute && !opt.headless) {
        device.reset(new AudioDevice(data));
        apply_audio_settings(settings, *device);
    }

    log_line("Step: menu data");
    ui::UiAssets assets(data);
    GameShell shell({opt, data, persist, settings, mod_set, perf, win, device.get(), assets});
    return shell.run();
}

}  // namespace silver

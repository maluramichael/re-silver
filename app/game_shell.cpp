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
#include "core/player_files.h"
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
#include "start_options.h"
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
    std::string log;
    std::string mods_dir;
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
            if (i + 1 >= process_argc()) throw BadOption("Wert fehlt nach " + a);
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
        else if (a == "-log")
            o.log = option_path(a, next());
        else if (a == "-mods")
            o.mods_dir = option_path(a, next());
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
            throw BadOption("unbekannte Option für das Spiel: " + a);
    }
    if (o.snapshot_tick >= 0 && o.snapshot.empty()) throw BadOption("-snapshot-tick braucht -snapshot datei.sav");
    if (o.shot_tick >= 0 && o.shot.empty()) throw BadOption("-shot-tick braucht -shot datei.bmp");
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
    const std::string ini =
        persist && !opt.ini_given ? re::data_file(kPlayerAppId, executable_dir(), kSettingsFile) : opt.ini;
    Settings settings = persist ? load_settings(ini, &warnings) : Settings();
    for (const std::string& w : warnings) log_line("%s: %s", ini.c_str(), w.c_str());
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
std::shared_ptr<const mods::ModSet> load_mods(const Options& opt, const Settings& settings, GameData& data) {
    std::shared_ptr<const mods::ModSet> mod_set =
        mods::ModSet::load(opt.mods_dir.empty() ? mods::default_mods_dir() : opt.mods_dir,
                           settings.original_mode ? mods::LoadMode::Original : mods::LoadMode::Normal);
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

// The film being shown: its view, when it started, and whether it did not open or broke while it played.
struct ShellMovie {
    std::unique_ptr<VideoView> video;
    double start = 0;
    bool failed = false;
};

// Spielablauf und -game in einer Schleife (game_shell.h).
class GameShell {
public:
    explicit GameShell(const ShellStart& start);
    int run();

private:
    double wall_now() const { return now_seconds() - start_; }
    void jump() { clock_.jump(clock_.tick()); }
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

    const Options& opt_;
    GameData& data_;
    const bool persist_;
    Settings& settings_;
    const std::shared_ptr<const mods::ModSet> mod_set_;
    re::perf::Display& perf_;
    Window& win_;
    AudioDevice* const device_;
    ui::UiAssets& assets_;

    ui::MainMenu menu_;
    ui::MainMenu options_;  // Optionen im Spiel: dieselben Seiten über dem Spiel
    ui::GameMenu game_menu_;
    ui::SaveLoadPage page_;
    CoopShell coop_;
    std::string host_movie_;  // guest: the movie the host is showing
    ui::MouseCursor cursor_;
    SaveStore store_;
    const RawImage title_;
    // Eine Zeitbasis: Logiktakte zu 1/30 s. Eingabefolge, Oberfläche und Filme richten sich danach, nicht nach der
    // Uhr; die Uhr bestimmt nur, wie viele Takte fällig sind. Der Zähler läuft auch, wenn die Spiellogik steht.
    re::Timeline clock_{kTicksPerSecond, 10};
    ShellFlow flow_;
    std::unique_ptr<GameView> game_;
    ShellMovie movie_;
    std::unique_ptr<ui::Credits> credits_;
    // Filme und Spielende aus den Raumskripten (MovieSink, docs/module-handlung.md).
    MovieRequests story_movies_;
    std::vector<InputEvent> pending_;  // Eingriffe in die Session aus der Eingabefolge: im nächsten Spieltakt
    Snapshots snapshots_;
    SavePreview preview_;  // Bild des Spiels beim Öffnen des Spielmenüs, für den nächsten Spielstand
    Surface screen_{kOutW, kOutH}, shown_{kOutW, kOutH};
    bool output_logged_ = false;
    unsigned char lut_[256] = {};
    const bool scripted_;
    // Internes Menü (F10, game/internal_menu.h): nie im Hintergrundmodus (nur mit SILVER_MENU_TEST, für Tests), im
    // Autopiloten oder bei Eingabefolge.
    InternalMenu imenu_;
    InputPlayer player_;
    // Feste Schritte (Eingabefolge, Zeitraffer, Takt-Schalter): je Schritt genau ein Logiktakt, die Uhr bremst nur. So
    // ergibt dieselbe Eingabe am selben Takt dasselbe Bild, bei jedem Tempo und kopflos.
    const bool fixed_;
    double start_ = 0;
    double last_wall_ = 0;
    bool shot_done_;  // -shot nach der Uhr (-shot-at)
    State logged_ = State::Quit;
    bool running_ = true;
    // Log des internen Menüs: Öffnen und Schließen mit Takt und Spieltakt, Trefferflächen bei Änderung (menu-smoke.py).
    bool menu_was_on_ = false;
    std::string menu_layout_;
    int rooms_seen_ = 0;
    WindowInput window_in_;
};

GameShell::GameShell(const ShellStart& start)
    : opt_(start.opt),
      data_(start.data),
      persist_(start.persist),
      settings_(start.settings),
      mod_set_(start.mod_set),
      perf_(start.perf),
      win_(start.win),
      device_(start.device),
      assets_(start.assets),
      menu_(assets_),
      options_(assets_),
      game_menu_(assets_),
      page_(assets_),
      coop_(assets_),
      cursor_(assets_.sprites("mouse")),
      store_(opt_.saves),
      title_(load_title(data_)),
      snapshots_(opt_.snapshot_dir),
      scripted_(!opt_.input.empty()),
      fixed_(scripted_ || opt_.speed > 1 || opt_.headless || opt_.shot_tick >= 0 || opt_.quit_tick >= 0 ||
             opt_.snapshot_tick >= 0),
      shot_done_(opt_.shot.empty() || opt_.shot_tick >= 0) {
    menu_.set_key_rows(menu_key_rows(assets_.lang()));
    menu_.set_settings(to_menu(settings_));
    options_.set_key_rows(menu_key_rows(assets_.lang()));
    options_.set_show_title(false);
    flow_.set_save_allowed(settings_.save_allowed());
    if (opt_.coop_host) coop_.host(settings_);
    if (!opt_.coop_join.empty()) {
        flow_.open_coop();
        coop_.open_page(ui::CoopPage::Mode::MainMenu, settings_);
        coop_.join(opt_.coop_join, coop::kGamePort, settings_);
    } else if (opt_.direct)
        flow_.new_game();
    else
        flow_.start(!skip_startup_movies(settings_, opt_.skip_intro, opt_.play_intro));
    brightness_table(settings_.brightness, lut_);

    imenu_.set_assets(assets_);
    MenuRun menu_run;
    menu_run.background = background_mode(), menu_run.autopilot = opt_.autopilot, menu_run.combat_bot = opt_.combat_bot;
    menu_run.scripted = scripted_, menu_run.headless = opt_.headless,
    menu_run.test_switch = internal_menu_test_switch();
    imenu_.set_allowed(internal_menu_allowed(menu_run));
    perf_.set_allowed(performance_display_allowed(menu_run, !opt_.shot.empty()));
    if (settings_.menu_cheats()) imenu_.set_teleporter(teleport_areas(data_, load_level_table(data_)));
    if (scripted_) player_ = InputPlayer(parse_input_script(read_input_script(opt_.input)));
    if (opt_.headless && opt_.quit_tick < 0 && opt_.quit_after <= 0 && !player_.quits())
        throw std::runtime_error("-headless braucht ein Ende: -quit-tick, -quit oder quit in der Eingabefolge");

    start_ = now_seconds();
    log_line("Step: running");
    // Eine Stelle für Sprünge (neues Spiel, Laden, Raumwechsel auch durch goto, Film zu Ende oder übersprungen):
    // angesammelte Zeit verfällt, nichts wird nachgeholt. Wer eine eigene Position führt, hängt sich an on_jump.
    clock_.on_jump([this](const re::Timeline&) {
        last_wall_ = wall_now();
        rooms_seen_ = game_ ? game_->session().room_changes() : 0;
    });
}

int GameShell::run() {
    run_requests(0);
    // -quit, -shot-at und das Bremsen zählen ab hier: das Laden des ersten Spiels gehört nicht zur Laufzeit.
    start_ = now_seconds();
    last_wall_ = 0;
    InputFrame last_in;
    last_in.output_w = kOutW, last_in.output_h = kOutH;
    while (running_ && win_.pump_messages()) {
        prepare_window();
        const double wall = wall_now();
        const int steps = fixed_ ? opt_.speed : 1;
        const int ticks = fixed_ ? 1 : frame_ticks(clock_, last_wall_, wall);
        last_wall_ = wall;
        for (int step = 0; step < steps && running_; ++step) last_in = logic_step(step, ticks);
        show_frame(last_in, wall);
        if (opt_.quit_after > 0 && wall >= opt_.quit_after) break;
        wait_for_next_frame();
    }
    finish();
    return 0;
}

void GameShell::persist_settings() {
    if (!persist_) return;
    try {
        save_settings(opt_.ini, settings_);  // Handbuch S. 5: "all settings are automatically saved"
    } catch (const std::exception& e) {
        log_line("Einstellungen: %s", e.what());
    }
}

// Eine Änderung der Einstellungen wirkt sofort, aus dem Optionsmenü des Originals wie aus dem internen Menü.
void GameShell::apply_settings() {
    menu_.set_settings(to_menu(settings_));
    options_.set_settings(to_menu(settings_));
    brightness_table(settings_.brightness, lut_);
    if (device_) apply_audio_settings(settings_, *device_);
    if (game_) game_->set_energy_bars(settings_.energy_always);
    if (game_) game_->set_menu_auto_close(settings_.menu_auto_close);
    if (game_) game_->session().set_party_limit(settings_.party_limit());
    if (game_) game_->set_dialogue(settings_.subtitles(), settings_.speech());
    if (game_) game_->set_modern_controls(opt_.controls == "modern" || settings_.modern_controls(), opt_.magic_modern);
    if (game_) game_->set_key_bindings(settings_.keys);
    flow_.set_save_allowed(settings_.save_allowed());
    win_.set_presentation(settings_.integer_scaling, settings_.blur_borders);
    win_.set_output(settings_.direct3d, settings_.filter == Settings::Filter::Smooth);
    apply_performance_display(perf_, settings_);
    const WindowMode fullscreen_kind = settings_.fullscreen_exclusive ? WindowMode::Exclusive : WindowMode::Borderless;
    win_.set_fullscreen_kind(fullscreen_kind);
    if (settings_.fullscreen != (win_.mode() != WindowMode::Windowed))
        win_.set_mode(settings_.fullscreen ? fullscreen_kind : WindowMode::Windowed);
    persist_settings();
}

// Breite des Bildes: im Spiel die Spielansicht (Breitbild), sonst 640.
int GameShell::view_width() const {
    return game_ && flow_.state() == State::Playing && !imenu_.is_open() ? game_->play_width(settings_.view_max_width())
                                                                         : kOutW;
}

// Faktor, in dem die Szene gerastert wird (Settings::sharp): nur im laufenden Spiel ohne internes Menü.
int GameShell::sharp_factor() const {
    return game_ && flow_.state() == State::Playing && !imenu_.is_open() ? settings_.sharp_factor(win_.height()) : 1;
}

void GameShell::settings_changed(const ui::MenuSettings& m) {
    from_menu(settings_, m);
    apply_settings();
}

void GameShell::open_page(ui::SaveLoadPage::Mode m) {
    if (game_ && game_->session().has_room())
        page_.set_default_name(place_name(assets_.strings(), game_->session().room().name));
    page_.open(m, slot_views(store_, assets_.strings()));
}

void GameShell::capture_preview(const InputFrame& in) {
    if (!game_) return;
    // In Spielgröße zeichnen, nicht auf screen: das ist im scharfen Spiel (Faktor über 1) größer.
    Surface frame(view_width(), kOutH);
    game_->draw(frame, in, false);
    preview_ = make_preview(frame.pixels(), frame.width(), frame.height());
}

// Was die Zeilen "Load game" und "Save game" des internen Menüs jetzt dürfen (nicht bei -game: dort gibt es kein
// Spielmenü).
MenuContext GameShell::menu_context() const {
    MenuContext c;
    const State st = flow_.state();
    const bool in_game_menu = st == State::Playing || st == State::GameMenu;
    if (coop_.is_guest()) return c;
    c.load_ok = !opt_.direct && (in_game_menu || st == State::MainMenu || st == State::GameOver);
    c.save_ok = !opt_.direct && in_game_menu && flow_.save_allowed() && game_ && can_save(game_->session());
    return c;
}

// Gewählte Zeile des internen Menüs: aus dem Spiel wie Esc zum Spielmenü, von dort die Seite (Zurück führt ins
// Spielmenü).
void GameShell::menu_action(InternalMenu::Action a, const InputFrame& in) {
    const bool saving = a == InternalMenu::Action::SaveGame;
    if (flow_.state() == State::Playing) {
        capture_preview(in);
        flow_.escape();
    }
    if (saving)
        flow_.open_save();
    else
        flow_.open_load();
    open_page(saving ? ui::SaveLoadPage::Mode::Save : ui::SaveLoadPage::Mode::Load);
}

// Beim Chronisten (Skriptfunktion 302): Seite "Speichern", danach zurück ins Spiel. Gilt auch ohne save_anywhere.
void GameShell::chronicler_save(const InputFrame& in) {
    capture_preview(in);
    flow_.open_chronicler_save();
    open_page(ui::SaveLoadPage::Mode::Save);
}

// Alter Zustand verlassen: alle Stimmen enden, bevor der neue Musik und Schleifen anwirft.
void GameShell::stop_sounds() {
    if (!device_) return;
    device_->stop_all();
    device_->set_hold(false);
}

// Entwicklerzeilen des internen Menüs gelten neben den Schaltern -combat-bot und -autopilot.
void GameShell::apply_dev(GameView& v) {
    v.set_combat_bot(opt_.combat_bot || imenu_.combat_bot());
    v.set_autopilot(opt_.autopilot || imenu_.autopilot());
    v.session().set_seed(opt_.seed);
}

void GameShell::configure(GameView& v) {
    v.set_energy_bars(settings_.energy_always);
    v.set_menu_auto_close(settings_.menu_auto_close);
    v.session().set_party_limit(settings_.party_limit());
    v.set_dialogue(settings_.subtitles(), settings_.speech());
    v.set_modern_controls(opt_.controls == "modern" || settings_.modern_controls(), opt_.magic_modern);
    apply_dev(v);
    v.set_speed(opt_.speed);
    story_movies_ = MovieRequests();
    host_movie_.clear();
    v.session().set_movie_sink(&story_movies_);
    if (!coop_.is_guest()) v.use_mods(mod_set_, settings_.menu_key);  // they change the game, that is up to the host
    coop_.attach(v);
}

void GameShell::end_game() {
    stop_sounds();
    if (game_) game_->log_summary();
    game_.reset();
}

// Teleporter (game/teleport.h): into any room, from the menus as well. Writes no savegame. "As carried" keeps the
// running game; without one, or with a dead party, it is a new one.
void GameShell::teleport(const std::string& room, Gear gear) {
    if (coop_.is_guest()) return;
    const bool carried = gear != Gear::NewGame && flow_.in_game() && flow_.state() != State::GameOver && game_ &&
                         game_->session().primary_actor() && !party_defeated(game_->session());
    const bool from_play = flow_.state() == State::Playing;
    try {
        if (carried) {
            if (!from_play) stop_sounds();
            story_movies_ = MovieRequests();
            game_->session().debug_goto(room);
        } else {
            std::unique_ptr<GameView> v(new GameView(data_, device_));
            stop_sounds();
            configure(*v);
            GameStart s;
            s.room = room;
            v->start(s);
            game_ = std::move(v);
        }
        if (gear == Gear::Everything) give_everything(game_->session(), game_->items());
        log_line("Teleporter: %s, equipment %d", game_->session().room().name.c_str(), int(gear));
        menu_.open(ui::MainMenu::Page::Main);
        flow_.jumped();
        jump();
    } catch (const std::exception& e) {
        log_line("Teleporter %s: %s", room.c_str(), e.what());
        if (carried) flow_.jumped(), flow_.escape(), flow_.main_menu();  // the game may be half way out of its room
    }
}

void GameShell::log_menu(bool menu_on) {
    if (menu_on != menu_was_on_) {
        log_line("Internes Menü %s (Takt %llu, Spieltakt %lld)", menu_on ? "geöffnet" : "geschlossen",
                 (unsigned long long)clock_.tick(), game_ ? (long long)game_->session().ticks() : -1LL);
        menu_was_on_ = menu_on, menu_layout_.clear();
    }
    if (!menu_on) return;
    std::string layout = geometry_text(imenu_.geometry(kOutW, kOutH));
    if (layout != menu_layout_) log_line("Internes Menü %s", layout.c_str()), menu_layout_.swap(layout);
}

// Bildbeleg: unter Direct3D 9 das, was die Ausgabe zeigt (Fenstergröße), sonst das Spielbild.
void GameShell::save_shot(const std::string& f) {
    if (!opt_.headless) win_.present(shown_);
    Surface out(1, 1);
    (win_.read_presented(out) ? out : shown_).save_bmp(f);
}

// Aufträge der Zustandsmaschine; `t` ist die Spielzeit, ab der ein Film läuft.
void GameShell::run_requests(double t) {
    for (const ShellFlow::Request& r : flow_.take_requests()) run_request(r, t);
    if (flow_.state() != State::Movie && movie_.video) movie_.video.reset();
    open_or_close_credits();
    if (opt_.direct && flow_.state() == State::MainMenu) running_ = false;  // -game: Abspann gezeigt
    if (flow_.state() != logged_) {
        log_line("Ablauf: %s (Takt %llu)", state_name(flow_.state()), (unsigned long long)clock_.tick());
        logged_ = flow_.state();
    }
}

void GameShell::run_request(const ShellFlow::Request& r, double t) {
    switch (r.kind) {
        case ShellFlow::Request::Kind::PlayMovie:
            play_movie(r.movie, t);
            break;
        case ShellFlow::Request::Kind::NewGame:
            stop_sounds();
            game_.reset(new GameView(data_, device_));
            configure(*game_);
            game_->start(opt_.start);
            if (opt_.start.load.empty()) log_line("Neues Spiel in %s", game_->session().room().name.c_str());
            jump();
            break;
        case ShellFlow::Request::Kind::LoadGame:
            load_game(r.slot);
            break;
        case ShellFlow::Request::Kind::JoinGame:
            stop_sounds();
            game_ = std::make_unique<GameView>(data_, device_);
            configure(*game_);
            jump();
            break;
        case ShellFlow::Request::Kind::EndGame:
            if (game_) coop_.close(game_.get());
            end_game();
            break;
        case ShellFlow::Request::Kind::Quit:
            running_ = false;
            break;
        case ShellFlow::Request::Kind::GameMovieDone:
            if (game_ && !coop_.is_guest()) game_->session().finish_movie();  // die Logik läuft weiter
            jump();
            break;
    }
}

void GameShell::play_movie(const std::string& movie, double t) {
    movie_.video.reset();
    movie_.failed = false;
    try {
        movie_.video.reset(new VideoView(data_, movie, false, false));
        if (device_ && opt_.speed == 1) {  // ab Tempo 2 ist auch das Spiel stumm
            // Die AVI bringen eigenen Ton mit: Musik und Stimmen des Raums enden, die Smacker (ohne Ton) lassen sie
            // weiterlaufen.
            if (movie.size() > 4 && movie.compare(movie.size() - 4, 4, ".avi") == 0) stop_sounds();
            movie_.video->start_audio(*device_, fixed_ ? VideoView::Clock::Update : VideoView::Clock::Sound);
        }
        movie_.start = t;
        log_line("Film %s", movie.c_str());
    } catch (const std::exception& e) {
        log_line("Film %s: %s", movie.c_str(), e.what());
        movie_.failed = true;  // fehlender oder kaputter Film: im nächsten Takt weiter
    }
}

void GameShell::load_game(int slot) {
    try {
        SaveGame g = store_.read(slot);
        std::unique_ptr<GameView> v(new GameView(data_, device_));
        stop_sounds();
        v->load(g.session);
        game_ = std::move(v);
        configure(*game_);
        log_line("Spielstand %d geladen: \"%s\", %s, Takt %lld", slot + 1, g.info.name.c_str(), g.info.room.c_str(),
                 (long long)g.info.ticks);
        jump();
    } catch (const std::exception& e) {
        log_line("Laden: %s", e.what());
        flow_.load_failed();
        open_page(ui::SaveLoadPage::Mode::Load);
        page_.set_message(failure_message(assets_, ui::Own::LoadFailed, e));
    }
}

void GameShell::open_or_close_credits() {
    if (flow_.state() == State::Credits && !credits_) {
        try {
            credits_.reset(new ui::Credits(data_));
            // Musiktabelle der Exe (0x6c6708): CREDITS, volle Lautstärke, einmal (belegt).
            if (device_) device_->play_music("credits", 1.0f, false);
        } catch (const std::exception& e) {
            log_line("Abspann: %s", e.what());
            flow_.credits_finished();
        }
    } else if (flow_.state() != State::Credits && credits_) {
        credits_.reset();
        stop_sounds();
    }
}

// Co-op, once per step in every state: orders in, states out, or the other way round.
void GameShell::exchange(bool playing) {
    if (!game_)
        coop_.wait();
    else
        game_->exchange(playing);
    if (scripted_ && game_) coop_.log_state(*game_);
    if (coop_.lost()) {
        flow_.host_gone();
        return;
    }
    if (!game_ || !coop_.is_guest() || host_movie_ == game_->session().story().movie()) return;
    host_movie_ = game_->session().story().movie();
    if (host_movie_.empty())
        flow_.movie_finished();  // the host has seen it or skipped it
    else
        flow_.play_game_movie(host_movie_);
}

void GameShell::prepare_window() {
    if (win_.take_mode_changed()) {  // Alt+Enter: Vollbild bleibt für den nächsten Start gespeichert
        settings_.fullscreen = win_.mode() != WindowMode::Windowed;
        persist_settings();
    }
    // Maus nur im laufenden Spiel einfangen; Menüs, Filme und Seiten lassen sie frei.
    win_.set_mouse_confined(!opt_.direct && flow_.state() == State::Playing && !imenu_.is_open());
    // -game: Esc beendet, im Menü und im Handel ist es "zurück"
    if (opt_.direct) win_.set_escape_closes(!imenu_.is_open() && !(game_ && game_->trade_open()));
}

InputFrame GameShell::logic_step(int step, int ticks) {
    StepInput s = read_input(step);
    s.ticks = ticks;
    if (opt_.snapshot_tick == (long long)clock_.tick()) snapshots_.request(opt_.snapshot);
    update_internal_menu(s);
    if (s.menu_on && movie_.video) movie_.start += ticks / double(kTicksPerSecond);
    s.esc = s.in.ui.key(VK_ESCAPE);
    s.t = s.in.ui.time;
    update_state(s);
    if (flow_.state() == State::MainMenu && !game_) coop_.close(nullptr);  // nobody plays any more
    exchange(flow_.state() == State::Playing && !s.menu_on);
    run_requests(s.t);
    if (game_) game_->set_running(flow_.state() == State::Playing && !s.menu_on);
    if (opt_.shot_tick == (long long)clock_.tick()) s.shots.push_back(opt_.shot);
    if (opt_.quit_tick == (long long)clock_.tick()) running_ = false;
    save_shots(s);
    for (int i = 0; i < ticks; ++i) clock_.step();
    return s.in;
}

StepInput GameShell::read_input(int step) {
    StepInput s;
    s.in.output_w = view_width(), s.in.output_h = kOutH;
    std::vector<InputEvent> events;
    if (scripted_) {
        player_.step(int64_t(clock_.tick()), s.in, s.typed, events);
    } else {  // Flanken und getippte Zeichen nur im ersten Schritt eines Bilds: ein Tastendruck gilt einmal
        window_in_.read(win_, s.in, step == 0 ? WindowInput::Edges::Yes : WindowInput::Edges::No,
                        settings_.left_hand_mouse);
        if (step == 0) s.typed = typed_from_keys(s.in.ui, s.in.shift);
    }
    s.in.ui.time = clock_.seconds();
    if (s.in.ui.key(VK_F11) && perf_.key(VK_F11, s.in.ctrl)) {  // the press is used up, game and menu do not see it
        s.in.ui.key_pressed[VK_F11] = false;
        s.in.key_down[VK_F11] = false;
        settings_.performance_display = perf_.level();
        imenu_.refresh(settings_);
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
                running_ = false;
                break;
            case InputKind::Snapshot:
                snapshots_.request(e.text);
                break;
            default:
                pending_.push_back(e);
                break;
        }
    }
}

// Internes Menü (F10): offen gehört ihm die Eingabe, Spiel, Filme und Abspann stehen, die Uhr läuft weiter.
void GameShell::update_internal_menu(StepInput& s) {
    const InternalMenu::Result im = imenu_.update(s.in, settings_, menu_context());
    if (im.settings_changed) apply_settings();
    if (im.dev_changed && game_) apply_dev(*game_);
    if (im.action == InternalMenu::Action::Teleport)
        teleport(im.room, im.gear);
    else if (im.action != InternalMenu::Action::None)
        menu_action(im.action, s.in);
    s.menu_on = imenu_.is_open();
    log_menu(s.menu_on);
    if (im.consumed) {
        s.in = InternalMenu::withheld(s.in);
        s.typed.clear();
    }
}

void GameShell::update_state(StepInput& s) {
    switch (flow_.state()) {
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
            running_ = false;
            break;
    }
}

bool GameShell::skip_pressed(const StepInput& s) const {
    return opt_.autopilot || s.esc || s.in.ui.key(VK_SPACE) || s.in.ui.key(VK_RETURN) || s.in.ui.left_pressed;
}

void GameShell::update_movie(const StepInput& s) {
    if (skip_pressed(s)) {
        log_line("Film %s übersprungen", flow_.movie().c_str());
        flow_.movie_finished();
    } else if (!movie_.video) {
        if (movie_.failed) flow_.movie_finished();  // sonst kommt der Film erst mit den Aufträgen dieses Takts
    } else if (s.t - movie_.start >= movie_.video->duration()) {
        flow_.movie_finished();  // dekodiert wird erst beim Zeichnen
    }
}

void GameShell::update_main_menu(const StepInput& s) {
    const ui::MenuAction a = menu_.update(s.in.ui);
    if (a.kind == ui::MenuAction::NewGame)
        flow_.new_game();
    else if (a.kind == ui::MenuAction::Coop) {
        flow_.open_coop();
        coop_.open_page(ui::CoopPage::Mode::MainMenu, settings_);
    } else if (a.kind == ui::MenuAction::Quit)
        flow_.quit();
    else if (a.kind == ui::MenuAction::SettingsChanged)
        settings_changed(menu_.settings());
    const ui::MainMenu::Page p = menu_.page();
    if (p == ui::MainMenu::Page::Load) {
        menu_.open(ui::MainMenu::Page::Main);
        flow_.open_load();
        open_page(ui::SaveLoadPage::Mode::Load);
    } else if (flow_.state() == State::MainMenu &&
               (p == ui::MainMenu::Page::Options || p == ui::MainMenu::Page::Prefs || p == ui::MainMenu::Page::Sound)) {
        flow_.open_options();
    } else if (flow_.state() == State::MainOptions && p == ui::MainMenu::Page::Main) {
        flow_.back();
    }
}

void GameShell::update_save_page(const StepInput& s) {
    const ui::SavePageAction a = page_.update(s.in.ui, s.typed);
    if (a.kind == ui::SavePageAction::Back) {
        flow_.back();
        if (flow_.state() == State::GameMenu) game_menu_.open(ui::GameMenu::Mode::Pause, flow_.save_allowed());
        if (flow_.state() == State::GameOver) game_menu_.open(ui::GameMenu::Mode::GameOver, false);
    } else if (a.kind == ui::SavePageAction::Load) {
        flow_.load(a.slot);
    } else if (a.kind == ui::SavePageAction::Delete) {
        const bool ok = store_.remove(a.slot);
        log_line("Spielstand %d gelöscht: %s", a.slot + 1, ok ? "ja" : "nein");
        page_.set_slots(slot_views(store_, assets_.strings()));
    } else if (a.kind == ui::SavePageAction::Save && game_) {
        save_game(a.slot, a.name);
    }
}

void GameShell::save_game(int slot, const std::string& name) {
    try {
        const SaveGame g = save_to_slot(game_->session(), store_, slot, name, preview_);
        log_line("Spielstand %d gespeichert: \"%s\", %s, Takt %lld, %zu Byte Zustand", slot + 1, name.c_str(),
                 g.info.room.c_str(), (long long)g.info.ticks, g.session.size());
        flow_.saved();
        if (flow_.state() == State::GameMenu) game_menu_.open(ui::GameMenu::Mode::Pause, flow_.save_allowed());
    } catch (const std::exception& e) {
        log_line("Speichern: %s", e.what());
        page_.set_message(failure_message(assets_, ui::Own::SaveFailed, e));
    }
}

void GameShell::update_playing(StepInput& s) {
    if (s.esc && !opt_.direct && !(game_ && game_->trade_open())) {
        capture_preview(s.in);
        flow_.escape();
        const bool guest = coop_.is_guest();
        game_menu_.open(ui::GameMenu::Mode::Pause,
                        !guest && flow_.save_allowed() && game_ && can_save(game_->session()), !guest);
    } else if (s.chronicler) {
        chronicler_save(s.in);
    } else if (s.end) {
        flow_.game_completed();
    } else if (game_ && !s.menu_on) {
        play(s);
    }
}

void GameShell::play(StepInput& s) {
    for (const InputEvent& e : pending_) {
        try {
            apply_input_event(game_->session(), e, s.in);
        } catch (const std::exception& ex) {
            log_line("Eingabefolge: %s", ex.what());
        }
    }
    pending_.clear();
    game_->update(s.in, s.ticks);
    if (game_->take_pointer(s.in.output_w, s.in.ui.mouse_x, s.in.ui.mouse_y)) {
        if (scripted_)
            player_.set_mouse(s.in.ui.mouse_x, s.in.ui.mouse_y);
        else
            win_.set_mouse_in(s.in.output_w, s.in.output_h, s.in.ui.mouse_x, s.in.ui.mouse_y);
    }
    if (game_->session().room_changes() != rooms_seen_) jump();
    snapshots_.step(game_->session());
    if (coop_.is_guest()) return;  // what follows is up to the host
    // Der Autopilot speichert nicht: die Anforderung verfällt, die Seite hielte den Lauf an.
    if (game_->session().story().take_save_request() && !opt_.autopilot) chronicler_save(s.in);
    if (!story_movies_.movie.empty()) {
        flow_.play_game_movie(story_movies_.movie);
        story_movies_.movie.clear();
    } else if (story_movies_.ended) {
        story_movies_.ended = false;
        flow_.game_completed();
        return;
    }
    // Tod der Gruppe (CombatSystem, nach der Todesanimation) oder Ereignis "die" im Eingabeskript.
    if (!opt_.direct && (s.die || game_->party_dead() || party_defeated(game_->session()))) {
        flow_.party_defeated();
        game_menu_.open(ui::GameMenu::Mode::GameOver, false);
    }
}

void GameShell::update_game_menu(const StepInput& s) {
    switch (game_menu_.update(s.in.ui).kind) {
        case ui::GameMenuAction::Resume:
            flow_.resume();
            break;
        case ui::GameMenuAction::Save:
            flow_.open_save();
            open_page(ui::SaveLoadPage::Mode::Save);
            break;
        case ui::GameMenuAction::Load:
            flow_.open_load();
            open_page(ui::SaveLoadPage::Mode::Load);
            break;
        case ui::GameMenuAction::Coop:
            flow_.open_coop();
            coop_.open_page(ui::CoopPage::Mode::ClosedGame, settings_);
            break;
        case ui::GameMenuAction::Options:
            flow_.open_options();
            options_.set_settings(to_menu(settings_));
            options_.open(ui::MainMenu::Page::Options);
            break;
        case ui::GameMenuAction::MainMenu:
            flow_.main_menu();
            break;
        case ui::GameMenuAction::Quit:
            flow_.quit();
            break;
        case ui::GameMenuAction::None:
            break;
    }
}

void GameShell::update_game_options(const StepInput& s) {
    const ui::MenuAction a = options_.update(s.in.ui);
    if (a.kind == ui::MenuAction::SettingsChanged) settings_changed(options_.settings());
    if (options_.page() == ui::MainMenu::Page::Main) {
        flow_.back();
        game_menu_.open(ui::GameMenu::Mode::Pause, flow_.save_allowed());
    }
}

void GameShell::update_coop_page(const StepInput& s) {
    const Settings before = settings_;
    const CoopShell::Next next = coop_.update_page(s.in.ui, s.typed, settings_, game_.get());
    if (!(settings_ == before)) persist_settings();
    if (next == CoopShell::Next::Back) {
        flow_.back();
        if (flow_.state() == State::GameMenu) game_menu_.open(ui::GameMenu::Mode::Pause, flow_.save_allowed());
    } else if (next == CoopShell::Next::NewGame) {
        flow_.new_game();
    } else if (next == CoopShell::Next::SavedGame) {
        flow_.open_load();
        open_page(ui::SaveLoadPage::Mode::Load);
    } else if (coop_.may_enter()) {
        flow_.join_game();
    }
}

void GameShell::update_credits(const StepInput& s) {
    // Abbrechen ist eigene Zugabe wie bei den Filmen, die Exe liest hier keine Eingabe.
    if (skip_pressed(s)) {
        log_line("Abspann übersprungen");
        flow_.credits_finished();
    } else if (credits_ && !s.menu_on) {
        for (int i = 0; i < s.ticks; ++i) credits_->tick();
        if (credits_->done()) flow_.credits_finished();
    }
}

void GameShell::save_shots(const StepInput& s) {
    if (!s.shots.empty()) render(s.in);
    for (const std::string& f : s.shots) {
        save_shot(f);
        log_line("Bild gespeichert: %s (%s, Takt %llu%s%s)", f.c_str(), state_name(flow_.state()),
                 (unsigned long long)clock_.tick(), game_ ? ", " : "",
                 game_ && game_->session().has_room() ? game_->session().room().name.c_str() : "");
    }
}

// Bild des Zustands nach `shown` (mit Helligkeit).
void GameShell::render(const InputFrame& in) {
    const State ds = flow_.state();
    const int width = view_width();
    const int factor = sharp_factor();
    if (screen_.width() != width * factor || screen_.height() != kOutH * factor)
        screen_ = Surface(width * factor, kOutH * factor), shown_ = Surface(width * factor, kOutH * factor);
    const bool menu_cursor = draw_state(ds, in, factor);
    imenu_.draw(screen_, assets_);
    if (menu_cursor || imenu_.is_open()) {  // der Zeiger des Spiels bleibt auch über dem Menü (es bedient die Maus)
        cursor_.set_kind(ui::MouseCursor::Arrow);
        cursor_.update(in.ui.time);
        cursor_.draw(screen_, assets_.palette(), in.ui.mouse_x, in.ui.mouse_y);
    }
    // Der Abspann setzt die Palettenstufe der Exe auf 5 (0x49b0b0), vermutet: Helligkeit in der Mitte.
    apply_brightness(screen_, shown_, lut_, settings_.brightness == 50 || ds == State::Credits);
}

// Draws state `ds` to `screen`; true if the menu pointer belongs on top.
bool GameShell::draw_state(State ds, const InputFrame& in, int factor) {
    switch (ds) {
        case State::Movie:
            screen_.clear(0);
            // broken further in: skipped like one that does not open
            if (movie_.video && !movie_.video->show(in.ui.time - movie_.start, screen_))
                movie_.video.reset(), movie_.failed = true;
            return false;
        case State::MainMenu:
        case State::MainOptions:
            menu_.draw(screen_);
            return true;
        case State::MainLoad:
            draw_title();
            page_.draw(screen_);
            return true;
        case State::MainCoop:
            draw_title();
            coop_.draw_page(screen_);
            return true;
        case State::Playing:
            if (game_ && factor > 1)
                game_->draw_sharp(screen_, factor, in);
            else if (game_)
                game_->draw(screen_, in, !imenu_.is_open());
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
            if (credits_) credits_->draw(screen_);
            return false;
        case State::Quit:
            break;
    }
    return true;
}

// Nur das Titelbild, ohne die Einträge des Hauptmenüs.
void GameShell::draw_title() {
    screen_.clear(0);
    screen_.blit(title_.image, title_.palette, (kOutW - title_.image.width) / 2, (kOutH - title_.image.height) / 2);
}

void GameShell::draw_over_game(State ds, const InputFrame& in) {
    if (game_)
        game_->draw(screen_, in, false);
    else
        screen_.clear(0);
    if (ds == State::GameMenu || ds == State::GameOver)
        game_menu_.draw(screen_);
    else if (ds == State::GameOptions)
        options_.draw(screen_);
    else if (ds == State::GameCoop)
        coop_.draw_page(screen_);
    else
        page_.draw(screen_);
}

void GameShell::show_frame(const InputFrame& last_in, double wall) {
    if (!opt_.headless) {
        render(last_in);
        perf_.frame();
        win_.present(shown_);
        if (!output_logged_) output_logged_ = true, log_line("Ausgabe: %s", win_.output_info().c_str());
    }
    if (!shot_done_ && wall >= opt_.shot_at) {
        if (opt_.headless) render(last_in);
        save_shot(opt_.shot);
        log_line("Bild gespeichert: %s", opt_.shot.c_str());
        shot_done_ = true;
    }
}

void GameShell::wait_for_next_frame() {
    if (opt_.headless) return;  // so schnell die CPU kann
    if (!fixed_) {
        sleep_ms(5);
        return;
    }
    const double ahead = clock_.seconds() / opt_.speed - wall_now();
    if (ahead > 0) sleep_ms(uint32_t(ahead * 1000.0));
}

void GameShell::finish() {
    if (!opt_.snapshot.empty() && opt_.snapshot_tick < 0) snapshots_.request(opt_.snapshot);  // am Ende des Laufs
    if (game_) snapshots_.step(game_->session());
    if (snapshots_.waiting())
        log_line("Schnappschuss nicht geschrieben: seit der Anforderung konnte nicht gespeichert werden");
    log_line("%.1f s Spielzeit in %.2f s (%llu Takte)", clock_.seconds(), wall_now(),
             (unsigned long long)clock_.tick());
    end_game();
    log_line("Ablauf beendet in %s", state_name(flow_.state()));
}

}  // namespace

// The game unless the command line asks for a viewer (platform/start_mode.h).
bool game_requested() {
    return starts_game(std::vector<std::string>(process_argv() + 1, process_argv() + process_argc()));
}

int run_game() {
    const Options opt = parse_options();
    open_start_log(opt.log);
    const setup::Edition edition = setup::edition_of(opt.data);
    for (const std::string& line : setup::log_head(edition)) log_line("%s", line.c_str());
    if (!edition.found) throw NoGameData(edition.text);
    // The last "Step:" line of a log that ends early says where the start stopped.
    log_line("Step: settings and mods");
    GameData data(opt.data);
    // Hintergrundmodus ohne ausdrückliches -ini: silver.ini neben der Exe weder lesen noch schreiben, Testläufe
    // sollen die Einstellungen des Spielers nicht ändern (re-playbook Abschnitt 18). -game liest sie nie.
    const bool persist = opt.ini_given || (!opt.direct && !background_mode());
    Settings settings = start_settings(opt, persist);
    const std::shared_ptr<const mods::ModSet> mod_set = load_mods(opt, settings, data);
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

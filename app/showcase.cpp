#include "showcase.h"

#include "platform/args.h"
#include "platform/clock.h"
#include "platform/os.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "audio/audio_device.h"
#include "core/file.h"
#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/playthrough.h"
#include "game/settings.h"
#include "game/story.h"
#include "game_view.h"
#include "gfx/surface.h"
#include "mods/mod_set.h"
#include "platform/window.h"
#include "re/mem_limit.h"
#include "re/video_recorder.h"
#include "ui/showcase_banner.h"
#include "ui/ui_assets.h"

namespace silver {

using namespace silver::game;

namespace {

struct Options {
    std::string data;
    RECT tile = {};
    bool tile_given = false;
    int speed = 1;
    bool sound = false;
    bool hold = false;
    bool mute = false;
    bool music = true;  // -showcase-nomusic
    uint32_t seed = 1;  // -autopilot-seed
    std::string shot;
    std::string record;        // -showcase-record
    std::string from, to;      // -autopilot-from / -autopilot-to: Abschnitte des Laufs (Karte 3983)
    std::string saves;         // -autopilot-saves: Ordner der Spielstände der Abschnitte
    double tempo = 1.0;        // -showcase-tempo: Geschwindigkeit des Videos, die Logik läuft unverändert
    long long shot_tick = -1;  // ohne: -shot nimmt das Schlussbild
    long long quit_tick = -1;
    double quit_after = 0;
};

// Kachel aus "x,y,breite,höhe".
RECT parse_tile(const std::string& v) {
    int x = 0, y = 0, w = 0, h = 0;
    if (std::sscanf(v.c_str(), "%d,%d,%d,%d", &x, &y, &w, &h) != 4 || w < 1 || h < 1)
        throw std::runtime_error("-showcase-window braucht x,y,breite,höhe: " + v);
    return {x, y, x + w, y + h};
}

// Schalter für Aufnahme und Teillauf; false: kennt er nicht.
bool take_run_option(Options& o, const std::string& a, const std::function<std::string()>& next) {
    if (a == "-showcase-record")
        o.record = next();
    else if (a == "-showcase-tempo")
        o.tempo = std::max(1.0, std::atof(next().c_str()));
    else if (a == "-showcase-nomusic")
        o.music = false;
    else if (a == "-autopilot-from")
        o.from = next();
    else if (a == "-autopilot-to")
        o.to = next();
    else if (a == "-autopilot-saves")
        o.saves = next();
    else if (a == "-autopilot-seed")
        o.seed = uint32_t(std::strtoul(next().c_str(), nullptr, 10));
    else
        return false;
    return true;
}

Options parse_options() {
    Options o;
    for (int i = 1; i < process_argc(); ++i) {
        const std::string a = process_argv()[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= process_argc()) throw std::runtime_error("Wert fehlt nach " + a);
            return process_argv()[++i];
        };
        if (a == "-showcase" || a == "-background")
            continue;
        else if (a == "-showcase-window") {
            o.tile = parse_tile(next());
            o.tile_given = true;
        } else if (a == "-showcase-speed")
            o.speed = std::max(1, std::atoi(next().c_str()));
        else if (a == "-showcase-sound")
            o.sound = true;
        else if (a == "-showcase-hold")
            o.hold = true;
        else if (a == "-data")
            o.data = next();
        else if (a == "-mute")
            o.mute = true;
        else if (take_run_option(o, a, next))
            continue;
        else if (a == "-shot")
            o.shot = next();
        else if (a == "-shot-tick")
            o.shot_tick = std::atoll(next().c_str());
        else if (a == "-quit-tick")
            o.quit_tick = std::atoll(next().c_str());
        else if (a == "-quit")
            o.quit_after = std::atof(next().c_str());
        else
            throw std::runtime_error("unbekannte Option für das Schaufenster: " + a);
    }
    if (o.data.empty()) o.data = executable_dir();
    // Installiert oder entpackt (re-silver.exe): im eigenen Ordner. Sonst wie die Tests: .local/playthrough neben
    // .local/bin.
    if (o.saves.empty()) {
        // Linux archive: the program is "re-silver" without ".exe".
        const bool unpacked = file_exists(join_path(executable_dir(), "re-silver.exe")) ||
                              file_exists(join_path(executable_dir(), "re-silver"));
        const std::string base = unpacked ? executable_dir() : join_path(executable_dir(), "..");
        o.saves = join_path(base, "playthrough");
    }
    if (!o.record.empty()) o.speed = 1;  // ab Tempo 2 wäre der Spielton stumm
    return o;
}

// Routentext (app/CMakeLists.txt). Windows: aus den Ressourcen der Exe (route_<abschnitt> RCDATA), macOS: Dateien
// routes/<abschnitt>.route neben der Datei (CMake kopiert sie).
#ifdef _WIN32
std::string embedded_route(const std::string& section) {
    const HRSRC res = FindResourceA(nullptr, ("route_" + section).c_str(), MAKEINTRESOURCEA(10));  // RT_RCDATA
    const HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
    const char* text = mem ? static_cast<const char*>(LockResource(mem)) : nullptr;
    if (!text) throw std::runtime_error("Route " + section + " fehlt in der Exe");
    return std::string(text, SizeofResource(nullptr, res));
}
#else
std::string embedded_route(const std::string& section) {
    const std::vector<uint8_t> bytes = read_file(join_path(join_path(executable_dir(), "routes"), section + ".route"));
    return std::string(bytes.begin(), bytes.end());
}
#endif

// Welche Abschnitte der Lauf spielt (-autopilot-from / -autopilot-to, Karte 3983).
struct SectionSpan {
    size_t first = 0, stop = 0;
    bool partial = false;
};

SectionSpan section_span(const Options& opt, const std::vector<std::string>& sections) {
    auto index = [&](const std::string& name) {
        const auto it = std::find(sections.begin(), sections.end(), name);
        if (it == sections.end()) throw std::runtime_error("Abschnitt unbekannt: " + name);
        return size_t(it - sections.begin());
    };
    SectionSpan span;
    span.first = opt.from.empty() ? 0 : index(opt.from);
    span.stop = opt.to.empty() ? sections.size() : index(opt.to) + 1;
    span.partial = !opt.from.empty() || !opt.to.empty();
    return span;
}

struct Closed {};  // Fenster zu, Esc oder Ende aus den Schaltern: bricht den Lauf mitten in einer Handlung ab

constexpr int kOutW = 640, kOutH = 480;
constexpr int kVideoW = 1920, kVideoH = 1080;

// Ohne -showcase-window: das Fenster in der größten passenden Stufe, die Kachel als Außenmaß mit Rahmen.
RECT fitting_tile() {
    const int k = Window::fitting_scale(kOutW, kOutH);
    RECT rc = {0, 0, kOutW * k, kOutH * k};
#ifdef _WIN32
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
#endif
    return {0, 0, rc.right - rc.left, rc.bottom - rc.top};
}

// Der Lauf: je Takt ein Bild, Leerlauf vorgespult, auf Wunsch als Video aufgenommen.
class ShowcaseRun {
public:
    ShowcaseRun(const Options& opt, Window& win, AudioDevice* device, GameView& view, Playthrough& route,
                const ui::UiAssets& assets);
    // false: der Lauf brach ab.
    bool play(const std::vector<std::string>& routes, SectionSpan span, int total);
    void finish_recording();

private:
    double wall() const { return now_seconds() - start; }
    bool expired() const { return opt.quit_after > 0 && wall() >= opt.quit_after; }
    void take_shot();
    void record(const std::vector<std::string>& lines);
    void drop_sound();
    void show(const std::vector<std::string>& lines);
    bool idling();
    void on_tick(int total);
    void hold_end(bool ok);

    const Options& opt;
    Window& win;
    AudioDevice* const device;
    GameView& view;
    GameSession& session;
    Playthrough& route;
    const ui::UiAssets& assets;
    const bool recording;
    Surface screen{kOutW, kOutH};
    InputFrame in;
    re::VideoRecorder recorder;
    re::VideoPacer pacer;
    std::vector<int16_t> sound;  // Ton eines Bildes, Stereo
    Surface video;
    long long small_rooms = 0;  // Bilder aus Räumen, die nur 640 Pixel breit sind
    long long spoken = 0;       // Takte mit gesprochener Dialogzeile, immer ein Bild je Takt
    double start = 0;
    long long ticks = 0, base_tick = 0;
    double base_time = 0;
    bool shot_done;
    Surface banner{960, 540};  // Einblendung in halber Videogröße, doppelt eingesetzt
    // Leerlauf (der Held steht, niemand verliert Lebenspunkte, kein Dialog, kein Film) wird vorgespult: der Fahrer
    // wartet an manchen Stellen minutenlang (Tür, die erst ein Skript öffnet). Die Takte bleiben dieselben wie im
    // Test, nur Uhr und Zeichnen fallen weg. Die Aufnahme (1x, ohne Einblendung) schneidet Leerlauf ab der zehnten
    // Sekunde heraus.
    const int idle_after;
    int idle = 0;
    long long skipped = 0, health = 0;
    Vec3 stood;
};

ShowcaseRun::ShowcaseRun(const Options& o, Window& w, AudioDevice* d, GameView& v, Playthrough& r,
                         const ui::UiAssets& a)
    : opt(o),
      win(w),
      device(d),
      view(v),
      session(v.session()),
      route(r),
      assets(a),
      recording(!o.record.empty()),
      pacer(o.tempo),
      video(recording ? kVideoW : 1, recording ? kVideoH : 1),
      shot_done(o.shot.empty()),
      idle_after((recording ? 10 : 5) * kTicksPerSecond) {
    in.output_w = kOutW, in.output_h = kOutH;
    in.ui.mouse_x = in.ui.mouse_y = -1000;  // kein Zeiger im Bild
    if (recording) {
        re::VideoFormat format;
        format.width = kVideoW, format.height = kVideoH, format.fps = kTicksPerSecond;
        format.audio_rate = int(device->mixer().rate());
        format.pixels = "bgr0";
        if (!recorder.open(opt.record, format)) throw std::runtime_error("Aufnahme: " + recorder.error());
    }
    start = now_seconds();
}

bool ShowcaseRun::play(const std::vector<std::string>& routes, SectionSpan span, int total) {
    const std::vector<std::string>& sections = playthrough_sections();
    route.print = [](const std::string& line) { log_line("%s", line.c_str()); };
    route.before_load = [this]() {
        if (device) device->stop_all(), device->set_hold(false);
        view.reset_view();
    };
    route.on_tick = [this, total]() { on_tick(total); };

    bool ok = true;
    try {
        std::vector<std::string> last;
        if (span.first > 0 && !route.load(sections[span.first - 1]))
            ok = false, last = {"Abbruch: " + route.error(), "Hilfen: " + std::to_string(route.helps())};
        for (size_t i = span.first; i < span.stop && last.empty(); ++i) {
            log_line("Schaufenster: Abschnitt %s ab Bild %lld", sections[i].c_str(), recorder.frames());
            if (ok = route.run(sections[i], routes[i]); !ok)
                last = {"Abbruch: " + (route.failure().empty() ? route.error() : route.failure()),
                        "Hilfen: " + std::to_string(route.helps())};
        }
        if (last.empty()) last = {route.finished()};
        for (const std::string& line : last) log_line("Schaufenster: %s (Takt %lld)", line.c_str(), ticks);
        if (recording)  // 5 s auf dem letzten Bild
            for (int i = 0; i < 5 * kTicksPerSecond; ++i) record({route.status(total).front()});
        else
            show(last);
        if (!shot_done) take_shot();
        hold_end(ok);
    } catch (const Closed&) {
        log_line("Schaufenster beendet nach %lld Takten, davon %lld vorgespult", ticks, skipped);
    }
    return ok;
}

// Nach dem Ende kEndHold Sekunden stehen lassen, ein Abbruch oder -showcase-hold bleibt bis zum Schließen; im
// Hintergrund sieht niemand zu.
void ShowcaseRun::hold_end(bool ok) {
    const double kEndHold = 10.0, ended = wall();
    while (!background_mode() && !expired() && (opt.hold || !ok || wall() - ended < kEndHold) && win.pump_messages()) {
        win.present(screen);
        sleep_ms(50);
    }
}

void ShowcaseRun::finish_recording() {
    if (!recording) return;
    if (!recorder.finish()) throw std::runtime_error("Aufnahme: " + recorder.error());
    log_line(
        "Aufnahme: %s, %lld Bilder (%lld aus 640 Pixel breiten Räumen), %lld Takte, davon %lld Leerlauf "
        "herausgeschnitten, %lld Takte mit Sprache, Tempo %.2f, Musik %s",
        opt.record.c_str(), recorder.frames(), small_rooms, ticks, skipped, spoken, opt.tempo,
        opt.music ? "an" : "aus");
}

void ShowcaseRun::take_shot() {
    (recording ? video : screen).save_bmp(opt.shot);
    log_line("Bild gespeichert: %s (Schaufenster, Takt %lld)", opt.shot.c_str(), ticks);
    shot_done = true;
}

// Aufnahme: Breitbild in 1920x1080 mit dem Schritt des Fahrers oben rechts.
void ShowcaseRun::record(const std::vector<std::string>& lines) {
    in.ui.time = double(ticks) / kTicksPerSecond;
    small_rooms += view.draw_hd(video, in) == 640;
    const ui::Rect box = ui::draw_showcase_banner(banner, assets, lines);
    for (int y = 2 * box.y; y < 2 * box.bottom(); ++y)
        for (int x = 2 * box.x; x < 2 * box.right(); ++x)
            video.pixels()[size_t(y) * kVideoW + x] = banner.pixels()[size_t(y / 2) * 960 + x / 2];
    sound.resize(recorder.samples_due() * 2);
    device->mixer().render(sound.data(), sound.size() / 2);
    device->mixer().next_frame();
    if (!recorder.frame(video.pixels(), size_t(kVideoW) * kVideoH * 4, sound.data()))
        throw std::runtime_error("Aufnahme: " + recorder.error());
}

// Herausgeschnittener Leerlauf: der Ton läuft im Mischer weiter und wird verworfen. Bei Takten, die nur das Tempo
// auslässt, bleibt der Mischer stehen: er zählt in Videozeit, Tonhöhe und Länge bleiben (re-playbook 42).
void ShowcaseRun::drop_sound() {
    sound.resize(recorder.samples_due() * 2);
    device->mixer().render(sound.data(), sound.size() / 2);
}

void ShowcaseRun::show(const std::vector<std::string>& lines) {
    in.ui.time = double(ticks) / kTicksPerSecond;
    view.draw(screen, in, true);
    ui::draw_showcase_banner(screen, assets, lines);
    win.present(screen);
}

bool ShowcaseRun::idling() {
    const Actor* h = session.primary_actor();
    long long hp = 0;
    for (const auto& kv : session.actors()) hp += kv.second.hp;
    const bool still = h && session.input_system() == 1 && !session.dialog().active() &&
                       session.story().movie().empty() && h->position.x == stood.x && h->position.z == stood.z &&
                       hp == health;
    if (h) stood = h->position;
    health = hp;
    idle = still ? idle + 1 : 0;
    return idle > idle_after;
}

// Je Takt ein Bild; die Uhr bremst nur, Rückstand (Laden, Fenster gezogen) wird nicht nachgeholt.
void ShowcaseRun::on_tick(int total) {
    constexpr int kIdleFrame = 30;
    if (!win.pump_messages()) throw Closed();
    ++ticks;
    view.follow();
    // Im Hintergrund sieht niemand zu: gezeichnet wird nur das Bild, das aufgenommen wird.
    const bool shot = !shot_done && ticks == opt.shot_tick;
    const bool skip = idling();
    if (recording) {
        const DialogRunner& talk = session.dialog();
        const bool speech =
            talk.phase() == DialogPhase::Line && session.ticks() - talk.line_start() < int64_t(talk.speech_ticks());
        spoken += speech;
        if (skip)
            ++skipped, drop_sound();
        else if (speech || pacer.step())  // gesprochene Zeilen in 1x, sonst schneidet das Tempo die Sprache ab
            record({route.status(total).front()});  // im Video nur der Schritt
        if (shot) take_shot();
        if (ticks == opt.quit_tick || expired()) throw Closed();
        return;
    }
    if (shot || (!background_mode() && (!skip || ticks % kIdleFrame == 0))) {
        std::vector<std::string> lines = route.status(total);
        if (skip) lines.push_back("wartet, spult vor");
        show(lines);
    }
    if (shot) take_shot();
    if (ticks == opt.quit_tick || expired()) throw Closed();
    if (skip) {
        ++skipped;
        base_tick = ticks, base_time = wall();
        return;
    }
    const double ahead = double(ticks - base_tick) / (double(kTicksPerSecond) * opt.speed) - (wall() - base_time);
    if (ahead > 0)
        sleep_ms(uint32_t(ahead * 1000.0));
    else if (ahead < -0.25)
        base_tick = ticks, base_time = wall();
}

}  // namespace

bool showcase_requested() {
    for (int i = 1; i < process_argc(); ++i)
        if (std::string(process_argv()[i]) == "-showcase") return true;
    return false;
}

int run_showcase() {
    re::limit_memory("SILVER_TEST_MEM_MB");  // Speichergrenze wie bei Tests (re-playbook Abschnitt 31)
    Options opt = parse_options();
    log_open(join_path(executable_dir(), "silver.log"));
    const GameData data(opt.data);
    log_line("silver.exe Schaufenster, Daten: %s, Tempo %d", data.root().c_str(), opt.speed);
    // Der Durchspiel-Lauf zeigt das Spiel ohne Mods (die Takte sind die des Tests); das Log nennt, was sonst aktiv
    // wäre.
    const std::shared_ptr<const mods::ModSet> mod_set =
        mods::ModSet::load(mods::default_mods_dir(), mods::LoadMode::Normal);
    if (!mod_set->empty()) log_line("Mods: showcase runs without mods, active in mods/load_order.txt:");
    mod_set->log_summary();

    if (!opt.tile_given) opt.tile = fitting_tile();
    Window win("Silver (re-silver) Schaufenster", kOutW, kOutH, &opt.tile);
    win.set_presentation(false, true);  // das Bild füllt die Kachel, Seitenverhältnis bleibt
    std::unique_ptr<AudioDevice> device;
    const bool recording = !opt.record.empty();
    if (recording || (opt.sound && !opt.mute)) {
        device = std::make_unique<AudioDevice>(data, recording ? AudioTarget::Offline : AudioTarget::Device);
        apply_showcase_audio(*device, opt.music);
        device->mixer().set_once_per_frame(recording && opt.tempo > 1);
        if (recording) device->mixer().set_master_volume(0.5f);  // volle Lautstärke übersteuert den Mix
    }

    std::vector<std::string> routes;
    int total = 0;
    for (const std::string& section : playthrough_sections()) {
        routes.push_back(embedded_route(section));
        total += route_steps(routes.back());
    }

    GameView view(data, device.get());
    view.set_speed(opt.speed);
    view.set_running(true);
    view.session().set_seed(opt.seed);
    Playthrough route(data, view.session(), view.items());
    const SectionSpan span = section_span(opt, playthrough_sections());
    route.save_dir =
        span.partial ? opt.saves : "";  // Teilläufe: Stände als Dateien, ein späterer Lauf macht dort weiter
    if (span.partial) make_dirs(opt.saves);
    const ui::UiAssets assets(data);
    ShowcaseRun run(opt, win, device.get(), view, route, assets);
    const bool ok = run.play(routes, span, total);
    run.finish_recording();
    return ok ? 0 : 1;
}

}  // namespace silver

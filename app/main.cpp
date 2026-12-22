// silver.exe: Ansicht für die Meilensteine 1 bis 3 (Bilder, Räume mit Raumdaten, Figuren aus den Original-Daten).
//   silver.exe [-data <spielverzeichnis>] [-room gebiet/raum [-overlay] [-scroll x,y]
//              [-nav [-nav-path x,y] [-nav-exit n]] | -raw levels/menu.raw |
//              [-actor chars/david/david.chr[:anim[:x,z[:grad[:waffe[@knoten]]]]] ...] |
//              -sprite sprites/mouse.spr | -model chars/david/david.chr [-anim chars/anims/run.anm] [-model-yaw grad] |
//              -video intro/silver2.smk [-loop] [-no-room] [-video-dir ordner] [-video-start s]]
//              [-scale n] [-quit s] [-shot datei.bmp] [-shot-at s] [-script-trace gebiet/raum]
//              [-sound sound/hoot.wav] [-music VERDANTE]
// -script-trace schreibt die Skriptaufrufe eines Raums (Skript 0 und 50 Takte) nach silver.log (app/script_trace.h).
//   Spiel: -shell (Ablauf mit Menüs, Vorgabe) oder -game [gebiet/raum] (direkt), Schalter in app/game_shell.h
//   Zusehen beim Durchspiel-Lauf: -showcase (app/showcase.h)
//   Oberfläche (Meilenstein 5): -menu, -ui-demo, -dialog gebiet/raum[:ereignis], -font name, -map (app/ui_views.h)
// Ohne -data: Verzeichnis der Exe. Ohne Option einer Ansicht startet das Spiel (platform/start_mode.h).
// Tasten: bei -room blättert Bild auf/ab durch alle Räume, Pfeile scrollen, Tab schaltet die Überlagerung der
// Raumdaten weiter (app/room_overlay.h); bei -model drehen die Pfeiltasten das Modell. Esc beendet.
#include "platform/args.h"
#include "platform/clock.h"
#include "platform/os.h"
#ifdef _WIN32
#include "platform/quiet.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "audio_preview.h"
#include "core/file.h"
#include "core/log.h"
#include "game_shell.h"
#include "gamedata_view.h"
#include "gfx/surface.h"
#include "model_view.h"
#include "nav_view.h"
#include "platform/window.h"
#include "room_overlay.h"
#include "room_scene_view.h"
#include "script_trace.h"
#include "showcase.h"
#include "ui/own_text.h"
#include "ui_views.h"
#include "video_view.h"

using namespace silver;

namespace {

struct Options {
    std::string data;
    std::string room;
    std::string raw;
    std::string sprite;
    std::string model;
    std::string anim;
    double model_yaw = 0;
    int scale = 1;
    double quit_after = 0;
    std::string shot;
    double shot_at = 1;
    bool overlay = false;
    NavViewOptions nav;  // -nav, -nav-path x,y, -nav-exit n (app/nav_view.h)
    bool nav_on = false;
    int scroll_x = 0, scroll_y = 0;
    std::string script_trace;
    std::string sound;
    std::string music;
    std::string video;  // -video datei [-loop] [-no-room] [-video-dir ordner] (app/video_view.h)
    std::string video_dir;
    double video_start = 0;
    bool loop = false;
    bool no_room = false;
    std::vector<std::string> actors;  // -actor, mehrfach (app/room_scene_view.h)
};

Options parse_options() {
    Options o;
    int argc = process_argc();
    char** argv = process_argv();
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("Wert fehlt nach " + a);
            return argv[++i];
        };
        if (a == "-data")
            o.data = next();
        else if (a == "-room")
            o.room = next();
        else if (a == "-raw")
            o.raw = next();
        else if (a == "-sprite")
            o.sprite = next();
        else if (a == "-model")
            o.model = next();
        else if (a == "-anim")
            o.anim = next();
        else if (a == "-model-yaw")
            o.model_yaw = std::atof(next().c_str());
        else if (a == "-scale")
            o.scale = std::atoi(next().c_str());
        else if (a == "-quit")
            o.quit_after = std::atof(next().c_str());
        else if (a == "-shot")
            o.shot = next();
        else if (a == "-shot-at")
            o.shot_at = std::atof(next().c_str());
        else if (a == "-overlay")
            o.overlay = true;
        else if (a == "-sound")
            o.sound = next();
        else if (a == "-music")
            o.music = next();
        else if (a == "-video")
            o.video = next();
        else if (a == "-video-dir")
            o.video_dir = next();
        else if (a == "-video-start")
            o.video_start = std::atof(next().c_str());
        else if (a == "-loop")
            o.loop = true;
        else if (a == "-no-room")
            o.no_room = true;
        else if (a == "-actor")
            o.actors.push_back(next());
        else if (a == "-nav")
            o.nav_on = true;
        else if (a == "-nav-path")
            o.nav.click = std::sscanf(next().c_str(), "%d,%d", &o.nav.click_x, &o.nav.click_y) == 2;
        else if (a == "-nav-exit")
            o.nav.exit = std::atoi(next().c_str());
        else if (a == "-scroll")
            std::sscanf(next().c_str(), "%d,%d", &o.scroll_x, &o.scroll_y);
        else if (a == "-script-trace")
            o.script_trace = next();
        else if (a == "-background")
            continue;  // wirkt über SILVER_BACKGROUND (app/main.cpp)
        else
            throw std::runtime_error("unbekannte Option " + a);
    }
    if (o.data.empty()) o.data = exe_directory();
    if (o.scale < 1) o.scale = 1;
    return o;
}

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

// Alle Bilder eines Spriteblatts im Raster, mit der Oberflächenpalette fixed.pal.
void draw_sprites(Surface& s, const GameData& data, const std::string& rel) {
    std::vector<uint8_t> file = read_file(data.path(rel));
    Palette pal = parse_palette(view(read_file(data.fixed_palette())));
    SpriteSheet sheet = parse_sprite_sheet(view(file));
    s.clear(rgb(40, 40, 60));
    int x = 4, y = 4, row_h = 0;
    for (size_t i = 0; i < sheet.frames.size(); ++i) {
        SpriteImage img = decode_sprite(sheet, i);
        if (x + img.image.width > s.width()) {
            x = 4;
            y += row_h + 4;
            row_h = 0;
        }
        s.blit(img.image, pal, x, y, img.opaque.data());
        x += img.image.width + 4;
        if (img.image.height > row_h) row_h = img.image.height;
    }
    log_line("Sprites %s: %zu Bilder, Art %u", rel.c_str(), sheet.frames.size(), unsigned(sheet.format));
}

int run() {
    // Automatische Läufe (Bildbeleg, Zeitlimit, Eingabeskript) im Hintergrund: kein Vollbild, kein Fokus, Maus frei
    // (platform/window.h). Von Hand: -background oder SILVER_BACKGROUND=1.
    for (int i = 1; i < process_argc(); ++i) {
        const std::string a = process_argv()[i];
        if (a == "-shot" || a == "-quit" || a == "-quit-tick" || a == "-headless" || a == "-input" ||
            a == "-background" || a == "-showcase-record")
            set_process_env("SILVER_BACKGROUND", "1");
    }
#ifdef _WIN32
    quiet::no_error_dialogs();
#endif
    if (showcase_requested()) return run_showcase();  // -showcase (app/showcase.h)
    if (game_requested()) return run_game();          // Vorgabe ohne Ansicht (platform/start_mode.h)
    if (ui_view_requested()) return run_ui_view();    // -menu, -ui-demo, -dialog, -font, -map (app/ui_views.h)
    if (gamedata_view_requested()) return run_gamedata_view();  // -gamedata (app/gamedata_view.h)
    Options opt = parse_options();
    log_open(path_join(exe_directory(), "silver.log"));
    GameData data(opt.data);
    log_line("silver.exe, Daten: %s", data.root().c_str());
    if (!opt.script_trace.empty()) run_script_trace(data, opt.script_trace);
    if (opt.nav_on && !opt.room.empty()) {
        NavViewOptions n = opt.nav;
        n.room = opt.room, n.scroll_x = opt.scroll_x, n.scroll_y = opt.scroll_y, n.scale = opt.scale;
        n.quit_after = opt.quit_after, n.shot = opt.shot, n.shot_at = opt.shot_at;
        return run_nav_view(data, n);
    }

    Surface screen(640, 480);
    std::vector<std::string> rooms;
    size_t room_index = 0;
    std::unique_ptr<ModelView> model_view;
    std::unique_ptr<RoomSceneView> scene_view;
    RoomView room_view(data);
    std::unique_ptr<VideoView> video_view;
    if (!opt.video.empty()) {
        video_view.reset(new VideoView(data, opt.video, opt.loop, !opt.no_room, opt.video_dir));
        video_view->seek(opt.video_start);
        video_view->draw(screen);
    } else if (!opt.room.empty() && !opt.actors.empty()) {
        scene_view.reset(new RoomSceneView(data, opt.room, opt.actors, opt.scroll_x, opt.scroll_y));
    } else if (!opt.model.empty()) {
        model_view.reset(new ModelView(data, opt.model, opt.anim, float(opt.model_yaw)));
    } else if (!opt.room.empty()) {
        rooms = list_rooms(data);
        for (size_t i = 0; i < rooms.size(); ++i)
            if (rooms[i] == opt.room) room_index = i;
        room_view.load(opt.room);
        room_view.set_overlay(opt.overlay ? RoomView::kBoth : RoomView::kNone);
        room_view.set_scroll(opt.scroll_x, opt.scroll_y);
        room_view.draw(screen);
    } else if (!opt.sprite.empty()) {
        draw_sprites(screen, data, opt.sprite);
    } else {
        RawImage img = parse_raw(view(read_file(data.path(opt.raw.empty() ? "levels/menu.raw" : opt.raw))));
        screen.blit(img.image, img.palette, 0, 0);
    }

    Window win("Silver (re-silver)", 640 * opt.scale, 480 * opt.scale);
    AudioPreview audio(win.handle(), data, opt.sound, opt.music);
    if (video_view) video_view->start_audio(win.handle());
    const uint32_t start = tick_ms();
    bool shot_done = opt.shot.empty();
    bool page_held = false;
    while (win.pump_messages()) {
        const double t = (tick_ms() - start) / 1000.0;
        bool page = win.key_down(VK_NEXT) || win.key_down(VK_PRIOR);
        if (page && !page_held && !rooms.empty()) {
            room_index = (room_index + (win.key_down(VK_NEXT) ? 1 : rooms.size() - 1)) % rooms.size();
            try {
                room_view.load(rooms[room_index]);
                room_view.draw(screen);
            } catch (const std::exception& e) {
                log_line("Raum %s: %s", rooms[room_index].c_str(), e.what());
            }
        }
        page_held = page;
        if (video_view) {
            if (video_view->update(t)) video_view->draw(screen);
        } else if (scene_view) {
            scene_view->update(&win, t);
            scene_view->draw(screen);
        } else if (model_view) {
            model_view->update(&win, t);
            model_view->draw(screen);
        } else if (room_view.loaded() && room_view.update(win, screen.width(), screen.height())) {
            room_view.draw(screen);
        }
        win.present(screen);
        if (!shot_done && t >= opt.shot_at) {
            screen.save_bmp(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && t >= opt.quit_after) break;
        sleep_ms(15);
    }
    return 0;
}

}  // namespace

// Text der Fehlermeldung: in einer nicht deutschen Fassung ein englischer Satz vor der Meldung der Ausnahme.
static std::string error_box_text(const char* what) {
    std::string dir;
    for (int i = 1; i + 1 < process_argc(); ++i)
        if (std::string(process_argv()[i]) == "-data") dir = process_argv()[i + 1];
    try {
        const ui::Lang lang = ui::game_language(GameData(dir.empty() ? default_data_dir() : dir));
        if (lang == ui::Lang::German) return what;
        return ui::own_entry(ui::Own::ErrorBox).en + std::string(what);
    } catch (const std::exception&) {
        return what;  // schon die Sprache ist nicht lesbar
    }
}

static int run_app() {
    try {
        return run();
    } catch (const std::exception& e) {
        log_line("Fehler: %s", e.what());
        // Unbeaufsichtigt (Hintergrundmodus: -shot, -quit, -input, SILVER_BACKGROUND ..., oder -showcase): kein Dialog,
        // der den Lauf aufhält oder beim Arbeiten aufgeht.
        bool unattended = background_mode();
        for (int i = 1; i < process_argc(); ++i)
            unattended = unattended || std::string(process_argv()[i]) == "-showcase";
        if (!unattended) show_error_box("silver.exe", error_box_text(e.what()).c_str());
        return 1;
    }
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return run_app();
}
#else
int main(int argc, char** argv) {
    set_process_args(argc, argv);
    return run_app();
}
#endif

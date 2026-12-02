// silver.exe: Ansicht für Meilenstein 1 und 2 (Bilder und Raumhintergründe aus den Original-Daten).
//   silver.exe [-data <spielverzeichnis>] [-room gebiet/raum | -raw levels/menu.raw | -sprite sprites/mouse.spr |
//              -model chars/david/david.chr [-anim chars/david/stdstill.anm] [-model-yaw grad]]
//              [-scale n] [-quit s] [-shot datei.bmp] [-shot-at s]
// Ohne -data: Verzeichnis der Exe. Ohne Ansicht: Titelbild levels/menu.raw.
// Tasten: Bild auf/ab blättert durch alle Räume (bei -room), Pfeiltasten drehen das Modell (bei -model), Esc beendet.
#include <windows.h>

#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "model_view.h"
#include "platform/window.h"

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
};

Options parse_options() {
    Options o;
    int argc = __argc;
    char** argv = __argv;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("Wert fehlt nach " + a);
            return argv[++i];
        };
        if (a == "-data") o.data = next();
        else if (a == "-room") o.room = next();
        else if (a == "-raw") o.raw = next();
        else if (a == "-sprite") o.sprite = next();
        else if (a == "-model") o.model = next();
        else if (a == "-anim") o.anim = next();
        else if (a == "-model-yaw") o.model_yaw = std::atof(next().c_str());
        else if (a == "-scale") o.scale = std::atoi(next().c_str());
        else if (a == "-quit") o.quit_after = std::atof(next().c_str());
        else if (a == "-shot") o.shot = next();
        else if (a == "-shot-at") o.shot_at = std::atof(next().c_str());
        else throw std::runtime_error("unbekannte Option " + a);
    }
    if (o.data.empty()) o.data = exe_directory();
    if (o.scale < 1) o.scale = 1;
    return o;
}

ByteView view(const std::vector<uint8_t>& v) { return {v.data(), v.size()}; }

void draw_room(Surface& s, const GameData& data, const std::string& room) {
    std::vector<uint8_t> file = read_file(data.room_pak(room));
    RoomPak pak = parse_room_pak(view(file));
    s.clear(0);
    s.blit(pak.background.image, pak.background.palette, 0, 0);
    log_line("Raum %s: %dx%d", room.c_str(), pak.background.image.width, pak.background.image.height);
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
    Options opt = parse_options();
    log_open(path_join(exe_directory(), "silver.log"));
    GameData data(opt.data);
    log_line("silver.exe, Daten: %s", data.root().c_str());

    Surface screen(640, 480);
    std::vector<std::string> rooms;
    size_t room_index = 0;
    std::unique_ptr<ModelView> model_view;
    if (!opt.model.empty()) {
        model_view.reset(new ModelView(data, opt.model, opt.anim, float(opt.model_yaw)));
    } else if (!opt.room.empty()) {
        rooms = list_rooms(data);
        for (size_t i = 0; i < rooms.size(); ++i)
            if (rooms[i] == opt.room) room_index = i;
        draw_room(screen, data, opt.room);
    } else if (!opt.sprite.empty()) {
        draw_sprites(screen, data, opt.sprite);
    } else {
        RawImage img = parse_raw(view(read_file(data.path(opt.raw.empty() ? "levels/menu.raw" : opt.raw))));
        screen.blit(img.image, img.palette, 0, 0);
    }

    Window win("Silver (re-silver)", 640 * opt.scale, 480 * opt.scale);
    const DWORD start = GetTickCount();
    bool shot_done = opt.shot.empty();
    bool page_held = false;
    while (win.pump_messages()) {
        const double t = (GetTickCount() - start) / 1000.0;
        bool page = win.key_down(VK_NEXT) || win.key_down(VK_PRIOR);
        if (page && !page_held && !rooms.empty()) {
            room_index = (room_index + (win.key_down(VK_NEXT) ? 1 : rooms.size() - 1)) % rooms.size();
            try {
                draw_room(screen, data, rooms[room_index]);
            } catch (const std::exception& e) {
                log_line("Raum %s: %s", rooms[room_index].c_str(), e.what());
            }
        }
        page_held = page;
        if (model_view) {
            model_view->update(&win, t);
            model_view->draw(screen);
        }
        win.present(screen);
        if (!shot_done && t >= opt.shot_at) {
            screen.save_bmp(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && t >= opt.quit_after) break;
        Sleep(15);
    }
    return 0;
}

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    try {
        return run();
    } catch (const std::exception& e) {
        log_line("Fehler: %s", e.what());
        // Mit -quit läuft die Exe unbeaufsichtigt (Bildbelege, XP-Testrechner): kein Dialog, der den Lauf aufhält.
        bool unattended = false;
        for (int i = 1; i < __argc; ++i) unattended = unattended || std::string(__argv[i]) == "-quit";
        if (!unattended) MessageBoxA(nullptr, e.what(), "silver.exe", MB_ICONERROR);
        return 1;
    }
}

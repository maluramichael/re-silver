#include "room_scene_view.h"

#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "platform/window.h"
#include "scene/room_scene.h"

namespace silver {

namespace {
// Bilder je Sekunde wie in app/model_view.cpp (belegt).
constexpr double kAnimFps = 30.0;

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out(1);
    for (char c : s) {
        if (c == sep)
            out.emplace_back();
        else
            out.back() += c;
    }
    return out;
}

std::string folder_of(const std::string& rel) {
    size_t p = rel.find_last_of("/\\");
    return p == std::string::npos ? std::string() : rel.substr(0, p + 1);
}
}  // namespace

struct ModelFile {
    std::vector<uint8_t> bytes;
    Model model;
};

struct ActorSlot {
    std::string chr;
    const Model* model = nullptr;
    bool has_anim = false;
    Animation anim;
    SceneActor actor;
};

struct RoomSceneView::State {
    std::vector<uint8_t> pak_file;
    RoomPak pak;
    RoomData data;
    std::unique_ptr<RoomScene> scene;
    std::map<std::string, std::unique_ptr<ModelFile>> models;
    std::vector<ActorSlot> slots;
    int scroll_x = 0, scroll_y = 0;
    SceneOptions options;
    bool tab_held = false;
    double frame_t = 0;
    bool logged = false;

    const Model* load_model(const GameData& gd, const std::string& rel) {
        auto it = models.find(rel);
        if (it != models.end()) return &it->second->model;
        std::unique_ptr<ModelFile> m(new ModelFile);
        m->bytes = read_file(gd.path(rel));
        m->model = parse_model({m->bytes.data(), m->bytes.size()});
        const Model* p = &m->model;
        models[rel] = std::move(m);
        return p;
    }

    void clamp_scroll(int view_w, int view_h) {
        scroll_x = std::max(0, std::min(scroll_x, scene->width() - view_w));
        scroll_y = std::max(0, std::min(scroll_y, scene->height() - view_h));
    }
};

RoomSceneView::RoomSceneView(const GameData& gd, const std::string& room, const std::vector<std::string>& actors,
                             int scroll_x, int scroll_y)
    : st_(new State) {
    State& st = *st_;
    st.pak_file = read_file(gd.room_pak(room));
    st.pak = parse_room_pak({st.pak_file.data(), st.pak_file.size()});
    st.data = parse_room_data(st.pak);
    st.scene.reset(new RoomScene(st.pak, st.data));

    std::vector<uint8_t> shadow_file = read_file(gd.path("sprites/shadow.spr"));
    SpriteSheet sheet = parse_sprite_sheet({shadow_file.data(), shadow_file.size()});
    st.scene->set_shadow(make_shadow_blob(decode_sprite(sheet, 0).image, 0));

    Vec3 center;
    const bool has_floor = st.scene->default_position(center);
    for (const std::string& spec : actors) {
        const std::vector<std::string> f = split(spec, ':');
        ActorSlot slot;
        slot.chr = f[0];
        slot.model = st.load_model(gd, f[0]);
        if (f.size() > 1 && !f[1].empty()) {
            std::string anim = f[1];
            if (anim.find('/') == std::string::npos) {
                const std::string own = folder_of(f[0]) + anim;
                if (file_exists(gd.path(own)))
                    anim = own;
                else
                    anim.insert(0, "chars/anims/");
            }
            std::vector<uint8_t> bytes = read_file(gd.path(anim));
            slot.anim = parse_animation({bytes.data(), bytes.size()});
            slot.has_anim = true;
        }
        Vec3 pos = center;
        if (f.size() > 2 && !f[2].empty()) {
            if (std::sscanf(f[2].c_str(), "%f,%f", &pos.x, &pos.z) != 2)
                throw std::runtime_error("-actor: Lage als x,z erwartet: " + spec);
        } else if (!has_floor) {
            pos = {0, 0, 0};
        }
        float y = pos.y;
        if (floor_height_at(st.data.geometry, pos.x, pos.z, center.y, y))
            pos.y = y;
        else
            log_line("Figur %s: keine Bodenfläche unter %.0f,%.0f, Höhe %.0f", f[0].c_str(), pos.x, pos.z, pos.y);
        slot.actor.model = slot.model;
        slot.actor.position = pos;
        if (f.size() > 3 && !f[3].empty()) slot.actor.yaw_deg = float(std::atof(f[3].c_str()));
        if (f.size() > 4 && !f[4].empty()) {
            const std::vector<std::string> w = split(f[4], '@');
            SceneAttachment at;
            at.model = st.load_model(gd, w[0]);
            at.node = w.size() > 1 ? std::atoi(w[1].c_str()) : 39;
            slot.actor.attachments.push_back(at);
        }
        st.slots.push_back(std::move(slot));
    }
    // Zeiger auf Modelle bleiben gültig: die Karte hält unique_ptr.
    for (ActorSlot& s : st.slots) {
        s.actor.model = s.model;
        s.actor.pose = model_rest_pose(*s.model);
    }

    st.scroll_x = scroll_x;
    st.scroll_y = scroll_y;
    if (scroll_x == 0 && scroll_y == 0 && !st.slots.empty()) {
        float px = 0, py = 0, d = 0;
        if (st.scene->project(st.slots[0].actor.position, px, py, d)) {
            st.scroll_x = int(px) - 320;
            st.scroll_y = int(py) - 300;
        }
    }
    st.clamp_scroll(640, 480);

    log_line("Raumszene %s: %dx%d, Brennweite %.1f Pixel, Standplatz ohne Angabe %.0f %.0f %.0f", room.c_str(),
             st.scene->width(), st.scene->height(), st.scene->projection().focal_px, center.x, center.y, center.z);
    for (const ActorSlot& s : st.slots) {
        Vec3 lo, hi;
        model_bounds(*s.model, s.actor.pose, lo, hi);
        const Vec3 p = s.actor.position;
        float fx = 0, fy = 0, fd = 0, hx = 0, hy = 0, hd = 0;
        st.scene->project(p, fx, fy, fd);
        st.scene->project(p + Vec3{0, hi.y, 0}, hx, hy, hd);
        log_line(
            "Figur %s bei %.0f %.0f %.0f, Blick %.0f Grad: Höhe %.0f Einheiten = %.0f Pixel, Fuß bei Pixel %.0f,%.0f, "
            "Kameratiefe %.0f",
            s.chr.c_str(), p.x, p.y, p.z, s.actor.yaw_deg, hi.y - lo.y, fy - hy, fx, fy, fd);
    }
}

RoomSceneView::~RoomSceneView() = default;

void RoomSceneView::update(const Window* win, double t) {
    State& st = *st_;
    if (win) {
        const int step = 8;
        if (win->key_down(VK_LEFT)) st.scroll_x -= step;
        if (win->key_down(VK_RIGHT)) st.scroll_x += step;
        if (win->key_down(VK_UP)) st.scroll_y -= step;
        if (win->key_down(VK_DOWN)) st.scroll_y += step;
        const bool tab = win->key_down(VK_TAB);
        if (tab && !st.tab_held) st.options.occlusion = !st.options.occlusion;
        st.tab_held = tab;
    }
    st.clamp_scroll(640, 480);
    for (ActorSlot& s : st.slots) {
        if (!s.has_anim) continue;
        const float frame = float(std::fmod(t * kAnimFps, double(s.anim.last_frame) + 1.0));
        std::vector<AnimSample> samples = sample_animation(s.anim, s.model->nodes.size(), frame);
        // Knoten 0 trägt die Fortbewegung (walk.anm); in der Ansicht bleibt die Figur am Platz.
        if (!samples.empty())
            samples[0].pos[0] = samples[0].pos[2] = samples[0].pos_first[0] = samples[0].pos_first[2] = 0;
        s.actor.pose = model_anim_pose(*s.model, samples);
    }
}

void RoomSceneView::draw(Surface& s) {
    State& st = *st_;
    std::vector<SceneActor> actors;
    actors.reserve(st.slots.size());
    for (const ActorSlot& slot : st.slots) actors.push_back(slot.actor);
    const SceneStats stats = st.scene->draw(s, st.scroll_x, st.scroll_y, actors, st.options);
    if (!st.logged) {
        log_line("Szene: %zu Flächen, %zu Figurenpixel, davon %zu verdeckt, %zu Schattenpixel", stats.polygons,
                 stats.figure_pixels, stats.hidden_pixels, stats.shadow_pixels);
        st.logged = true;
    }
}

}  // namespace silver

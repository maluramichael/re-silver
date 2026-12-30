#include "model_view.h"

#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/model.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/model_draw.h"
#include "gfx/rasterizer.h"
#include "gfx/surface.h"
#include "platform/window.h"

namespace silver {

namespace {
// Bilder je Sekunde der Animationen: 30, belegt an der Original-Exe (docs/module-spiel.md, Abschnitt Taktrate).
constexpr double kAnimFps = 30.0;
}  // namespace

struct ModelView::State {
    std::vector<uint8_t> model_file;
    Model model;
    bool has_anim = false;
    Animation anim;
    uint32_t palette[256] = {};
    Vec3 center;
    float size = 1;
    float yaw = 0;
    float pitch = 0.15f;
    double last_t = 0;
    double frame = 0;
    bool logged = false;

    Pose pose(float at) const {
        if (!has_anim) return model_rest_pose(model);
        std::vector<AnimSample> samples = sample_animation(anim, model.nodes.size(), at);
        // Knoten 0 trägt die Fortbewegung (walk.anm: z steigt um 228). Für die Ansicht bleibt die Figur am Platz.
        if (!samples.empty())
            samples[0].pos[0] = samples[0].pos[2] = samples[0].pos_first[0] = samples[0].pos_first[2] = 0;
        return model_anim_pose(model, samples);
    }
};

ModelView::ModelView(const GameData& data, const std::string& model_rel, const std::string& anim_rel, float yaw_deg)
    : st_(new State) {
    st_->yaw = yaw_deg * 3.14159265f / 180.0f;
    st_->model_file = read_file(data.path(model_rel));
    st_->model = parse_model({st_->model_file.data(), st_->model_file.size()});
    // Figuren nutzen die Indizes 1 bis 119, und die sind in allen 308 Raumpaletten gleich fixed.pal (belegt).
    std::vector<uint8_t> pal_file = read_file(data.fixed_palette());
    Palette pal = parse_palette({pal_file.data(), pal_file.size()});
    for (int i = 0; i < 256; ++i) st_->palette[i] = pal.color(uint8_t(i));
    if (!anim_rel.empty()) {
        std::vector<uint8_t> f = read_file(data.path(anim_rel));
        st_->anim = parse_animation({f.data(), f.size()});
        st_->has_anim = true;
        log_line("Animation %s: letzte Bildnummer %u, Schleife %u, Spuren %zu/%zu/%zu", anim_rel.c_str(),
                 st_->anim.last_frame, st_->anim.loop, st_->anim.positions.size(), st_->anim.rotations.size(),
                 st_->anim.scales.size());
    }
    Vec3 lo, hi;
    model_bounds(st_->model, st_->pose(0), lo, hi);
    st_->center = (lo + hi) * 0.5f;
    st_->size = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 1.0f});
    log_line("Modell %s: %zu Netze, %zu Knoten, Textur %dx%d, Hülle %.0f..%.0f x %.0f..%.0f x %.0f..%.0f",
             model_rel.c_str(), st_->model.meshes.size(), st_->model.nodes.size(), st_->model.texture.width,
             st_->model.texture.height, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z);
}

ModelView::~ModelView() = default;

void ModelView::update(const Window* win, double t) {
    const float dt = float(t - st_->last_t);
    st_->last_t = t;
    if (win) {
        if (win->key_down(VK_LEFT)) st_->yaw -= 1.5f * dt;
        if (win->key_down(VK_RIGHT)) st_->yaw += 1.5f * dt;
        if (win->key_down(VK_UP)) st_->pitch += 1.0f * dt;
        if (win->key_down(VK_DOWN)) st_->pitch -= 1.0f * dt;
    }
    if (st_->has_anim) st_->frame = std::fmod(t * kAnimFps, double(st_->anim.last_frame) + 1.0);
}

void ModelView::draw(Surface& s) {
    State& st = *st_;
    s.clear(rgb(40, 40, 60));
    Rasterizer r(s);
    const float focal = s.height() / (2.0f * std::tan(0.35f));  // senkrechter Bildwinkel 40 Grad
    r.set_projection(focal, s.width() * 0.5f, s.height() * 0.5f, 1.0f);

    const Pose pose = st.pose(float(st.frame));

    // Kamera auf der +z-Seite der Figur, Blick nach -z (die Figur schaut nach +z: walk.anm bewegt Knoten 0
    // nach +z). Kameraraum: x rechts, y oben, z = Abstand.
    const float dist = focal * st.size / (0.8f * s.height()) + st.size * 0.5f;
    // Eine halbe Drehung, keine Spiegelung: von vorn liegt die Schwerthand (+x) im Bild links wie im Raum.
    const Mat4 to_camera = Mat4::translation({0, 0, dist}) * Mat4::scale({-1, 1, -1}) * Mat4::rotation_x(st.pitch) *
                           Mat4::rotation_y(st.yaw) * Mat4::translation(st.center * -1.0f);
    ModelDrawStats stats = draw_model(r, st.model, pose, to_camera, st.palette);
    if (!st.logged) {
        log_line("Gezeichnet: %zu Flächen (%zu Textur, %zu Farbleiter, %zu einfarbig), %zu Bildpunkte", stats.polygons,
                 stats.textured, stats.ramp, stats.flat, r.pixels_written());
        st.logged = true;
    }
}

}  // namespace silver

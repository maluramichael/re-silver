#include "magic_view.h"

#include <algorithm>
#include <cmath>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "gamedata/game_database.h"
#include "gfx/surface.h"
#include "scene/effects_particles.h"

namespace silver {

using namespace silver::game;

namespace {
constexpr int64_t kAnimTicksPerLogicTick = 3;  // wie engine/game/magic.cpp
constexpr float kPi = 3.14159265f;
}  // namespace

MagicView::MagicView(const GameData& data) : data_(data), sprites_(data) {}
MagicView::~MagicView() = default;

bool MagicView::hidden(const GameSession& g, const Actor& a) const {
    return g.magic().fade_level(a.handle) >= 4;
}

const Model* MagicView::model(const std::string& rel) {
    auto it = models_.find(rel);
    if (it != models_.end()) return it->second ? &it->second->model : nullptr;
    std::unique_ptr<ModelFile> m;
    try {
        m.reset(new ModelFile);
        m->bytes = read_file(data_.path(rel));
        m->model = parse_model({m->bytes.data(), m->bytes.size()});
    } catch (const std::exception& e) {
        log_line("Geschossmodell %s: %s", rel.c_str(), e.what());
        m.reset();
    }
    const Model* p = m ? &m->model : nullptr;
    models_[rel] = std::move(m);
    return p;
}

void MagicView::add_models(const GameSession& g, std::vector<SceneActor>& list) {
    for (const Projectile& p : g.magic().projectiles()) {
        if (p.model.empty() || p.beam) continue;
        const Model* m = model(p.model);
        if (!m) continue;
        SceneActor a;
        a.model = m;
        a.pose = model_rest_pose(*m);
        a.position = p.pos;
        const Vec3 d = p.dest - p.pos;
        a.yaw_deg = std::atan2(d.x, d.z) * 180.0f / kPi;
        a.shadow = false;
        list.push_back(std::move(a));
    }
    // Wurfwaffen fliegen mit dem Modell des Gegenstands.
    const CombatSystem* c = g.combat();
    const GameDatabase* db = c ? c->database() : nullptr;
    if (!db) return;
    for (const Shot& s : c->shots()) {
        const ItemInfo* w = db->item(s.item);
        if (!w || w->kind != ItemKind::Thrown || w->model.empty()) continue;
        const Model* m = model(w->model);
        if (!m) continue;
        SceneActor a;
        a.model = m;
        a.pose = model_rest_pose(*m);
        a.position = s.pos;
        a.yaw_deg = std::atan2(s.vel.x, s.vel.z) * 180.0f / kPi;
        a.shadow = false;
        list.push_back(std::move(a));
    }
}

EffectStats MagicView::draw(Surface& s, const RoomScene& scene, const GameSession& g) {
    const MagicSystem& m = g.magic();
    apply_room_light(s, scene, m.light_factor());
    std::vector<EffectSprite> sprites;
    std::vector<EffectLine> lines;
    const int64_t now = m.now();
    auto sprite = [&](const SpriteLook& l, const Vec3& pos, int64_t age) {
        const EffectSheet* sh = sprites_.sheet(l.sheet);
        if (!sh) return;
        EffectSprite e;
        e.sheet = sh;
        if (l.anim >= 0) {
            if (size_t(l.anim) >= sh->sheet.anims.size()) return;
            e.frame = sprite_anim_frame(sh->sheet.anims[size_t(l.anim)], sh->sheet.frames.size(),
                                        age * kAnimTicksPerLogicTick);
        } else {
            e.frame = l.first + int(age % std::max(1, l.count));
        }
        e.pos = pos;
        e.scale = l.scale;
        e.blend = l.blend;
        e.alpha_map = l.alpha_map;
        sprites.push_back(e);
    };
    for (const Effect& e : m.effects()) {
        const int64_t age = now - e.start;
        if (e.kind == Effect::Kind::Sprite) {
            sprite(e.look, e.pos, age);
        } else if (e.kind == Effect::Kind::Emitter) {
            ParticleEmitter em = e.emitter;
            em.age = age;
            build_particles(em, sprites_, &scene.data().geometry, sprites, lines);
        }
    }
    for (const Projectile& p : m.projectiles()) {
        const int64_t age = now - p.start;
        if (p.beam) {
            const Actor* c = g.actor(p.caster);
            if (!c) continue;
            const Vec3 a = c->position + Vec3{0, kCastHeight, 0};
            // Zickzack in drei Stücken, jeden Takt anders (eigene Darstellung des Blitzstrahls).
            Vec3 prev = a;
            for (int k = 1; k <= 4; ++k) {
                const float t = float(k) / 4.0f;
                Vec3 q = a + (p.dest - a) * t;
                if (k < 4)
                    q = q +
                        Vec3{float(((age * 7 + k * 13) % 9) - 4) * 8.0f, float(((age * 5 + k * 11) % 7) - 3) * 8.0f, 0};
                EffectLine l;
                l.a = prev, l.b = q;
                l.r = 150, l.g = 180, l.bl = 255;
                lines.push_back(l);
                l.a = prev + Vec3{0, 3, 0}, l.b = q + Vec3{0, 3, 0};
                l.r = 90, l.g = 90, l.bl = 160;
                lines.push_back(l);
                prev = q;
            }
            sprite(p.look, p.dest, age);
            continue;
        }
        if (!p.model.empty() && model(p.model)) continue;  // als Modell in der Szene
        sprite(p.look, p.pos, age);
    }
    // Pfeile und Schleudersteine als kurzer Strich in Flugrichtung (eigene Darstellung).
    if (const CombatSystem* c = g.combat()) {
        const GameDatabase* db = c->database();
        for (const Shot& sh : c->shots()) {
            const ItemInfo* w = db ? db->item(sh.item) : nullptr;
            const ShotKind* k = w && w->kind != ItemKind::Thrown ? shot_kind(w->icon_value) : nullptr;
            if (!k) continue;
            if (k->orb >= 0) {
                sprite(MagicSystem::missile_look(k->orb), sh.pos, g.ticks() - sh.start);
                continue;
            }
            const float len = std::sqrt(sh.vel.x * sh.vel.x + sh.vel.y * sh.vel.y + sh.vel.z * sh.vel.z);
            if (len < 1e-3f) continue;
            EffectLine l;
            l.a = sh.pos - sh.vel * (k->length * 0.5f / len);
            l.b = sh.pos + sh.vel * (k->length * 0.5f / len);
            l.r = 170, l.g = 140, l.bl = 100;
            lines.push_back(l);
        }
    }
    return draw_effects(s, scene, g.scroll_x(), g.scroll_y(), sprites, lines, &sprites_.alpha_maps(),
                        sprites_.palette());
}

}  // namespace silver

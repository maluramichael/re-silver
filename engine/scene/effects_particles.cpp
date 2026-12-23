#include "scene/effects_particles.h"

#include <algorithm>
#include <cmath>

#include "assets/room_data.h"
#include "scene/room_scene.h"

namespace silver {

namespace {

constexpr float kPi = 3.14159265f;

// Zufall ohne Zustand: Wert in [0, 1) aus Saat und drei Zahlen (Mischfunktion nach Art von splitmix).
float rnd(uint32_t seed, uint32_t a, uint32_t b, uint32_t c) {
    uint64_t x =
        (uint64_t(seed) << 32) ^ (uint64_t(a) * 0x9e3779b97f4a7c15ull) ^ (uint64_t(b) << 20) ^ (uint64_t(c) << 8);
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ull;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebull;
    x ^= x >> 31;
    return float(x >> 40) / float(1ull << 24);
}

struct Look {
    const char* sheet;
    int first, count;  // Bilder first .. first + count - 1
    EffectBlend blend;
    float scale;
};

// Bilder je Kugel (Feuer, Eis, Leben, Blitz, Erde, Säure, Zeit, Licht), am Bild gewählt (Bildnummern in
// docs/module-magie.md): equipfx 0-7 Flamme, direct 40-47 Eissplitter, twinkle 8-15 grünes Leuchten, direct 79-86
// Blitz, direct 0-7 Felsbrocken, equipfx 60-63 grüner Spritzer, direct 111-118 blaue Kugel, twinkle 0-7 weißes
// Leuchten.
const Look kOrbLooks[8] = {
    {"equipfx", 0, 8, EffectBlend::Add, 6.2f},  {"direct", 40, 8, EffectBlend::Mask, 4.0f},
    {"twinkle", 8, 8, EffectBlend::Add, 7.5f},  {"direct", 79, 8, EffectBlend::Add, 5.0f},
    {"direct", 0, 8, EffectBlend::Mask, 4.5f},  {"equipfx", 60, 4, EffectBlend::Add, 6.2f},
    {"direct", 111, 8, EffectBlend::Add, 6.2f}, {"twinkle", 0, 8, EffectBlend::Add, 8.8f},
};

struct Ctx {
    const ParticleEmitter& e;
    EffectSprites& sheets;
    const RoomGeometry* geo;
    std::vector<EffectSprite>& out;
    std::vector<EffectLine>& lines;

    void sprite(const Look& l, int frame_in_look, const Vec3& p, float scale_mul = 1.0f, float inten = 1.0f) {
        const EffectSheet* s = sheets.sheet(l.sheet);
        if (!s) return;
        EffectSprite sp;
        sp.sheet = s;
        sp.frame = l.first + ((frame_in_look % l.count) + l.count) % l.count;
        sp.pos = p;
        sp.scale = l.scale * scale_mul;
        sp.blend = l.blend;
        sp.intensity = inten;
        out.push_back(sp);
    }
    float floor_below(float x, float z, float y) const {
        float fy;
        if (geo && floor_height_at(*geo, x, z, y - 1200.0f, fy) && fy < y) return fy;
        return y - 1400.0f;
    }
};

// Ruft fn(i, tau, gen) für jedes lebende Teilchen: tau = Takte seit seiner Geburt (0 bis life), gen = wievieltes
// Leben dieser Nummer. prewarm: Teilchen gibt es schon beim Start (Regen), sonst entstehen sie ab Takt 0.
template <typename F>
void each(const ParticleEmitter& e, int count, float life, bool prewarm, F fn) {
    if (life < 1) life = 1;
    for (int i = 0; i < count; ++i) {
        const float off = rnd(e.seed, uint32_t(i), 0, 0) * life;
        const float t = float(e.age) + off;
        const float gen = std::floor(t / life);
        const float tau = t - gen * life;
        const float birth = float(e.age) - tau;
        if (!prewarm && birth < 0) continue;
        if (e.duration >= 0 && birth > float(e.duration)) continue;
        fn(i, tau, uint32_t(int64_t(gen) + 1000));
    }
}

void rain(Ctx& c, bool snow) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 a = e.points[0], b = e.points.size() > 1 ? e.points[1] : e.points[0] + Vec3{600, 0, 600};
    const float x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x), z0 = std::min(a.z, b.z), z1 = std::max(a.z, b.z);
    const float top = std::max(a.y, b.y);
    const int count = snow ? 140 : 180 + 30 * std::max(0, std::min(6, e.param));
    const float speed = snow ? 7.0f : 70.0f;  // Einheiten je Takt
    each(e, count, 40.0f, true, [&](int i, float tau, uint32_t gen) {
        const float x = x0 + (x1 - x0) * rnd(e.seed, uint32_t(i), gen, 1);
        const float z = z0 + (z1 - z0) * rnd(e.seed, uint32_t(i), gen, 2);
        const float floor_y = c.floor_below(x, z, top);
        const float fall = top - floor_y;
        const float life = std::max(1.0f, fall / speed);
        // Jede Nummer fällt in ihrem eigenen Takt: Lage im Fall aus tau, gestreckt auf die Fallzeit.
        const float k = std::fmod(tau + 40.0f * rnd(e.seed, uint32_t(i), gen, 3), life) / life;
        const float y = top - fall * k;
        if (snow) {
            const float drift = 40.0f * std::sin(float(e.age) * 0.08f + float(i));
            EffectLine l;
            l.a = {x + drift, y, z};
            l.b = {x + drift, y - 4, z};
            l.r = l.g = l.bl = 200;
            l.intensity = 0.8f;
            c.lines.push_back(l);
        } else {
            EffectLine l;
            l.a = {x, y, z};
            l.b = {x - 6, y - 70, z};
            l.r = 70, l.g = 80, l.bl = 100;
            l.intensity = 0.7f;
            c.lines.push_back(l);
        }
    });
}

void drip(Ctx& c) {
    const ParticleEmitter& e = c.e;
    const int per = std::max(1, std::min(4, e.param / 3));
    const float life = 36.0f;
    for (size_t s = 0; s < e.points.size(); ++s) {
        const Vec3 src = e.points[s];
        const float floor_y = c.floor_below(src.x, src.z, src.y);
        const float fall = src.y - floor_y;
        ParticleEmitter sub = e;
        sub.seed = e.seed * 31u + uint32_t(s);
        each(sub, per, life, true, [&](int, float tau, uint32_t) {
            // Fallen mit Schwerkraft: in life Takten ganz hinab (eigene Wahl).
            const float k = (tau / life) * (tau / life);
            const float y = src.y - fall * k;
            EffectLine l;
            l.a = {src.x, y, src.z};
            l.b = {src.x, y - 25, src.z};
            l.r = 110, l.g = 130, l.bl = 150;
            c.lines.push_back(l);
        });
    }
}

void steam_jet(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 o = e.points[0];
    float len = std::sqrt(e.dir.x * e.dir.x + e.dir.y * e.dir.y + e.dir.z * e.dir.z);
    const Vec3 d = len > 0.01f ? e.dir * (1.0f / len) : Vec3{0, 1, 0};
    const Look smoke{"xplode", 29, 30, EffectBlend::Add, 7.5f};
    each(e, 14, 24.0f, false, [&](int i, float tau, uint32_t gen) {
        const float k = tau / 24.0f;
        const Vec3 side{rnd(e.seed, uint32_t(i), gen, 1) - 0.5f, rnd(e.seed, uint32_t(i), gen, 2) - 0.5f,
                        rnd(e.seed, uint32_t(i), gen, 3) - 0.5f};
        const Vec3 p = o + d * (tau * 18.0f) + side * (60.0f * k);
        c.sprite(smoke, int(k * 29.0f), p, 0.5f + k, 0.45f * (1.0f - k));
    });
}

// Smoke around a hero who changes his shape (exe 0x4a4ee0 "pantosmoke"): for 120 ticks one puff every second tick on a
// disc of radius 140, 70 ticks long, up 4 a tick and 2 to the side, the direction turning by 10 degrees a tick, size
// from 160 down to 40. The picture is our own choice.
void shape_smoke(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const float life = 70.0f, turn = kPi / 18.0f;
    const Look smoke{"xplode", 29, 30, EffectBlend::Add, 7.5f};
    each(e, 35, life, false, [&](int i, float tau, uint32_t gen) {
        const auto r = [&](uint32_t k) { return rnd(e.seed, uint32_t(i), gen, k); };
        const float place = 2 * kPi * r(1), away = 140.0f * std::sqrt(r(2));
        const float side = 2.0f / turn, a0 = 2 * kPi * r(3), a1 = a0 + turn * tau;
        const Vec3 p = e.points[0] + Vec3{std::cos(place) * away + side * (std::sin(a1) - std::sin(a0)),
                                          (3.0f + 2.0f * r(4)) * tau,
                                          std::sin(place) * away + side * (std::cos(a0) - std::cos(a1))};
        const float k = tau / life;
        c.sprite(smoke, int(k * 29.0f), p, 1.6f - 1.2f * k, 0.13f * (1.0f - k));
    });
}

void fire(Ctx& c, float size, int count) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 o = e.points[0];
    const Look flame{"xplode", 64, 5, EffectBlend::Add, 7.5f};
    const Look glow{"twinkle", 24, 8, EffectBlend::Add, 15.0f};
    c.sprite(glow, int(e.age / 3), o + Vec3{0, 40 * size, 0}, size, 0.5f);
    each(e, count, 16.0f, false, [&](int i, float tau, uint32_t gen) {
        const float k = tau / 16.0f;
        const Vec3 p = o + Vec3{(rnd(e.seed, uint32_t(i), gen, 1) - 0.5f) * 70.0f * size, tau * 7.0f * size,
                                (rnd(e.seed, uint32_t(i), gen, 2) - 0.5f) * 70.0f * size};
        c.sprite(flame, int(k * 5.0f), p, size * (1.2f - 0.6f * k), 1.0f - 0.5f * k);
    });
}

void sparks(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 o = e.points[0];
    const Look spark{"xplode", 8, 5, EffectBlend::Add, 5.0f};
    each(e, 16, 20.0f, false, [&](int i, float tau, uint32_t gen) {
        const float ang = 2 * kPi * rnd(e.seed, uint32_t(i), gen, 1);
        const float v = 8.0f + 10.0f * rnd(e.seed, uint32_t(i), gen, 2);
        const float up = 10.0f + 12.0f * rnd(e.seed, uint32_t(i), gen, 3);
        const Vec3 p = o + Vec3{std::cos(ang) * v * tau, up * tau - 0.9f * tau * tau, std::sin(ang) * v * tau};
        c.sprite(spark, int(tau / 4), p, 1.0f, 1.0f - tau / 20.0f);
    });
}

// Blitz von points[0] nach points[1] (Exe 0x4d4860 "Lightning"): ein Stück je 100 Einheiten, 8 bis 25 Stück wie
// dort (Länge / 1500 * 15), mit Licht am Ziel. Zacken und Farben sind eigene Wahl.
void bolt(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.size() < 2 || (e.duration >= 0 && e.age >= e.duration)) return;
    const Vec3 a = e.points[0], d = e.points[1] - a;
    const int n = std::min(25, std::max(8, int(std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) / 100.0f)));
    Vec3 prev = a;
    for (int k = 1; k <= n; ++k) {
        Vec3 q = a + d * (float(k) / float(n));
        if (k < n)  // in allen drei Achsen: je nach Raumkamera zeigt eine davon in die Tiefe
            q = q + Vec3{(rnd(e.seed, uint32_t(k), uint32_t(e.age), 1) - 0.5f) * 90.0f,
                         (rnd(e.seed, uint32_t(k), uint32_t(e.age), 2) - 0.5f) * 90.0f,
                         (rnd(e.seed, uint32_t(k), uint32_t(e.age), 3) - 0.5f) * 90.0f};
        c.lines.push_back({prev, q, 150, 180, 255, 1.0f});
        c.lines.push_back({prev + Vec3{0, 4, 0}, q + Vec3{0, 4, 0}, 90, 90, 160, 1.0f});
        prev = q;
    }
    c.sprite({"xplode", 13, 2, EffectBlend::Add, 6.0f}, int(e.age), e.points[1]);
}

void rockfall(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 o = e.points[0];
    const Look rock{"direct", 0, 8, EffectBlend::Mask, 4.5f};
    each(e, 8, 26.0f, false, [&](int i, float tau, uint32_t gen) {
        const Vec3 p = o + Vec3{(rnd(e.seed, uint32_t(i), gen, 1) - 0.5f) * 300.0f, 900.0f - 1.4f * tau * tau,
                                (rnd(e.seed, uint32_t(i), gen, 2) - 0.5f) * 300.0f};
        if (p.y < o.y) return;
        c.sprite(rock, int(tau / 2) + i, p);
    });
}

void glow_column(Ctx& c, const Look& l, int count, float radius, float rise, float life) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 o = e.points[0];
    each(e, count, life, false, [&](int i, float tau, uint32_t gen) {
        const float ang = 2 * kPi * rnd(e.seed, uint32_t(i), gen, 1) + tau * 0.1f;
        const float r = radius * std::sqrt(rnd(e.seed, uint32_t(i), gen, 2));
        const Vec3 p = o + Vec3{std::cos(ang) * r, 20.0f + tau * rise, std::sin(ang) * r};
        c.sprite(l, int(tau / 2) + i, p, 1.0f, 1.0f - tau / life);
    });
}

void wisp(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const Vec3 o = e.points[0];
    const Look l{"twinkle", 48, 8, EffectBlend::Add, 7.5f};
    const float t = float(e.age);
    const Vec3 p =
        o + Vec3{120.0f * std::sin(t * 0.05f), 80.0f + 30.0f * std::sin(t * 0.13f), 120.0f * std::cos(t * 0.07f)};
    c.sprite(l, int(t / 3), p);
}

void area(Ctx& c) {
    const ParticleEmitter& e = c.e;
    if (e.points.empty()) return;
    const int orb = std::max(0, std::min(7, e.param));
    const Look& l = kOrbLooks[orb];
    const Vec3 o = e.points[0];
    const float grow = 14.0f, hold = 10.0f;
    const float t = float(e.age);
    if (t > grow + hold) return;
    const float r = e.radius * std::min(1.0f, t / grow);
    const float fade = t <= grow ? 1.0f : 1.0f - (t - grow) / hold;
    const int n = 18;
    for (int i = 0; i < n; ++i) {
        const float ang = 2 * kPi * float(i) / float(n) + t * 0.04f;
        float y = 40.0f;
        if (orb == 4) y += 120.0f * std::fabs(std::sin(t * 0.35f + float(i)));  // Erde: Brocken springen
        if (orb == 2) y += t * 6.0f;                                            // Leben: steigt auf
        const Vec3 p = o + Vec3{std::cos(ang) * r, y, std::sin(ang) * r};
        c.sprite(l, int(t / 2) + i, p, 1.0f, fade);
        if (orb == 3 && (int(t) + i) % 5 == 0) {
            EffectLine bolt;
            bolt.a = p + Vec3{0, 900, 0};
            bolt.b = p;
            bolt.r = 170, bolt.g = 190, bolt.bl = 255;
            c.lines.push_back(bolt);
        }
    }
}

void door(Ctx& c) {
    static const Look kDoorLooks[4] = {{"twinkle", 0, 8, EffectBlend::Add, 6.2f},
                                       {"twinkle", 16, 8, EffectBlend::Add, 6.2f},
                                       {"twinkle", 8, 8, EffectBlend::Add, 6.2f},
                                       {"twinkle", 40, 8, EffectBlend::Add, 6.2f}};
    const Look& l = kDoorLooks[std::max(0, std::min(3, c.e.param))];
    glow_column(c, l, 4 + 3 * std::max(0, std::min(10, c.e.intensity)), 90.0f, 6.0f, 30.0f);
}

}  // namespace

bool known_particle_effect(const std::string& n) {
    static const char* const kKnown[] = {"RAIN",     "SNOW",       "DRIP",  "SJET",      "FIRE",     "FHOLE",
                                         "FIREHOLE", "FIREHOLEUP", "SPARK", "FIRESPARK", "ROCKFALL", "WISP",
                                         "AREA",     "DOOR",       "TELE",  "HEAL",      "BOLT",     "PANTOSMOKE"};
    for (const char* k : kKnown)
        if (n == k) return true;
    return false;
}

int64_t particle_tail_ticks(const std::string& n) {
    if (n == "RAIN" || n == "SNOW") return 40;
    if (n == "DRIP") return 36;
    if (n == "PANTOSMOKE") return 70;
    if (n == "AREA" || n == "BOLT") return 0;
    return 30;
}

void build_particles(const ParticleEmitter& e, EffectSprites& sheets, const RoomGeometry* geo,
                     std::vector<EffectSprite>& sprites, std::vector<EffectLine>& lines) {
    Ctx c{e, sheets, geo, sprites, lines};
    const std::string& n = e.name;
    if (n == "RAIN")
        rain(c, false);
    else if (n == "SNOW")
        rain(c, true);
    else if (n == "DRIP")
        drip(c);
    else if (n == "SJET")
        steam_jet(c);
    else if (n == "PANTOSMOKE")
        shape_smoke(c);
    else if (n == "FIRE")
        fire(c, 1.0f, 10);
    else if (n == "FHOLE" || n == "FIREHOLE" || n == "FIREHOLEUP")
        fire(c, 1.8f, 16);
    else if (n == "SPARK" || n == "FIRESPARK")
        sparks(c);
    else if (n == "ROCKFALL")
        rockfall(c);
    else if (n == "BOLT")
        bolt(c);
    else if (n == "WISP")
        wisp(c);
    else if (n == "AREA")
        area(c);
    else if (n == "DOOR")
        door(c);
    else if (n == "TELE")
        glow_column(c, {"twinkle", 16, 8, EffectBlend::Add, 7.5f}, 24, 70.0f, 9.0f, 26.0f);
    else if (n == "HEAL")
        glow_column(c, {"twinkle", 8, 8, EffectBlend::Add, 6.2f}, 14, 60.0f, 7.0f, 24.0f);
    else
        glow_column(c, {"twinkle", 80, 8, EffectBlend::Add, 6.2f}, 10, 80.0f, 4.0f, 30.0f);
}

}  // namespace silver

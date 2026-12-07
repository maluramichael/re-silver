// Spielstand der Magie (game/savegame.cpp, Version 4): alles aus MagicSystem, was die Logik bestimmt. Nicht dabei
// sind Prüfhilfen und Zwischenspeicher (events_, look_ticks_, sprites_), die sich aus den Daten neu ergeben.
// Feldfolge fest, little-endian wie x86; read wirft bei zu kurzen oder unplausiblen Daten, ohne etwas zu ändern.
#include <cstring>
#include <stdexcept>

#include "game/magic.h"

namespace silver::game {
namespace {

class Out {
public:
    explicit Out(std::vector<uint8_t>& b) : b_(b) {}
    template <typename T>
    void raw(const T& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        b_.insert(b_.end(), p, p + sizeof(T));
    }
    void i32(int32_t v) { raw(v); }
    void u32(uint32_t v) { raw(v); }
    void i64(int64_t v) { raw(v); }
    void u64(uint64_t v) { raw(v); }
    void f32(float v) { raw(v); }
    void u8(uint8_t v) { raw(v); }
    void b(bool v) { u8(v ? 1 : 0); }
    void vec(const Vec3& v) { f32(v.x), f32(v.y), f32(v.z); }
    void str(const std::string& s) {
        u32(uint32_t(s.size()));
        b_.insert(b_.end(), s.begin(), s.end());
    }
    void count(size_t n) { u32(uint32_t(n)); }

private:
    std::vector<uint8_t>& b_;
};

class In {
public:
    explicit In(ByteView v) : r_(v) {}
    int32_t i32() { return r_.i32(); }
    uint32_t u32() { return r_.u32(); }
    int64_t i64() { return r_.read<int64_t>(); }
    uint64_t u64() { return r_.read<uint64_t>(); }
    float f32() { return r_.read<float>(); }
    uint8_t u8() { return r_.u8(); }
    bool b() { return r_.u8() != 0; }
    Vec3 vec() {
        Vec3 v;
        v.x = f32(), v.y = f32(), v.z = f32();
        return v;
    }
    std::string str() {
        const uint32_t n = u32();
        if (n > r_.remaining()) throw std::runtime_error("Magie im Spielstand: Zeichenkette abgeschnitten");
        return r_.chars(n);
    }
    size_t count(size_t min_bytes) {
        const uint32_t n = u32();
        if (n > r_.remaining() / (min_bytes ? min_bytes : 1))
            throw std::runtime_error("Magie im Spielstand: Anzahl unplausibel");
        return n;
    }
    size_t remaining() const { return r_.remaining(); }

private:
    ByteReader r_;
};

void write_look(Out& o, const SpriteLook& l) {
    o.str(l.sheet);
    o.i32(l.anim), o.i32(l.first), o.i32(l.count);
    o.u8(uint8_t(l.blend));
    o.i32(l.alpha_map);
    o.f32(l.scale);
}

SpriteLook read_look(In& in) {
    SpriteLook l;
    l.sheet = in.str();
    l.anim = in.i32(), l.first = in.i32(), l.count = in.i32();
    l.blend = EffectBlend(in.u8());
    l.alpha_map = in.i32();
    l.scale = in.f32();
    return l;
}

void write_emitter(Out& o, const ParticleEmitter& e) {
    o.str(e.name);
    o.count(e.points.size());
    for (const Vec3& p : e.points) o.vec(p);
    o.vec(e.dir);
    o.i32(e.param);
    o.f32(e.radius);
    o.i32(e.intensity);
    o.u32(e.seed);
    o.i64(e.age), o.i64(e.duration);
}

ParticleEmitter read_emitter(In& in) {
    ParticleEmitter e;
    e.name = in.str();
    e.points.resize(in.count(12));
    for (Vec3& p : e.points) p = in.vec();
    e.dir = in.vec();
    e.param = in.i32();
    e.radius = in.f32();
    e.intensity = in.i32();
    e.seed = in.u32();
    e.age = in.i64(), e.duration = in.i64();
    return e;
}

template <typename K, typename V>
void write_map_i64(Out& o, const std::map<K, V>& m) {
    o.count(m.size());
    for (const auto& kv : m) o.i32(int32_t(kv.first)), o.i64(int64_t(kv.second));
}

}  // namespace

void MagicSystem::write_state(std::vector<uint8_t>& out) const {
    Out o(out);
    o.u32(2);  // eigene Fassung, 2: Geschosse mit festem Schaden
    o.count(owned_.size());
    for (int k : owned_) o.i32(k);
    o.count(uses_.size());
    for (const auto& kv : uses_) o.i32(kv.first), o.i32(kv.second);
    o.count(heroes_.size());
    for (const auto& kv : heroes_) {
        const HeroMagic& h = kv.second;
        o.i32(kv.first);
        o.i32(h.orb);
        for (int l : h.level) o.i32(l);
        o.f32(h.mp_fraction);
        o.i64(h.ready_tick);
        o.i32(h.last_orb);
    }
    o.count(effects_.size());
    for (const Effect& e : effects_) {
        o.i32(e.handle);
        o.u8(uint8_t(e.kind));
        write_look(o, e.look);
        write_emitter(o, e.emitter);
        o.vec(e.pos);
        o.i32(e.follow);
        o.vec(e.offset);
        o.i64(e.start), o.i64(e.end);
        o.b(e.loop);
        o.u8(uint8_t(e.table));
        o.i32(e.script);
        o.str(e.source);
    }
    o.count(projectiles_.size());
    for (const Projectile& p : projectiles_) {
        o.i32(p.handle), o.i32(p.caster), o.i32(p.target);
        o.i32(p.orb), o.i32(p.level);
        o.vec(p.pos), o.vec(p.dest);
        o.i64(p.start);
        write_look(o, p.look);
        o.str(p.model);
        o.b(p.beam);
        o.i32(p.power);
    }
    o.count(pending_.size());
    for (const Pending& p : pending_) {
        o.i32(p.caster), o.i32(p.target);
        o.i32(p.orb), o.i32(p.level);
        o.b(p.area);
        o.vec(p.point);
        o.i64(p.fire);
    }
    write_map_i64(o, dying_);
    write_map_i64(o, slowed_);
    write_map_i64(o, enemy_ready_);
    o.u64(rng_);
    o.i32(next_);
    o.b(enemy_ai);
}

void MagicSystem::read_state(ByteView in_view, bool apply) {
    In in(in_view);
    const uint32_t version = in.u32();
    if (version < 1 || version > 2) throw std::runtime_error("Magie im Spielstand: unbekannte Fassung");
    std::set<int> owned;
    for (size_t n = in.count(4); n > 0; --n) owned.insert(in.i32());
    std::map<int, int> uses;
    for (size_t n = in.count(8); n > 0; --n) {
        const int k = in.i32();
        uses[k] = in.i32();
    }
    std::map<int32_t, HeroMagic> heroes;
    for (size_t n = in.count(8); n > 0; --n) {
        const int32_t k = in.i32();
        HeroMagic& h = heroes[k];
        h.orb = in.i32();
        for (int& l : h.level) l = in.i32();
        h.mp_fraction = in.f32();
        h.ready_tick = in.i64();
        h.last_orb = in.i32();
    }
    std::vector<Effect> effects(in.count(16));
    for (Effect& e : effects) {
        e.handle = in.i32();
        e.kind = Effect::Kind(in.u8());
        e.look = read_look(in);
        e.emitter = read_emitter(in);
        e.pos = in.vec();
        e.follow = in.i32();
        e.offset = in.vec();
        e.start = in.i64(), e.end = in.i64();
        e.loop = in.b();
        e.table = FxTable(in.u8());
        e.script = in.i32();
        e.source = in.str();
    }
    std::vector<Projectile> projectiles(in.count(16));
    for (Projectile& p : projectiles) {
        p.handle = in.i32(), p.caster = in.i32(), p.target = in.i32();
        p.orb = in.i32(), p.level = in.i32();
        p.pos = in.vec(), p.dest = in.vec();
        p.start = in.i64();
        p.look = read_look(in);
        p.model = in.str();
        p.beam = in.b();
        if (version >= 2) p.power = in.i32();
    }
    std::vector<Pending> pending(in.count(16));
    for (Pending& p : pending) {
        p.caster = in.i32(), p.target = in.i32();
        p.orb = in.i32(), p.level = in.i32();
        p.area = in.b();
        p.point = in.vec();
        p.fire = in.i64();
    }
    auto read_map = [&](std::map<int32_t, int64_t>& m) {
        for (size_t n = in.count(12); n > 0; --n) {
            const int32_t k = in.i32();
            m[k] = in.i64();
        }
    };
    std::map<int32_t, int64_t> dying, slowed, enemy_ready;
    read_map(dying);
    read_map(slowed);
    read_map(enemy_ready);
    const uint64_t rng = in.u64();
    const int32_t next = in.i32();
    const bool ai = in.b();
    if (in.remaining() != 0) throw std::runtime_error("Magie im Spielstand: Daten hinter dem Zustand");
    if (!apply) return;
    owned_ = std::move(owned);
    uses_ = std::move(uses);
    heroes_ = std::move(heroes);
    effects_ = std::move(effects);
    projectiles_ = std::move(projectiles);
    pending_ = std::move(pending);
    dying_ = std::move(dying);
    slowed_ = std::move(slowed);
    enemy_ready_ = std::move(enemy_ready);
    rng_ = rng;
    next_ = next;
    enemy_ai = ai;
    events_.clear();
}

}  // namespace silver::game

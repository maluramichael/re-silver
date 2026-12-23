// Spielstand des Kampfs (game/savegame.cpp, Spielstand Version 5): alles aus CombatSystem, was die Logik bestimmt.
// Nicht dabei: Fighter::info (ergibt sich aus der Figur bzw. dem Gegnertyp neu), events_ (Protokoll für Tests und
// Darstellung, wirkt nicht auf den Ablauf), default_weapons_ (Zwischenspeicher aus den Figurenskripten), die Rückrufe
// on_hero_died/on_party_dead (setzt die Ansicht) und fixed_rolls_ (Prüfhilfe). Die Figurenfelder (hp, shield, hold,
// dead, engaged) speichert SaveAccess mit den Figuren.
// Feldfolge fest, little-endian wie x86; read wirft bei zu kurzen oder unplausiblen Daten, ohne etwas zu ändern.
#include <map>
#include <stdexcept>

#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {
namespace {

// 2: zweites Leben, 3: angehaltene Gegner (201), 4: Feuerdämon bleibt am Platz, 5: Liste aus, 6: Feuerdämon kämpft, 133
// läuft
constexpr uint32_t kCombatStateVersion = 23;  // 7: Fighter::behaviour, 8: Geschosse, Schussziel, 9: Sprünge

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
    void f32(float v) { raw(v); }
    void u8(uint8_t v) { raw(v); }
    void b(bool v) { u8(v ? 1 : 0); }

private:
    std::vector<uint8_t>& b_;
};

class In {
public:
    explicit In(ByteView v) : r_(v) {}
    int32_t i32() { return r_.i32(); }
    uint32_t u32() { return r_.u32(); }
    int64_t i64() { return r_.read<int64_t>(); }
    float f32() { return r_.read<float>(); }
    uint8_t u8() { return r_.u8(); }
    bool b() { return r_.u8() != 0; }
    size_t count(size_t min_bytes) {
        const uint32_t n = u32();
        if (n > r_.remaining() / (min_bytes ? min_bytes : 1))
            throw std::runtime_error("Kampf im Spielstand: Anzahl unplausibel");
        return n;
    }
    size_t remaining() const { return r_.remaining(); }

private:
    ByteReader r_;
};

}  // namespace

void CombatSystem::write_state(std::vector<uint8_t>& out) const {
    Out o(out);
    o.u32(kCombatStateVersion);
    o.u32(rng_);
    o.b(party_dead_);
    o.u32(uint32_t(fighters_.size()));
    for (const auto& kv : fighters_) {
        const Fighter& f = kv.second;
        o.i32(f.handle);
        o.i32(f.enemy_type);
        o.u8(uint8_t(f.prefix));
        o.i32(f.ai_level);
        o.i32(f.type);
        o.b(f.ai), o.b(f.alarmed);
        o.i32(f.forced), o.i32(f.target);
        o.i32(f.weapon), o.i32(f.shield), o.i32(f.ranged);
        o.i32(f.hp_seen);
        o.u8(uint8_t(f.phase));
        o.i64(f.phase_start);
        o.i32(f.phase_frames);
        o.i32(f.code);
        o.u8(uint8_t(f.kind));
        o.i32(f.hit_frame);
        o.b(f.hit_done);
        o.f32(f.reach), o.f32(f.arc_min), o.f32(f.arc_max);
        o.i32(f.victim);
        o.i64(f.shield_until);
        o.i64(f.next_think), o.i64(f.cooldown_until), o.i64(f.repath_at), o.i64(f.retreat_until);
        o.i64(f.dead_at);
        o.i32(f.pending_action), o.i32(f.pending_target);
        o.i64(f.pending_until);
        o.i32(f.hits_taken), o.i32(f.hits_dealt);
        o.b(f.second_life);
        o.b(f.halted);
        o.b(f.list_off);
        o.i32(f.behaviour);
    }
    const DemonRun& d = demon_;
    o.i32(d.handle), o.i32(d.state), o.i32(d.wait), o.i32(d.pattern), o.i32(d.volleys), o.i32(d.shots), o.i32(d.hits);
    o.i64(d.since), o.i64(d.imp_at);
    o.f32(d.imp_pos.x), o.f32(d.imp_pos.y), o.f32(d.imp_pos.z);
    o.b(d.winged), o.b(d.tired);
    o.i32(sweep_), o.i32(sweep_wait_);
    // Fassung 8: Zielpunkt laufender Schüsse und die fliegenden Geschosse.
    o.u32(uint32_t(fighters_.size()));
    for (const auto& kv : fighters_) {
        const Fighter& f = kv.second;
        o.i32(f.handle), o.b(f.has_aim);
        o.f32(f.aim.x), o.f32(f.aim.y), o.f32(f.aim.z);
    }
    o.i32(next_shot_);
    o.u32(uint32_t(shots_.size()));
    for (const Shot& s : shots_) {
        o.i32(s.handle), o.i32(s.shooter), o.i32(s.forced), o.i32(s.item), o.b(s.foe);
        o.i32(s.stats.level), o.i32(s.stats.strength), o.i32(s.stats.ranged), o.i32(s.stats.wisdom);
        o.i64(s.start);
        o.f32(s.pos.x), o.f32(s.pos.y), o.f32(s.pos.z);
        o.f32(s.vel.x), o.f32(s.vel.y), o.f32(s.vel.z);
    }
    // Fassung 9: springende Gegner (nur die mit Plätzen).
    uint32_t jumpers = 0;
    for (const auto& kv : fighters_) jumpers += kv.second.tele_points.empty() ? 0u : 1u;
    o.u32(jumpers);
    for (const auto& kv : fighters_) {
        const Fighter& f = kv.second;
        if (f.tele_points.empty()) continue;
        o.i32(f.handle), o.i32(f.tele_list), o.i32(f.tele_state), o.i32(f.tele_wait);
        o.i64(f.tele_since);
        o.f32(f.tele_to.x), o.f32(f.tele_to.y), o.f32(f.tele_to.z);
        o.u32(uint32_t(f.tele_points.size()));
        for (const Vec3& p : f.tele_points) o.f32(p.x), o.f32(p.y), o.f32(p.z);
    }
    // Fassung 10: Rend.
    const RendRun& r = rend_;
    for (int32_t v : {r.handle, r.state, r.back, r.target, r.ammo, r.mine_ammo, r.reload, r.mode, r.speed, r.cap,
                      r.accel, r.stun, r.spot, r.mines_made})
        o.i32(v);
    o.i64(r.since);
    for (int i = 0; i < 4; ++i)
        o.i64(r.mine_at[i]), o.f32(r.mine_pos[i].x), o.f32(r.mine_pos[i].y), o.f32(r.mine_pos[i].z);
    o.b(r.unreachable), o.b(r.shot), o.b(r.flinched);
    // Fassung 11: Eisdrache nach dem Auftritt und Vereiste.
    o.i32(drake_.handle), o.i32(drake_.state), o.i32(drake_.count), o.i32(drake_.next);
    o.b(drake_.window), o.b(drake_.hit);
    uint32_t iced = 0;
    for (const auto& kv : fighters_) iced += kv.second.frozen_until ? 1u : 0u;
    o.u32(iced);
    for (const auto& kv : fighters_)
        if (kv.second.frozen_until) o.i32(kv.first), o.i64(kv.second.frozen_until);
    // Fassung 12: apocalypse nach dem Auftritt.
    const ApocRun& p = apoc_;
    for (int32_t v : {p.handle, p.state, p.sub, p.next, p.count, p.index, p.set, p.hole}) o.i32(v);
    o.i64(p.since);
    for (int i = 0; i < 4; ++i)
        o.i64(p.blast_at[i]), o.f32(p.blast_pos[i].x), o.f32(p.blast_pos[i].y), o.f32(p.blast_pos[i].z);
    o.f32(p.goal.x), o.f32(p.goal.y), o.f32(p.goal.z);
    o.b(p.second), o.b(p.hit);
    // Fassung 13: fplguebos.
    const PlagueRun& g = plague_;
    for (int32_t v : {g.handle, g.state, g.wave, g.generator, g.count, g.lists[0], g.lists[1], g.lists[2]}) o.i32(v);
    o.i64(g.since);
    o.u32(uint32_t(g.points.size()));
    for (const Vec3& v : g.points) o.f32(v.x), o.f32(v.y), o.f32(v.z);
    // Fassung 14: Schamanen-Imp.
    o.i32(shaman_.handle), o.i32(shaman_.state), o.i32(shaman_.corpse), o.i64(shaman_.since);
    // Fassung 15: Rattengott und Tarasque.
    for (int32_t v : {tarra_.handle, tarra_.state, tarra_.next, tarra_.hp_start, tarra_.casts}) o.i32(v);
    o.i64(tarra_.since);
    // Fassung 16: Feuerboss.
    const FirelRun& e = firel_;
    for (int32_t v : {e.handle, e.state, e.hole, e.sprite, e.phase, e.spawns, e.made, e.timer, e.flinched}) o.i32(v);
    o.i64(e.since), o.i64(e.landing);
    o.f32(e.target.x), o.f32(e.target.y), o.f32(e.target.z);
    for (const std::vector<Vec3>* list : {&e.holes, &e.spots}) {
        o.u32(uint32_t(list->size()));
        for (const Vec3& v : *list) o.f32(v.x), o.f32(v.y), o.f32(v.z);
    }
    // Fassung 17: dragade im Flug.
    const DragadeRun& g17 = dragade_;
    for (const int32_t v : {g17.handle, g17.state, g17.count, g17.wait, g17.cool, g17.perch}) o.i32(v);
    o.f32(g17.speed), o.f32(g17.last), o.f32(g17.goal.x), o.f32(g17.goal.y), o.f32(g17.goal.z), o.b(g17.hit);
    // Fassung 18: fyimpboss.
    const ImpBossRun& g18 = impboss_;
    for (const int32_t v : {g18.handle, g18.state, g18.wait, g18.pause, g18.target}) o.i32(v);
    o.f32(g18.last), o.b(g18.walking);
    // Version 19: parry roll.
    o.u32(uint32_t(fighters_.size()));
    for (const auto& kv : fighters_) {
        const Fighter& f = kv.second;
        o.i32(f.handle), o.i32(f.contact_frame), o.i64(f.parry_at), o.i32(f.step_slot), o.b(f.evading);
        o.u32(uint32_t(f.rolled.size()));
        for (const int32_t h : f.rolled) o.i32(h);
        o.b(f.asked), o.b(f.guard);  // version 20
    }
    // Version 21: magic weapon of a shot that has not left the hand, target of homing shots.
    uint32_t charged = 0;
    for (const auto& kv : fighters_) charged += kv.second.charged >= 0 ? 1u : 0u;
    o.u32(charged);
    for (const auto& kv : fighters_)
        if (kv.second.charged >= 0) o.i32(kv.first), o.i32(kv.second.charged);
    for (const Shot& s : shots_) o.i32(s.target);
    // Version 22: the attack rounds.
    o.u32(next_turn_);
    for (const auto& kv : fighters_) o.u32(kv.second.turn);
    // Version 23: who circles his target.
    for (const auto& kv : fighters_) {
        const Circling& c = kv.second.circling;
        o.u8(c.state), o.i64(c.since), o.i64(c.check_at), o.i32(c.push_wait), o.i32(c.limit), o.i64(c.limit_until);
    }
}

void CombatSystem::read_state(ByteView view, bool apply) {
    In in(view);
    const uint32_t version = in.u32();
    if (version < 1 || version > kCombatStateVersion)
        throw std::runtime_error("Kampf im Spielstand: unbekannte Fassung");
    const uint32_t rng = in.u32();
    const bool party_dead = in.b();
    std::map<int32_t, Fighter> fighters;
    DemonRun d;
    int32_t sweep = 0, sweep_wait = 0;
    for (size_t n = in.count(100); n > 0; --n) {
        Fighter f;
        f.handle = in.i32();
        f.enemy_type = in.i32();
        f.prefix = char(in.u8());
        f.ai_level = in.i32();
        f.type = in.i32();
        f.ai = in.b(), f.alarmed = in.b();
        f.forced = in.i32(), f.target = in.i32();
        f.weapon = in.i32(), f.shield = in.i32(), f.ranged = in.i32();
        f.hp_seen = in.i32();
        const uint8_t phase = in.u8();
        if (phase > uint8_t(Phase::Parry)) throw std::runtime_error("Kampf im Spielstand: unbekannte Phase");
        f.phase = Phase(phase);
        f.phase_start = in.i64();
        f.phase_frames = in.i32();
        f.code = in.i32();
        f.kind = rules::AttackKind(in.u8());
        f.hit_frame = in.i32();
        f.hit_done = in.b();
        f.reach = in.f32(), f.arc_min = in.f32(), f.arc_max = in.f32();
        f.victim = in.i32();
        f.shield_until = in.i64();
        f.next_think = in.i64(), f.cooldown_until = in.i64(), f.repath_at = in.i64(), f.retreat_until = in.i64();
        f.dead_at = in.i64();
        f.pending_action = in.i32(), f.pending_target = in.i32();
        f.pending_until = in.i64();
        f.hits_taken = in.i32(), f.hits_dealt = in.i32();
        if (version >= 2) f.second_life = in.b();
        if (version >= 3) f.halted = in.b();
        // Stände 4 und 5 kannten vom Dämon nur "bleibt an seinem Platz": als aufgetaucht weiter.
        if ((version == 4 || version == 5) && in.b()) {
            d.handle = f.handle;
            d.state = 3;
            d.hits = f.hits_taken;
        }
        if (version >= 5) f.list_off = in.b();
        if (version >= 7) f.behaviour = in.i32();
        if (fighters.count(f.handle)) throw std::runtime_error("Kampf im Spielstand: Kämpfer doppelt");
        fighters[f.handle] = f;
    }
    if (version >= 6) {
        d.handle = in.i32(), d.state = in.i32(), d.wait = in.i32(), d.pattern = in.i32(), d.volleys = in.i32();
        d.shots = in.i32(), d.hits = in.i32();
        d.since = in.i64(), d.imp_at = in.i64();
        d.imp_pos.x = in.f32(), d.imp_pos.y = in.f32(), d.imp_pos.z = in.f32();
        d.winged = in.b(), d.tired = in.b();
        sweep = in.i32(), sweep_wait = in.i32();
        if (d.pattern < 0) throw std::runtime_error("Kampf im Spielstand: Feuerdämon unplausibel");
    }
    std::vector<Shot> shots;
    int32_t next_shot = 1;
    if (version >= 8) {
        for (size_t n = in.count(17); n > 0; --n) {
            const auto it = fighters.find(in.i32());
            const bool has_aim = in.b();
            const float x = in.f32(), y = in.f32(), z = in.f32();
            if (it != fighters.end()) it->second.has_aim = has_aim, it->second.aim = {x, y, z};
        }
        next_shot = in.i32();
        shots.resize(in.count(65));
        for (Shot& s : shots) {
            s.handle = in.i32(), s.shooter = in.i32(), s.forced = in.i32(), s.item = in.i32(), s.foe = in.b();
            s.stats.level = in.i32(), s.stats.strength = in.i32(), s.stats.ranged = in.i32(), s.stats.wisdom = in.i32();
            s.start = in.i64();
            s.pos.x = in.f32(), s.pos.y = in.f32(), s.pos.z = in.f32();
            s.vel.x = in.f32(), s.vel.y = in.f32(), s.vel.z = in.f32();
        }
    }
    if (version >= 9) {
        for (size_t n = in.count(40); n > 0; --n) {
            const auto it = fighters.find(in.i32());
            if (it == fighters.end()) throw std::runtime_error("Kampf im Spielstand: Sprung ohne Kämpfer");
            Fighter& f = it->second;
            f.tele_list = in.i32(), f.tele_state = in.i32(), f.tele_wait = in.i32();
            f.tele_since = in.i64();
            f.tele_to.x = in.f32(), f.tele_to.y = in.f32(), f.tele_to.z = in.f32();
            f.tele_points.resize(in.count(12));
            for (Vec3& p : f.tele_points) p.x = in.f32(), p.y = in.f32(), p.z = in.f32();
        }
    }
    RendRun r;
    if (version >= 10) {
        for (int32_t* v : {&r.handle, &r.state, &r.back, &r.target, &r.ammo, &r.mine_ammo, &r.reload, &r.mode, &r.speed,
                           &r.cap, &r.accel, &r.stun, &r.spot, &r.mines_made})
            *v = in.i32();
        r.since = in.i64();
        for (int i = 0; i < 4; ++i) {
            r.mine_at[i] = in.i64();
            r.mine_pos[i].x = in.f32(), r.mine_pos[i].y = in.f32(), r.mine_pos[i].z = in.f32();
        }
        r.unreachable = in.b(), r.shot = in.b(), r.flinched = in.b();
    }
    DrakeRun drake;
    if (version >= 11) {
        drake.handle = in.i32(), drake.state = in.i32(), drake.count = in.i32(), drake.next = in.i32();
        drake.window = in.b(), drake.hit = in.b();
        for (size_t n = in.count(12); n > 0; --n) {
            const auto it = fighters.find(in.i32());
            if (it == fighters.end()) throw std::runtime_error("Kampf im Spielstand: Eis ohne Kämpfer");
            it->second.frozen_until = in.i64();
        }
    }
    ApocRun apoc;
    if (version >= 12) {
        for (int32_t* v :
             {&apoc.handle, &apoc.state, &apoc.sub, &apoc.next, &apoc.count, &apoc.index, &apoc.set, &apoc.hole})
            *v = in.i32();
        apoc.since = in.i64();
        for (int i = 0; i < 4; ++i) {
            apoc.blast_at[i] = in.i64();
            apoc.blast_pos[i].x = in.f32(), apoc.blast_pos[i].y = in.f32(), apoc.blast_pos[i].z = in.f32();
        }
        apoc.goal.x = in.f32(), apoc.goal.y = in.f32(), apoc.goal.z = in.f32();
        apoc.second = in.b(), apoc.hit = in.b();
        // Die Indizes zeigen in Tabellen.
        if (apoc.set < 0 || apoc.set > 2 || apoc.index < 0 || apoc.index > 4 || apoc.hole < 0 || apoc.hole > 4)
            throw std::runtime_error("Kampf im Spielstand: apocalypse außerhalb seiner Tabellen");
    }
    PlagueRun plague;
    ShamanRun shaman;
    TarraRun tarra;
    FirelRun firel;
    if (version >= 13) {
        for (int32_t* v : {&plague.handle, &plague.state, &plague.wave, &plague.generator, &plague.count,
                           &plague.lists[0], &plague.lists[1], &plague.lists[2]})
            *v = in.i32();
        plague.since = in.i64();
        plague.points.resize(in.count(12));
        for (Vec3& v : plague.points) v.x = in.f32(), v.y = in.f32(), v.z = in.f32();
        if (plague.wave < 0 || plague.wave > 4 || plague.count < 0 || plague.count > 64)
            throw std::runtime_error("Kampf im Spielstand: fplguebos außerhalb seiner Grenzen");
    }
    if (version >= 14) {
        shaman.handle = in.i32(), shaman.state = in.i32(), shaman.corpse = in.i32();
        shaman.since = in.i64();
    }
    if (version >= 15) {
        for (int32_t* v : {&tarra.handle, &tarra.state, &tarra.next, &tarra.hp_start, &tarra.casts}) *v = in.i32();
        tarra.since = in.i64();
    }
    if (version >= 16) {
        for (int32_t* v : {&firel.handle, &firel.state, &firel.hole, &firel.sprite, &firel.phase, &firel.spawns,
                           &firel.made, &firel.timer, &firel.flinched})
            *v = in.i32();
        firel.since = in.i64(), firel.landing = in.i64();
        firel.target.x = in.f32(), firel.target.y = in.f32(), firel.target.z = in.f32();
        for (std::vector<Vec3>* list : {&firel.holes, &firel.spots}) {
            list->resize(in.count(12));
            for (Vec3& v : *list) v.x = in.f32(), v.y = in.f32(), v.z = in.f32();
        }
    }
    DragadeRun dragade;
    if (version >= 17) {
        for (int32_t* v :
             {&dragade.handle, &dragade.state, &dragade.count, &dragade.wait, &dragade.cool, &dragade.perch})
            *v = in.i32();
        dragade.speed = in.f32(), dragade.last = in.f32();
        dragade.goal.x = in.f32(), dragade.goal.y = in.f32(), dragade.goal.z = in.f32();
        dragade.hit = in.b();
        if (dragade.perch < -1 || dragade.perch > 3 || dragade.count < 0 || dragade.wait < 0)
            throw std::runtime_error("Kampf im Spielstand: dragade außerhalb seiner Grenzen");
    }
    ImpBossRun impboss;
    if (version >= 18) {
        for (int32_t* v : {&impboss.handle, &impboss.state, &impboss.wait, &impboss.pause, &impboss.target})
            *v = in.i32();
        impboss.last = in.f32(), impboss.walking = in.b();
        if (impboss.state < 0 || impboss.state > 31)
            throw std::runtime_error("Kampf im Spielstand: fyimpboss außerhalb seiner Zustände");
    }
    if (version >= 19) {
        for (size_t n = in.count(25); n > 0; --n) {
            const auto it = fighters.find(in.i32());
            if (it == fighters.end()) throw std::runtime_error("Kampf im Spielstand: Parade ohne Kämpfer");
            Fighter& f = it->second;
            f.contact_frame = in.i32(), f.parry_at = in.i64(), f.step_slot = in.i32(), f.evading = in.b();
            f.rolled.resize(in.count(4));
            for (int32_t& h : f.rolled) h = in.i32();
            if (version >= 20) f.asked = in.b(), f.guard = in.b();
        }
    }
    if (version >= 21) {
        for (size_t n = in.count(8); n > 0; --n) {
            const auto it = fighters.find(in.i32());
            const int32_t item = in.i32();
            if (it == fighters.end()) throw std::runtime_error("Kampf im Spielstand: charged shot without a fighter");
            it->second.charged = item;
        }
        for (Shot& s : shots) s.target = in.i32();
    }
    uint32_t next_turn = 1;
    if (version >= 22) {
        next_turn = in.u32();
        for (auto& kv : fighters) {
            kv.second.turn = in.u32();
            if (kv.second.turn >= next_turn) throw std::runtime_error("Kampf im Spielstand: turn outside the round");
        }
    }
    if (version >= 23) {
        for (auto& kv : fighters) {
            Circling& c = kv.second.circling;
            const uint8_t state = in.u8();
            if (state > Circling::Step) throw std::runtime_error("Kampf im Spielstand: unknown state on the ring");
            c.state = Circling::State(state);
            c.since = in.i64(), c.check_at = in.i64(), c.push_wait = in.i32(), c.limit = in.i32();
            c.limit_until = in.i64();
        }
    }
    if (in.remaining() != 0) throw std::runtime_error("Kampf im Spielstand: Daten hinter dem Zustand");
    if (!apply) return;
    rng_ = rng;
    party_dead_ = party_dead;
    events_.clear();
    fighters_ = std::move(fighters);
    demon_ = d;
    rend_ = r;
    drake_ = drake;
    apoc_ = apoc;
    dragade_ = dragade;
    impboss_ = impboss;
    plague_ = plague;
    shaman_ = shaman;
    tarra_ = tarra;
    firel_ = std::move(firel);
    sweep_ = sweep, sweep_wait_ = sweep_wait;
    shots_ = std::move(shots);
    next_shot_ = next_shot;
    next_turn_ = next_turn;
    // Fighter::info aus der Figur (Modell und Werte aus engine/gamedata) bzw. dem Gegnertyp, wie in actor_created.
    for (auto& kv : fighters_) {
        Fighter& f = kv.second;
        const Actor* a = actor(f.handle);
        f.info = a && a->set ? a->set->info : nullptr;
        if (!f.info && db_ && f.enemy_type >= 0)
            if (const EnemyType* e = db_->enemy(f.enemy_type))
                if (e->character >= 0 && size_t(e->character) < db_->characters.size())
                    f.info = &db_->characters[size_t(e->character)];
    }
}

// Ohne Kämpfer im Stand (Spielstände bis Version 4): jede Figur wie frisch angelegt, aber mit ihren gespeicherten
// Lebenspunkten. Kampfzustände (laufende Hiebe, Ziele) gab es dort nicht.
void CombatSystem::rebuild_from_actors() {
    fighters_.clear();
    events_.clear();
    shots_.clear();
    party_dead_ = false;
    for (auto& kv : s_->actors_) {
        Actor& a = kv.second;
        const int32_t hp = a.hp, hp_max = a.hp_max;
        // Gegnertyp: die Figur trägt den Eintragsnamen aus chartemp.sct als Kennung ("fsgrunt", enemy_character).
        int32_t type = -1;
        if (a.enemy && db_)
            for (const EnemyType& e : db_->enemies)
                if (e.template_name == a.id) {
                    type = e.id;
                    break;
                }
        actor_created(a.handle, type);
        if (get(a.handle) && hp_max > 0) {
            a.hp_max = hp_max;
            set_hp(a, hp);
        }
    }
}

}  // namespace silver::game

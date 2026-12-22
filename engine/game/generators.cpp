#include "game/generators.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "script/vm.h"
#include "world/exits.h"

namespace silver::game {

namespace {

constexpr int kMaxEnemies = 8;       // je Klasse F gleichzeitig (0x4c6e10, belegt: 8 F, 8 H, 8 B, 16 N)
constexpr float kFreeSpot = 100.0f;  // an festen Lagen nur erzeugen, wenn keine Figur näher steht (0x4c6b40)
constexpr int kMagicOrb = 0x53, kGold = 0x55;
constexpr int kMaxWords = 4096;  // Grenze beim Lesen eines Skripts (die Exe hat keine, dort endet es mit -1)

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

// Schreiben und Lesen im Spielstand (little-endian).
struct W {
    std::vector<uint8_t>& o;
    void i32(int32_t v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        o.insert(o.end(), p, p + 4);
    }
    void i64(int64_t v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        o.insert(o.end(), p, p + 8);
    }
    void f32(float v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        o.insert(o.end(), p, p + 4);
    }
    void vec(const Vec3& v) { f32(v.x), f32(v.y), f32(v.z); }
    void ints(const std::vector<int>& v) {
        i32(int32_t(v.size()));
        for (int x : v) i32(x);
    }
};

struct R {
    ByteView v;
    size_t pos = 0;
    template <typename T>
    T read() {
        if (pos + sizeof(T) > v.size) throw std::runtime_error("Spielstand: Generatoren abgeschnitten");
        T x;
        std::memcpy(&x, v.data + pos, sizeof(T));
        pos += sizeof(T);
        return x;
    }
    int32_t i32() { return read<int32_t>(); }
    int64_t i64() { return read<int64_t>(); }
    float f32() { return read<float>(); }
    Vec3 vec() {
        Vec3 r;
        r.x = f32(), r.y = f32(), r.z = f32();
        return r;
    }
    std::vector<int> ints() {
        const int32_t n = i32();
        if (n < 0 || size_t(n) * 4 > v.size - pos) throw std::runtime_error("Spielstand: Generatoren unlesbar");
        std::vector<int> r;
        r.reserve(size_t(n));
        for (int32_t i = 0; i < n; ++i) r.push_back(i32());
        return r;
    }
};

}  // namespace

// ---------------------------------------------------------------------------------------------------------
// Skript lesen

bool Generators::parse(Gen& g, int32_t script, bool wandering) {
    ScriptVm& vm = *s_.vm_;
    if (!vm.is_data_address(script)) {
        log_line("Generator: Skriptadresse %d liegt nicht im Datenbereich", int(script));
        return false;
    }
    auto w = [&](int i) { return vm.read_word(script, i); };
    auto point = [&](int32_t addr, int idx, Vec3& out) {
        if (!vm.is_data_address(addr)) return false;
        out = {float(vm.read_word(addr, idx * 3)), float(vm.read_word(addr, idx * 3 + 1)),
               float(vm.read_word(addr, idx * 3 + 2))};
        return true;
    };
    int i = 0;
    while (i < kMaxWords) {
        const int op = w(i++);
        if (op == -1) break;
        switch (op) {
            case 0: {  // Wo: 0 Türen, 1 n Lagen, 2 Ring
                g.where = w(i++);
                if (g.where == 0) {
                    while (i < kMaxWords && w(i) != -1) g.doors.push_back(w(i++));
                    ++i;
                } else if (g.where == 1) {
                    const int n = std::min(32, w(i++));
                    const int32_t addr = w(i++);
                    for (int k = 0; k < n; ++k) {
                        Vec3 p;
                        if (point(addr, k, p)) g.points.push_back(p);
                    }
                } else if (g.where == 2) {
                    g.ring_min = w(i++);
                    g.ring_max = w(i++);
                }
                break;
            }
            case 1:
                if (!wandering) {
                    g.waves = std::max(1, w(i++));
                    while (i < kMaxWords && w(i) != -1) g.types.push_back(w(i++));
                    ++i;
                }
                break;
            case 2:
                g.per_wave = w(i++);
                break;
            case 3:
                g.start_mode = w(i++);
                break;
            case 4: {
                g.target_kind = w(i++);
                if (g.target_kind == 2) {
                    const int n = std::min(32, w(i++));
                    const int32_t addr = w(i++);
                    for (int k = 0; k < n; ++k) {
                        Vec3 p;
                        if (point(addr, k, p)) g.target_points.push_back(p);
                    }
                }
                break;
            }
            case 5:
                g.pause_kind = w(i++);
                if (g.pause_kind == 0)
                    g.pause_a = w(i++);
                else if (g.pause_kind == 1)
                    g.pause_a = w(i++), g.pause_b = w(i++);
                break;
            case 6:
                ++i;
                break;  // Gruppe: ohne Wirkung
            case 7:
                g.trigger = w(i++);
                if (g.trigger == 1)
                    g.trigger_n = w(i++);
                else if (g.trigger == 2)
                    g.trigger_var = w(i++);
                break;
            case 8:
                g.order = w(i++);
                break;
            case 9:
                g.target_pick = w(i++);
                break;
            case 10:  // loot: item numbers up to -1, 0x53 and 0x55 carry an extra word the exe never uses
                g.loot.clear();
                while (i < kMaxWords && w(i) != -1) {
                    const int it = w(i++);
                    if (it == kMagicOrb || it == kGold) ++i;
                    g.loot.push_back(it);
                }
                ++i;
                break;
            case 11:
                if (wandering) {
                    // Wanderer: ohne Operand
                } else {
                    ++i;  // Maske
                    if (w(i) == -2) {
                        ++i;
                        while (i < kMaxWords && w(i) != -1) {
                            const int kind = w(i++);
                            i += kind == 0 ? 1 : kind == 1 ? 4 : kind == 2 ? 6 : 0;
                        }
                        ++i;
                    } else {
                        ++i;
                    }
                }
                break;
            case 12:
                if (wandering) {
                    while (i < kMaxWords && w(i) != -1) g.types.push_back(w(i++));
                    ++i;
                }
                break;
            case 13:
                ++i;
                break;
            case 14:
                g.count_kind = w(i++);
                if (g.count_kind == 0)
                    g.count_a = w(i++), g.count_b = w(i++);
                else
                    g.count_a = w(i++);
                break;
            case 15:
                while (i < kMaxWords && w(i) != -1) ++i;
                ++i;
                break;
            case 16:
                ++i;
                break;
            case 17: {  // Bedingungen: Art 0 abstand, 1 x y z r, 2 x1 y1 z1 x2 y2 z2, 3 ohne
                while (i < kMaxWords && w(i) != -1) {
                    std::vector<int> c;
                    const int kind = w(i++);
                    c.push_back(kind);
                    const int n = kind == 0 ? 1 : kind == 1 ? 4 : kind == 2 ? 6 : 0;
                    for (int k = 0; k < n; ++k) c.push_back(w(i++));
                    g.conditions.push_back(c);
                }
                ++i;
                break;
            }
            case 18:
                g.percent = w(i++);
                break;
            case 19:
                i += 3;
                break;
            default:
                break;  // unbekannt: ein Wort überspringen (der Einleser der Exe tut dasselbe)
        }
    }
    if (g.types.empty()) {
        log_line("Generator: Skript ohne Gegnertypen");
        return false;
    }
    if (g.per_wave <= 0) g.per_wave = int(g.types.size());
    return true;
}

// ---------------------------------------------------------------------------------------------------------
// Start und Abfragen

int32_t Generators::run_enemy(int32_t script, int32_t delay) {
    Gen g;
    g.id = next_++;
    g.rng = uint32_t(g.id) * 2654435761u + uint32_t(s_.tick_) + 17u + s_.seed_salt();
    g.start_tick = s_.tick_ + std::max(0, int(delay));
    if (!parse(g, script, false)) g.state = 5;
    gens_.push_back(g);
    return kBase + 16 * g.id;
}

int32_t Generators::run_wandering(int32_t script, int32_t delay) {
    Gen g;
    g.wandering = true;
    g.id = next_++;
    g.rng = uint32_t(g.id) * 2654435761u + uint32_t(s_.tick_) + 31u + s_.seed_salt();
    g.start_tick = s_.tick_ + std::max(0, int(delay));
    if (!parse(g, script, true)) g.state = 4;
    gens_.push_back(g);
    return kBase + 16 * g.id;
}

bool Generators::finished(int32_t handle) const {
    for (const Gen& g : gens_) {
        if (kBase + 16 * g.id != handle) continue;
        return g.wandering ? g.state == 4 : g.state == 5;  // 9: Zustand 5 (alles erzeugt und tot), 10: Zustand 4
    }
    return true;  // unbekanntes Handle: gilt als beendet (Raum gewechselt)
}

bool Generators::active(int32_t handle) const {
    for (const Gen& g : gens_) {
        if (kBase + 16 * g.id != handle) continue;
        if (g.wandering) return g.state != 4 && g.state != 7;  // 291
        return g.wave < g.waves;                               // 290: noch Wellen offen
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------
// Hilfen

int Generators::rnd(Gen& g, int n) {
    if (n <= 1) return 0;
    g.rng = g.rng * 1664525u + 1013904223u;
    return int((g.rng >> 8) % uint32_t(n));
}

int Generators::pause_ticks(Gen& g) {
    if (g.pause_kind == 0) return std::max(0, g.pause_a);
    if (g.pause_kind == 1) return g.pause_b > g.pause_a ? g.pause_a + rnd(g, g.pause_b - g.pause_a) : g.pause_a;
    return 0;
}

void Generators::prune(Gen& g) {
    std::vector<int32_t> keep;
    for (int32_t h : g.members) {
        const Actor* a = s_.find(h);
        if (a && !a->dead && !a->gone) keep.push_back(h);
    }
    g.members.swap(keep);
}

// Die Exe zählt die Gegnerliste (0x4c8060): Verbündete aus create_enemy (rain/temple "hgrandad.") zählen nicht mit.
int Generators::enemies_in_room() const {
    if (s_.combat_) return s_.combat_->enemies_alive();
    int n = 0;
    for (const auto& kv : s_.actors_)
        if (kv.second.enemy && !kv.second.dead && !kv.second.gone) ++n;
    return n;
}

bool Generators::place_free(const Vec3& p) const {
    for (const auto& kv : s_.actors_) {
        const Actor& a = kv.second;
        if (a.dead || a.gone) continue;
        if (dist_xz(a.position, p) < kFreeSpot) return false;
    }
    return true;
}

Vec3 Generators::nearest_hero(const Vec3& from) const {
    Vec3 best = from;
    float bd = 1e30f;
    for (const PartyMember& m : s_.party_) {
        const Actor* a = s_.find(m.handle);
        if (!a || a->dead) continue;
        const float d = dist_xz(a->position, from);
        if (d < bd) bd = d, best = a->position;
    }
    return best;
}

int32_t Generators::hero_target(Gen& g) const {
    // Op 9 bei Ziel Held: 0 der Held, der der Entstehungsstelle am nächsten ist, sonst zufällig (hier: der erste
    // lebende, zufällig über g.rng weitergeschoben).
    std::vector<int32_t> heroes;
    for (const PartyMember& m : s_.party_) {
        const Actor* a = s_.find(m.handle);
        if (a && !a->dead) heroes.push_back(m.handle);
    }
    if (heroes.empty()) return 0;
    g.rng = g.rng * 1664525u + 1013904223u;
    return heroes[(g.rng >> 8) % heroes.size()];
}

// Entstehungsort nach Op 0 und Op 8. use_door: durch die Tür, sonst an der Lage at.
bool Generators::pick_location(Gen& g, int& door, Vec3& at, bool& use_door) {
    auto next = [&](int n) {
        if (n <= 0) return 0;
        if (g.order == 0) return 0;
        if (g.order == 1) return g.cursor++ % n;
        return rnd(g, n);
    };
    use_door = false;
    if (g.where == 0 && !g.doors.empty()) {
        // Türen als Buchstabenindex (A = 0); die Eingangstür meidet der Generator, solange ein Held näher als 400 ist
        // (hier: nicht umgesetzt, der Eingang ist je Raum verschieden)
        door = g.doors[size_t(next(int(g.doors.size())))];
        use_door = true;
        return true;
    }
    if (g.where == 1 && !g.points.empty()) {
        at = g.points[size_t(next(int(g.points.size())))];
        return place_free(at);
    }
    if (g.where == 2) {
        const int32_t h = hero_target(g);
        const Actor* a = h ? s_.find(h) : nullptr;
        if (!a) return false;
        const float r = float(g.ring_min + (g.ring_max > g.ring_min ? rnd(g, g.ring_max - g.ring_min) : 0));
        const float start = float(rnd(g, 360));
        for (int k = 0; k < 12; ++k) {
            const float ang = (start + 30.0f * float(k)) * 3.14159265f / 180.0f;
            const Vec3 p = a->position + Vec3{std::sin(ang) * r, 0, std::cos(ang) * r};
            Vec3 gnd;
            if (s_.room_ && s_.room_->mesh.ground(p, gnd) && std::fabs(gnd.y - a->position.y) < 300) {
                at = gnd;
                return true;
            }
        }
        return false;
    }
    return false;
}

int32_t Generators::spawn(Gen& g, int type, bool use_door, int door, const Vec3& at) {
    int32_t h = 0;
    if (use_door) {
        h = s_.api_->create_enemy_through_door(type, 0, door, 0);
    } else if (s_.combat_) {
        const Vec3 hero = nearest_hero(at);
        const float yaw = std::atan2(hero.x - at.x, hero.z - at.z) * 180.0f / 3.14159265f;
        h = s_.combat_->spawn_enemy(type, 0, at, yaw);
    }
    if (h) g.members.push_back(h);
    return h;
}

// Loot as in 0x4c6810: shuffle the list, then draw one enemy of all waves for each item. The mask has 32 bits like the
// one of the exe, with more enemies the numbers wrap around.
void Generators::deal_loot(Gen& g) {
    g.loot_mask = 0;
    const int enemies = g.waves * g.per_wave;
    const int slots = std::min(enemies, 32);
    if (int(g.loot.size()) > slots) g.loot.resize(size_t(std::max(0, slots)));  // the exe would search forever
    for (int k = int(g.loot.size()) - 1; k > 0; --k) std::swap(g.loot[size_t(k)], g.loot[size_t(rnd(g, k + 1))]);
    for (size_t k = 0; k < g.loot.size(); ++k) {
        int n = rnd(g, enemies);
        while (g.loot_mask & (1u << (n & 31))) n = (n + 1) % enemies;
        g.loot_mask |= 1u << (n & 31);
    }
}

// Handover as in 0x4c6f70 and 0x4c7090: add_item_to_char(enemy, item, 1, 0), so it drops when the enemy dies. Gold is
// taken off the list but never given (belegt: 0x4c7100 jumps over the call; no script of the game lists any).
void Generators::give_loot(Gen& g, int32_t enemy) {
    const int n = g.wave * g.per_wave + g.rest - 1;
    if (g.loot.empty() || !(g.loot_mask & (1u << (n & 31)))) return;
    const int item = g.loot.back();
    g.loot.pop_back();
    if (item == kGold) return;
    const int32_t args[4] = {enemy, item, 1, 0};
    int32_t uid = 0;
    s_.sinks_.items->item_call(s_, *s_.api_, 6, args, 4, uid);
}

// ---------------------------------------------------------------------------------------------------------
// Takt

void Generators::tick() {
    for (Gen& g : gens_) {
        if (s_.tick_ < g.start_tick) continue;
        prune(g);
        if (g.wandering)
            tick_wandering(g);
        else
            tick_enemy(g);
    }
}

// Zustände nach 0x4c8060: 0 Beute und Start, 3 Auslöser der Welle, 1 erzeugen, 2 Pause, 4 auf das Ende der Mitglieder
// warten, 5 fertig.
void Generators::tick_enemy(Gen& g) {
    switch (g.state) {
        case 0:
            g.wave = 0;
            deal_loot(g);
            g.state = 3;
            break;
        case 3: {
            bool go = true;
            if (g.trigger == 1)
                go = enemies_in_room() < g.trigger_n;
            else if (g.trigger == 2)
                go =
                    g.trigger_var && s_.vm_->is_data_address(g.trigger_var) && s_.vm_->read_word(g.trigger_var, 0) != 0;
            if (!go) break;
            g.rest = g.per_wave;
            const int n = int(g.types.size());
            if (g.start_mode == 1)
                g.slot = rnd(g, n);
            else if (g.start_mode == 2)
                g.slot = (g.slot + g.per_wave) % n;
            g.state = 1;
            break;
        }
        case 1: {
            if (g.rest <= 0) {
                ++g.wave;
                g.state = g.wave >= g.waves ? 4 : 3;
                break;
            }
            if (enemies_in_room() >= kMaxEnemies) break;
            int door = 0;
            Vec3 at;
            bool use_door = false;
            if (!pick_location(g, door, at, use_door)) break;  // keine freie Lage: im nächsten Takt wieder
            const int type = g.types[size_t(g.slot % int(g.types.size()))];
            const int32_t h = spawn(g, type, use_door, door, at);
            if (h) {
                give_loot(g, h);
                // Ziel nach Op 4: Held (der Gegner greift an) oder Ziellagen (er läuft dorthin)
                if (g.target_kind == 0) {
                    if (const int32_t t = hero_target(g)) s_.sinks_.combat->attack(h, t, 0);
                } else if (g.target_kind == 2 && !g.target_points.empty()) {
                    Actor* a = s_.find(h);
                    const Vec3 p =
                        g.target_points[size_t(g.target_pick == 1   ? rnd(g, int(g.target_points.size()))
                                               : g.target_pick == 2 ? g.target_cursor++ % int(g.target_points.size())
                                                                    : 0)];
                    if (a) s_.walk_to(*a, p);
                }
            }
            --g.rest;
            g.slot = (g.slot + 1) % int(g.types.size());
            g.pause = pause_ticks(g);
            g.state = 2;
            break;
        }
        case 2:
            if (--g.pause <= 0) g.state = 1;
            break;
        case 4:
            if (g.members.empty()) g.state = 5;
            break;
        default:
            break;
    }
}

// Wanderer nach 0x4c85d0 (vereinfacht): einmal würfeln, Gruppe an den Lagen aufstellen und stehen lassen, wecken sobald
// eine Bedingung zutrifft (Art 0 Abstand zu einem Helden, 1 Kugel um einen Punkt, 2 Quader, 3 sofort; ohne Bedingung
// sofort), dann warten bis alle tot sind. Zustände: 0 start, 5 lauern, 7 kämpfen, 4 fertig.
void Generators::tick_wandering(Gen& g) {
    switch (g.state) {
        case 0: {
            if (rnd(g, 100) >= g.percent && g.percent < 100) {
                g.state = 4;
                break;
            }
            int n = int(g.types.size());
            if (g.count_kind == 0)
                n = g.count_a + (g.count_b > g.count_a ? rnd(g, g.count_b - g.count_a + 1) : 0);
            else if (g.count_kind == 1)
                n = g.count_a;
            n = std::max(1, std::min(n, kMaxEnemies));
            for (int k = 0; k < n; ++k) {
                int door = 0;
                Vec3 at;
                bool use_door = false;
                if (g.where == 1 && !g.points.empty()) {
                    at = g.points[size_t(g.order == 2 ? rnd(g, int(g.points.size())) : k % int(g.points.size()))];
                } else if (!pick_location(g, door, at, use_door)) {
                    continue;
                }
                const int type = g.types[size_t(k % int(g.types.size()))];
                const int32_t h = spawn(g, type, use_door, door, at);
                int32_t res = 0;
                if (h) s_.sinks_.combat->script_call(72, &h, 1, res);  // freeze_enemy: steht, bis sie geweckt werden
            }
            g.state = g.members.empty() ? 4 : 5;
            break;
        }
        case 5: {
            bool wake = g.conditions.empty();
            for (const auto& c : g.conditions) {
                for (const PartyMember& m : s_.party_) {
                    const Actor* a = s_.find(m.handle);
                    if (!a || a->dead) continue;
                    bool hit = false;
                    if (c[0] == 3)
                        hit = true;
                    else if (c[0] == 0 && c.size() > 1) {
                        for (int32_t mh : g.members)
                            if (const Actor* x = s_.find(mh))
                                hit = hit || dist_xz(x->position, a->position) < float(c[1]);
                    } else if (c[0] == 1 && c.size() > 4) {
                        hit = dist_xz(a->position, Vec3{float(c[1]), float(c[2]), float(c[3])}) < float(c[4]);
                    } else if (c[0] == 2 && c.size() > 6) {
                        hit = a->position.x >= float(std::min(c[1], c[4])) &&
                              a->position.x <= float(std::max(c[1], c[4])) &&
                              a->position.z >= float(std::min(c[3], c[6])) &&
                              a->position.z <= float(std::max(c[3], c[6]));
                    }
                    wake = wake || hit;
                }
            }
            if (wake) {
                for (int32_t mh : g.members) {
                    int32_t res = 0;
                    s_.sinks_.combat->script_call(2, &mh, 1, res);  // fn_2: KI an, greift an
                    if (const int32_t t = hero_target(g)) s_.sinks_.combat->attack(mh, t, 0);
                }
                g.state = 7;
            }
            break;
        }
        case 7:
            if (g.members.empty()) g.state = 4;
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------------------------------------
// Spielstand

void Generators::write_state(std::vector<uint8_t>& out) const {
    W w{out};
    w.i32(next_);
    w.i32(int32_t(gens_.size()));
    for (const Gen& g : gens_) {
        w.i32(g.wandering), w.i32(g.id), w.i32(g.state), w.i64(g.start_tick);
        w.i32(g.where), w.ints(g.doors);
        w.i32(int32_t(g.points.size()));
        for (const Vec3& p : g.points) w.vec(p);
        w.i32(g.ring_min), w.i32(g.ring_max), w.i32(g.order), w.i32(g.waves), w.ints(g.types), w.i32(g.per_wave);
        w.i32(g.start_mode), w.i32(g.target_kind);
        w.i32(int32_t(g.target_points.size()));
        for (const Vec3& p : g.target_points) w.vec(p);
        w.i32(g.target_pick), w.i32(g.pause_kind), w.i32(g.pause_a), w.i32(g.pause_b);
        w.i32(g.trigger), w.i32(g.trigger_n), w.i32(g.trigger_var), w.i32(g.percent);
        w.i32(g.count_kind), w.i32(g.count_a), w.i32(g.count_b);
        w.i32(int32_t(g.conditions.size()));
        for (const auto& c : g.conditions) w.ints(c);
        w.i32(g.wave), w.i32(g.rest), w.i32(g.slot), w.i32(g.pause), w.i32(g.cursor), w.i32(g.target_cursor);
        w.i32(int32_t(g.rng));
        w.i32(int32_t(g.members.size()));
        for (int32_t m : g.members) w.i32(m);
        w.ints(g.loot), w.i32(int32_t(g.loot_mask));
    }
}

void Generators::read_state(ByteView in, bool apply, bool with_loot) {
    R r{in};
    std::vector<Gen> gens;
    const int32_t next = r.i32();
    const int32_t n = r.i32();
    if (n < 0 || n > 1024) throw std::runtime_error("Spielstand: Generatoren unlesbar");
    for (int32_t k = 0; k < n; ++k) {
        Gen g;
        g.wandering = r.i32() != 0, g.id = r.i32(), g.state = r.i32(), g.start_tick = r.i64();
        g.where = r.i32(), g.doors = r.ints();
        const int32_t np = r.i32();
        if (np < 0 || np > 64) throw std::runtime_error("Spielstand: Generatoren unlesbar");
        for (int32_t i = 0; i < np; ++i) g.points.push_back(r.vec());
        g.ring_min = r.i32(), g.ring_max = r.i32(), g.order = r.i32(), g.waves = r.i32(), g.types = r.ints(),
        g.per_wave = r.i32();
        g.start_mode = r.i32(), g.target_kind = r.i32();
        const int32_t nt = r.i32();
        if (nt < 0 || nt > 64) throw std::runtime_error("Spielstand: Generatoren unlesbar");
        for (int32_t i = 0; i < nt; ++i) g.target_points.push_back(r.vec());
        g.target_pick = r.i32(), g.pause_kind = r.i32(), g.pause_a = r.i32(), g.pause_b = r.i32();
        g.trigger = r.i32(), g.trigger_n = r.i32(), g.trigger_var = r.i32(), g.percent = r.i32();
        g.count_kind = r.i32(), g.count_a = r.i32(), g.count_b = r.i32();
        const int32_t nc = r.i32();
        if (nc < 0 || nc > 64) throw std::runtime_error("Spielstand: Generatoren unlesbar");
        for (int32_t i = 0; i < nc; ++i) g.conditions.push_back(r.ints());
        g.wave = r.i32(), g.rest = r.i32(), g.slot = r.i32(), g.pause = r.i32(), g.cursor = r.i32(),
        g.target_cursor = r.i32();
        g.rng = uint32_t(r.i32());
        const int32_t nm = r.i32();
        if (nm < 0 || nm > 64) throw std::runtime_error("Spielstand: Generatoren unlesbar");
        for (int32_t i = 0; i < nm; ++i) g.members.push_back(r.i32());
        if (with_loot) g.loot = r.ints(), g.loot_mask = uint32_t(r.i32());
        gens.push_back(g);
    }
    if (r.pos != in.size) throw std::runtime_error("Spielstand: Daten hinter den Generatoren");
    if (apply) gens_ = std::move(gens), next_ = next;
}

}  // namespace silver::game

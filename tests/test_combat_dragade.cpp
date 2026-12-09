// dragade im Flug (engine/game/combat_dragade.cpp, docs/module-kampf.md, "dragade im Flug"): nach seinem Auftritt in
// spires/window schwebt er auf Sitzplätzen, fliegt im Sturzflug von einem zum anderen, schießt Säurekugeln und
// schlägt auf den Boden, wenn David nach dem sechsten Flug näher als 500 steht oder ihn trifft.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/autopilot.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "game/savegame.h"
#include "script/game_vars.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

std::string num(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f", v);
    return buf;
}

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

// Sitzplätze der Exe (0x6b7e5c, 0x6b7e68, 0x6b7e74).
const Vec3 kPerch0{-10685, 601, 2784}, kPerch1{-10030, 601, 989}, kPerch2{-10185, 601, 4470};

// spires/window bis zum Ende des Auftritts; David unverwundbar. Liefert das Handle von dragade, 0 bei Misserfolg.
struct Window {
    GameSession s;
    Autopilot pilot;
    CombatSystem* cs = nullptr;
    int32_t h = 0, david = 0;
    explicit Window(const GameData& data) : s(data) {
        s.start_in("spires/window", -1, 1);
        cs = s.combat();
        for (int i = 0; i < 6000 && !(h && state() >= 24); ++i) {
            pilot.step(s);
            s.tick();
            for (const auto& kv : s.actors())
                if (kv.second.id == "fdragade") h = kv.first;
        }
        david = s.primary_actor()->handle;
        s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    }
    int32_t state() const {
        int32_t r = -1;
        const int32_t ask[] = {h, 2};
        if (h) cs->script_call(101, ask, 2, r);
        return r;
    }
    void run(int ticks) {
        for (int i = 0; i < ticks; ++i) s.tick();
    }
    const Actor& boss() const { return *s.actor(h); }
};

}  // namespace

// Sturzflug, Feuerkugel und der Schlag nach dem sechsten Flug (Exe 0x4533a0, Zustände 5 bis 15 und 23 bis 30).
SILVER_TEST_DATA(combat_dragade_air) {
    GameData data(game_dir);
    Window w(data);
    check(w.h != 0 && w.state() >= 24, "Auftritt vorbei, Zustand " + num(w.state()));
    if (!w.h) return;
    check(dist_xz(w.boss().position, kPerch0) < 5, "er schwebt auf dem ersten Sitzplatz");
    // David steht am Sitzplatz 2, dem Ziel des sechsten Flugs.
    w.s.mutable_actor(w.david)->position = {-9900, 601, 4300};
    std::vector<int32_t> seen;
    int64_t slam_hp = 0;
    int bolts = 0, hops = 0;
    Vec3 at[8];
    int32_t last = -1;
    for (int i = 0; i < 12000 && !(std::count(seen.begin(), seen.end(), 27) > 0 && seen.back() == 5); ++i) {
        w.run(1);
        const int32_t now = w.state();
        if (now == last) continue;
        last = now;
        seen.push_back(now);
        if (now == 9 && hops < 8) at[hops++] = w.boss().position;
        if (now == 26) slam_hp = w.s.actor(w.david)->hp;
        if (now == 27) slam_hp -= w.s.actor(w.david)->hp;
        bolts = std::max(bolts, int(w.s.magic().projectiles().size()));
    }
    auto saw = [&](int32_t v) { return std::count(seen.begin(), seen.end(), v) > 0; };
    check(saw(13) && saw(14) && (saw(29) || saw(30)) && saw(15), "Drehen, Abheben, Sturzflug, Landung");
    check(hops >= 6, "sechs Flüge bis zum Schlag: " + num(hops));
    if (hops >= 2) {
        check(dist_xz(at[0], kPerch1) < 5, "erster Flug zum Sitzplatz 1");
        check(dist_xz(at[1], kPerch2) < 5, "zweiter Flug zum Sitzplatz 2 (langer Sturzflug)");
    }
    check(saw(30), "langer Sturzflug zwischen den Sitzplätzen 1 und 2");
    check(saw(10) && saw(11) && saw(12) && bolts > 0, "dreht sich zu David und schießt");
    check(w.s.actor(w.david)->hp < 1000000, "David wird getroffen");
    check(saw(25) && saw(26) && saw(27) && saw(28), "Schlag nach dem sechsten Flug mit David in Reichweite");
    check(slam_hp > 0, "der Schlag trifft David (" + num(double(slam_hp)) + ")");
}

// Ein Treffer beim Drehen, Zielen oder Schießen: Trefferanimation, dann der Schlag (Zustand 23, 25 bis 28), höchstens
// alle 500 Takte. Zustand und Sperre stehen im Spielstand (Kampfzustand 17).
SILVER_TEST_DATA(combat_dragade_hit) {
    GameData data(game_dir);
    Window w(data);
    if (!w.h) return check(false, "dragade angelegt");
    auto hit = [&] {
        DamageInfo d;
        d.amount = 1;
        w.cs->take_damage(w.h, d);
    };
    auto wait_for = [&](int32_t state, int ticks) {
        for (int i = 0; i < ticks && w.state() != state; ++i) w.run(1);
        return w.state() == state;
    };
    check(wait_for(10, 1500), "zielt auf David");
    hit();
    w.run(2);
    check(w.state() == 23, "ein Treffer beim Zielen: Trefferanimation (Zustand " + num(w.state()) + ")");
    check(wait_for(26, 400), "danach der Schlag");

    // Der zweite Treffer innerhalb von 500 Takten löst nichts aus.
    bool reacted = false;
    for (int i = 0; i < 600 && !reacted; ++i) {
        const int32_t s = w.state();
        if (s == 10 || s == 11 || s == 12 || s == 13) {
            hit();
            w.run(2);
            reacted = w.state() == 23;
            break;
        }
        w.run(1);
    }
    check(!reacted, "Sperre von 500 Takten");

    // Spielstand mitten im Flug: Zustand und Sperre bleiben.
    check(wait_for(30, 1500) || w.state() == 29, "wieder im Flug");
    const int32_t before = w.state();
    const std::vector<uint8_t> save = save_session(w.s);
    GameSession l(data);
    load_session(l, {save.data(), save.size()});
    int32_t after = -1;
    const int32_t ask[] = {w.h, 2};
    l.combat()->script_call(101, ask, 2, after);
    check(after == before, "Zustand " + num(before) + " überlebt den Spielstand (" + num(after) + ")");
    for (int i = 0; i < 600; ++i) l.tick();
    l.combat()->script_call(101, ask, 2, after);
    check(after > 0 && after != before, "nach dem Laden läuft er weiter, Zustand " + num(after));
}

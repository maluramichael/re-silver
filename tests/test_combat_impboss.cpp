// fyimpboss in gno/libarea5 (engine/game/combat_impboss.cpp, docs/module-kampf.md, "fyimpboss"): KI-Art 3, Exe-Funktion
// 0x4570e0. Das Skript legt ihn mit create_enemy(119, 0, ...) an. Er schlägt zu (Hieb 28, Erdwelle auf Bild 24), steht
// erschöpft und schwach, stampft (Hieb 29), spuckt, wenn der Held höher steht, und zuckt nie.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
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

constexpr uint32_t kWeak = 116;
constexpr int32_t kWeakMask = 0x280100;
const Vec3 kSpawn{-603, -997, -4344};  // d432 in libarea5.sct (Skript 17)
const Vec3 kFar{-300, -997, -3300};    // ein Platz des Raums gut 1000 von ihm

// gno/libarea5, der Gegner wie Skript 17 ihn anlegt; David unverwundbar und an `david_at`.
struct Arena {
    GameSession s;
    CombatSystem* cs;
    int32_t h = 0, david = 0;
    Arena(const GameData& data, const Vec3& david_at) : s(data), cs(s.combat()) {
        s.start_in("gno/libarea5", -1, 1);
        // Das Raumskript führt erst einen Dialog (Eingabesystem 4, die Gegner ruhen): abwarten.
        for (int i = 0; i < 1500 && (i < 450 || s.enemies_paused()); ++i) s.tick();
        david = s.primary_actor()->handle;
        s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
        h = cs->spawn_enemy(119, 0, kSpawn, 0);
        s.mutable_actor(david)->position = david_at;
        s.tick();
    }
    int32_t state() const {
        int32_t r = -1;
        const int32_t ask[] = {h, 2};
        if (h) cs->script_call(101, ask, 2, r);
        return r;
    }
    uint32_t weak() const { return uint32_t(s.vars().object_field(h, GameVars::kCharacterStats, kWeak)); }
    const Actor& boss() const { return *s.actor(h); }
    // Takte, bis der Zustand `want` erreicht ist, 0 bei Zeitablauf.
    int until(int32_t want, int max) {
        for (int i = 0; i < max; ++i) {
            s.tick();
            if (state() == want) return i + 1;
        }
        return 0;
    }
};

}  // namespace

// Belegt an den Daten: der Gegner, seine zwei Angriffe und die Sätze der Erdwelle und der Spucke.
SILVER_TEST_DATA(combat_impboss_data) {
    const GameData data(game_dir);
    GameSession s(data);
    const GameDatabase* db = s.characters().database();
    check(db != nullptr, "Spieldaten");
    if (!db) return;
    const EnemyType* e = db->enemy(119);
    check(e && e->template_name == "fyimpboss" && e->ai_kind == 3, "Gegner 119 fyimpboss mit KI-Art 3");
    const CharacterInfo* c = db->character("yimpboss");
    check(c && c->has_stats && c->stats.body_radius == 120 && c->stats.body_height == 300, "Körpermaße 120 und 300");
    int smash = 0, stomp = 0;
    if (c)
        for (const AnimEntry& a : c->anims.attack) {
            if (a.group == -1 && a.slot == 0 && a.name == "yimpsmsh" && a.attack.hit_to == 24) ++smash;
            if (a.group == -1 && a.slot == 10 && a.name == "yimpstmp" && a.attack.hit_to == 24) ++stomp;
        }
    check(smash == 1 && stomp == 1, "Hieb 28 (Platz 0) yimpsmsh und Hieb 29 (Platz 10) yimpstmp, Bild 24");
    check(c && c->anims.move.size() > 122 && c->anims.move[91].name == "yimpspit" && c->anims.move[122].name == "pfew",
          "Animationen 91 yimpspit und 122 pfew");
    check(db->damage_table.size() > 48 && db->damage_table[48][5] == 160 && db->damage_table[48][6] == 650 &&
              db->damage_table[48][10] == 16,
          "Satz 48 (misc 5): Erde, 160 und 650");
    check(db->damage_table[45][1] == 20 && db->damage_table[45][10] == 32, "Satz 45 (Geschossart 0): Säure, 20");
}

// Nah bei David: Zustand 2, nach 25 Takten der Stampf (10), die Erdwelle trifft, dann wieder 2.
SILVER_TEST_DATA(combat_impboss_near) {
    const GameData data(game_dir);
    Arena w(data, kSpawn + Vec3{0, 0, 300});
    check(w.h != 0, "fyimpboss angelegt");
    if (!w.h) return;
    check(w.s.actor(w.h)->handle_id == 1703936, "Figurnummer 1703936 (Skript: is_char_handle_in_level)");
    check(w.cs->fighter(w.h) && !w.cs->fighter(w.h)->ai, "eigene KI statt der der Engine");
    const int before = w.s.actor(w.david)->hp;
    check(w.until(9, 10) > 0, "nah: Zustand 9");
    check(w.until(10, 40) >= 20, "nach 25 Takten der Stampf (Zustand 10)");
    check(w.until(11, 80) > 0, "Bild 24 erreicht: die Erdwelle, Zustand 11");
    check(w.s.actor(w.david)->hp < before, "die Erdwelle trifft David (" + num(before - w.s.actor(w.david)->hp) + ")");
    check(w.until(2, 120) > 0, "danach wieder Zustand 2");
}

// Weit weg: er geht hin, schlägt zu, steht erschöpft und schwach (Animation pfew), stampft nach 150 Takten.
SILVER_TEST_DATA(combat_impboss_smash) {
    const GameData data(game_dir);
    Arena w(data, kFar);
    check(w.h != 0, "fyimpboss angelegt");
    if (!w.h) return;
    std::vector<int32_t> seen;
    int32_t last = -1;
    int weak_ticks = 0;
    bool unflinched = true;
    for (int i = 0; i < 3000 && (seen.empty() || seen.back() != 10); ++i) {
        w.s.tick();
        const int32_t now = w.state();
        if (w.weak() & uint32_t(kWeakMask)) ++weak_ticks;
        if (w.cs->fighter(w.h)->phase == Phase::Hit) unflinched = false;
        if (now == last) continue;
        last = now;
        seen.push_back(now);
        if (now == 3 || now == 7) {
            DamageInfo d;
            d.amount = 1;
            w.cs->take_damage(w.h, d);
        }
    }
    auto saw = [&](int32_t v) { return std::count(seen.begin(), seen.end(), v) > 0; };
    check(saw(3) && saw(4) && saw(5) && saw(6), "weit weg: der Weg (3, 4, 5, 6)");
    check(saw(7) && saw(8) && saw(9) && saw(10), "Hieb 28 (7), erschöpft (8), Warten (9), Stampf (10)");
    check(weak_ticks >= 140 && weak_ticks <= 160, "150 Takte schwach gegen 0x280100 (" + num(weak_ticks) + ")");
    check((w.weak() & uint32_t(kWeakMask)) == 0, "beim Stampf wieder ohne die Schwäche");
    check(unflinched && !w.cs->fighter(w.h)->ai, "Treffer lassen ihn nicht zucken und wecken nicht die KI der Engine");
}

// Steht David höher als er: hingehen, 45 Takte, spucken (Zustand 21, 22), die Säurekugel fliegt.
SILVER_TEST_DATA(combat_impboss_spit) {
    const GameData data(game_dir);
    Arena w(data, kSpawn + Vec3{0, 0, 300});
    check(w.h != 0, "fyimpboss angelegt");
    if (!w.h) return;
    w.s.mutable_actor(w.david)->position.y += 100;
    check(w.until(21, 30) > 0, "David steht höher: Zustand 21");
    check(w.until(22, 200) > 0, "nach 45 Takten die Spuck-Animation (Zustand 22)");
    size_t bolts = 0;
    for (int i = 0; i < 120 && bolts == 0; ++i) {
        w.s.tick();
        bolts = w.s.magic().projectiles().size();
    }
    check(bolts > 0, "die Spucke fliegt");
    check(w.until(2, 200) > 0, "danach wieder Zustand 2");
}

// Spielstand: Zustand und Zähler bleiben, danach läuft er weiter.
SILVER_TEST_DATA(combat_impboss_save) {
    const GameData data(game_dir);
    Arena w(data, kFar);
    check(w.h != 0, "fyimpboss angelegt");
    if (!w.h) return;
    check(w.until(3, 20) > 0, "er geht los");
    for (int i = 0; i < 30; ++i) w.s.tick();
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
    check(after > 0 && after != 3, "nach dem Laden läuft er weiter, Zustand " + num(after));
}

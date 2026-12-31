// Kampf (engine/game/combat*, docs/module-kampf.md) ohne Fenster: Figuren aus engine/gamedata, Treffer bei
// Reichweite, Verfehlen außerhalb, Schaden und Tod, Schild und Ausweichen, Gegner nähert sich und greift an,
// Gesten des klassischen Schemas, modernes Schema, der Übungskampf in verdante/davhouse bis zu seinem Skriptende,
// Determinismus.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/magic.h"
#include "game/modern_input.h"
#include "game/savegame.h"
#include "gamedata/rules.h"
#include "gamedata/script_refs.h"
#include "gfx/model_draw.h"
#include "gfx/surface.h"
#include "scene/room_scene.h"
#include "script/vm.h"
#include "ui/hud.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
    char buf[300];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

constexpr int32_t kGrunt = 156;  // chartemp.sct: "fsgrunt" (davhouse act2: start_grunt)

// Prüfraum: gno/boilarea (ohne Gegner im Skript). David steht an der Ankunft; Punkt in Blickrichtung im Abstand d.
Vec3 ahead(const Actor& a, float d, float turn = 0) {
    const float r = (a.yaw + turn) * 3.14159265f / 180.0f;
    return a.position + Vec3{std::sin(r) * d, 0, std::cos(r) * d};
}

struct Arena {
    GameSession s;
    CombatSystem* cs;
    explicit Arena(const GameData& data) : s(data) {
        s.start_in("gno/boilarea", -1, 2);  // Zustand 2: ohne die Tür-Szene des ersten Besuchs (game_group_walk)
        cs = s.combat();
        for (int i = 0; i < 5; ++i) s.tick();
    }
    const Actor& david() { return *s.primary_actor(); }
    int32_t spawn(float d, float turn = 0, bool hold = true) {
        const int32_t h = cs->spawn_enemy(kGrunt, 0, ahead(david(), d, turn), 0);
        if (h && hold) {
            int32_t r = 0;
            const int32_t args[] = {h, -1};
            cs->script_call(1, args, 2, r);  // fn_1(x, -1): steht still
        }
        return h;
    }
    void run(int ticks) {
        for (int i = 0; i < ticks; ++i) s.tick();
    }
    int count(CombatEvent::Kind k, int32_t attacker = 0) const {
        int n = 0;
        for (const CombatEvent& e : cs->events())
            if (e.kind == k && (!attacker || e.attacker == attacker)) ++n;
        return n;
    }
};

}  // namespace

// Feuerdämon in gno/screen6 (Karte 3502, Exe 0x457970): unsichtbar und unverwundbar bis 301, dann Feuerball auf
// David, Salven nach einem Treffer, gerufene Imps. Dazu der Angriffsklick vom anderen Ende des Beckens.
SILVER_TEST_DATA(combat_fire_demon) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/screen6", -1, 1);
    CombatSystem* cs = s.combat();
    int32_t demon = 0;
    for (int i = 0; i < 10 && !demon; ++i) {
        s.tick();
        for (const auto& kv : s.actors())
            if (kv.second.id == "fdemonb") demon = kv.first;
    }
    check(demon != 0 && s.hidden(demon), "Dämon angelegt und noch unsichtbar");
    if (!demon) return;
    DamageInfo hit;
    hit.source = s.primary_actor()->handle;
    hit.amount = 1;
    check(!cs->take_damage(demon, hit).valid, "vor dem Auftauchen trifft ihn nichts");

    auto heal = [&] { cs->heal(s.primary_actor()->handle, 1000); };
    auto run_until = [&](int max, const std::function<bool()>& done) {
        for (int i = 0; i < max; ++i) {
            if (done()) return true;
            heal();
            s.tick();
        }
        return false;
    };
    // Geschosse des Dämons seit dem letzten Aufruf (verfolgend oder gerade).
    std::set<int32_t> seen;
    int homing = 0, straight = 0;
    auto count_bolts = [&] {
        for (const Projectile& p : s.magic().projectiles())
            if (p.power > 0 && seen.insert(p.handle).second) ++(p.target ? homing : straight);
    };
    check(run_until(2000, [&] { return !s.hidden(demon); }), "301: er taucht auf");
    const int hp = s.primary_actor()->hp;
    bool hurt = false;
    for (int i = 0; i < 600 && !(homing && hurt); ++i) {
        heal();
        const int before = s.primary_actor()->hp;
        s.tick();
        hurt = hurt || s.primary_actor()->hp < before;
        count_bolts();
    }
    check(homing > 0 && hurt, fmt("Feuerball verfolgt David und trifft (Leben vorher %.0f)", hp));

    check(cs->take_damage(demon, hit).dealt == 1, "jetzt trifft ihn ein Hieb");
    straight = 0;
    for (int i = 0; i < 300 && straight < 4; ++i) {
        heal();
        s.tick();
        count_bolts();
    }
    check(straight == 4, fmt("nach dem Treffer zwei Salven aus beiden Händen (%.0f Geschosse)", straight));

    std::vector<uint8_t> saved, again;
    cs->write_state(saved);
    cs->read_state({saved.data(), saved.size()});
    cs->write_state(again);
    check(saved == again, "Zustand des Dämons im Spielstand");

    // Die beiden Imps des Raums weg, dann ruft er neue.
    std::set<int32_t> old;
    for (const auto& kv : s.actors())
        if (kv.first != demon && kv.second.prefix('f')) old.insert(kv.first);
    GameApiImpl api(s);
    for (int32_t h : old) api.kill_char(h);
    check(run_until(2000,
                    [&] {
                        for (const auto& kv : s.actors())
                            if (kv.first != demon && !old.count(kv.first) && kv.second.prefix('f')) return true;
                        return false;
                    }),
          "er ruft einen Imp");
}

// fangus in winter/icecave4: 83(x, 6) und 101(x, 2), auf Zustand 2 wartet das Raumskript (Karte 3509). Den ganzen Kampf
// fährt der Durchspiel-Lauf mit den Zeilen aus docs/durchspielen.md.
SILVER_TEST_DATA(combat_fangus) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    s.tick();
    CombatSystem* cs = s.combat();
    int32_t type = -1;
    for (const EnemyType& e : cs->database()->enemies)
        if (e.ai_kind == 16 && e.character >= 0) type = e.id;  // Ersatzfigur mit Animation 57 (angus hat keine Vorlage)
    const int32_t angus = type >= 0 ? cs->spawn_enemy(type, 0, s.primary_actor()->position, 0) : 0;
    check(angus != 0, "Ersatzfigur angelegt");
    if (!angus) return;
    const int32_t bind[] = {angus, 6}, ask[] = {angus, 2};
    int32_t state = 0;
    check(cs->script_call(83, bind, 2, state), "83 mit Verhalten 6 bedient");
    check(cs->script_call(101, ask, 2, state) && state == 1, "Zustand 1: er geht");
    DamageInfo hit;
    hit.source = s.primary_actor()->handle;
    hit.amount = 1;
    check(!cs->take_damage(angus, hit).valid, "im Auftritt trifft ihn nichts");
    std::set<int32_t> seen;
    for (int i = 0; i < 400 && cs->intro_running(); ++i) {
        s.tick();
        if (cs->script_call(101, ask, 2, state)) seen.insert(state);
    }
    check(seen.count(2) == 1, "das Skript sieht Zustand 2");
    check(!cs->intro_running() && cs->fighter(angus)->ai, "danach kämpft er");
}

// 133 nach einem Endgegner: Gegner am Boden sterben, fliegende bleiben (Exe 0x4c9c10).
// Skripte setzen die Lebenspunkte vorübergehend hoch (rain/tavern01), das Maximum ist ein eigenes Feld.
SILVER_TEST_DATA(combat_script_hp) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    s.tick();
    const int32_t david = s.primary_actor()->handle;
    const int max = s.primary_actor()->hp_max;
    for (int value : {100000, max}) {
        s.vars().set_object_field(david, GameVars::kCharacterStats, 28, value);
        s.tick();
    }
    check(s.primary_actor()->hp == max && s.primary_actor()->hp_max == max, "Maximum bleibt");
}

// 153: das Teleportfeld in atro/atro10 hebt den Helden auf die obere Ebene, dort liegt die Kugel des Lichts.
SILVER_TEST_DATA(game_hero_teleport) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("atro/atro10");
    for (int i = 0; i < 900 && s.primary_actor()->position.y < -100; ++i) {
        if (i % 90 == 0) s.submit(Command::move_to({-1153, -850, 1196}, true));
        s.tick();
    }
    check(s.primary_actor()->position.y > -100, "David steht oben");
}

SILVER_TEST_DATA(combat_boss_sweep) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    s.tick();
    CombatSystem* cs = s.combat();
    const Vec3 at = s.primary_actor()->position;
    const int32_t imp = cs->spawn_enemy(100, 0, at, 0), second = cs->spawn_enemy(100, 0, at, 0);
    const int32_t winged = cs->spawn_enemy(105, 0, at, 0);
    check(imp && second && winged, "Imps angelegt");
    if (!imp || !second || !winged) return;
    int32_t result = 0;
    check(cs->script_call(133, nullptr, 0, result), "133 bedient");
    auto dead = [&](int32_t h) { return !s.actor(h) || s.actor(h)->dead; };
    for (int i = 0; i < 10; ++i) s.tick();
    check(dead(imp) != dead(second), "nach 10 Takten stirbt einer");
    for (int i = 0; i < 10; ++i) s.tick();
    check(dead(imp) && dead(second), "nach 20 Takten beide");
    for (int i = 0; i < 50; ++i) s.tick();
    check(!dead(winged), "der Flugimp bleibt");
}

// 308: nur die Einblendung, 350 Takte lang (die Stufe setzt das Skript mit 266).
SILVER_TEST_DATA(combat_level_up_banner) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    s.tick();
    CombatSystem* cs = s.combat();
    int32_t result = 0;
    check(cs->level_up_left() == 0 && cs->script_call(308, nullptr, 0, result), "308 bedient");
    for (int i = 0; i < 100; ++i) s.tick();
    check(cs->level_up_left() == CombatSystem::kLevelUpTicks - 100, "nach 100 Takten noch 250");

    const silver::ui::UiAssets assets(data);
    // Der deutschen global.eng fehlt der Schlüssel, die Engine zeigt dann den Schlüssel selbst (docs/module-kampf.md).
    check(assets.strings().get("LEVELUP") == "LEVELUP", "Text: " + assets.strings().get("LEVELUP"));
    Surface screen(640, 480);
    screen.clear(rgb(255, 0, 255));
    silver::ui::draw_level_up(screen, assets, cs->level_up_left());
    int inside = 0, outside = 0;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 640; ++x)
            if (screen.pixels()[size_t(y) * 640 + x] != rgb(255, 0, 255))
                (y >= 220 && y < 280 && x >= 160 && x < 500 ? inside : outside)++;
    check(inside > 100 && outside == 0, "Schrift in der Bildmitte (" + std::to_string(inside) + " Pixel)");
    for (int i = 0; i < 250; ++i) s.tick();
    check(cs->level_up_left() == 0, "nach 350 Takten weg");
}

SILVER_TEST_DATA(combat_attack_around_basin) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/screen6", -1, 1);
    CombatSystem* cs = s.combat();
    int32_t demon = 0;
    for (int i = 0; i < 2500; ++i) {
        s.tick();
        for (const auto& kv : s.actors())
            if (kv.second.id == "fdemonb") demon = kv.first;
        if (demon && !s.hidden(demon) && s.input_system() == 1) break;
    }
    check(demon != 0 && !s.hidden(demon), "Dämon da, der Spieler führt");
    if (!demon) return;
    cs->set_fixed_rolls(true);
    const int32_t david = s.primary_actor()->handle;
    for (int i = 0; i < 160; ++i) cs->heal(david, 1000), s.tick();
    const int before = s.actor(demon)->hp;
    bool done = false;
    for (int i = 0; i < 900 && !done; ++i) {
        cs->heal(david, 1000);
        if (i % 30 == 0) s.submit(Command::act(Command::Action::Slash, demon));
        s.tick();
        done = s.actor(demon)->hp < before;
    }
    const Actor& d = *s.primary_actor();
    check(done, fmt("ein Klick aus der Ferne führt an den Beckenrand und trifft (David bei %.0f %.0f)", d.position.x,
                    d.position.z));
}

// Figuren und Gegner aus engine/gamedata statt der Heuristik; Figurnummern aus charstat.sct.
SILVER_TEST_DATA(combat_data) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);  // new_game() beginnt mit dem Vorspiel ohne David
    const Actor* d = s.primary_actor();
    check(d && d->set && !d->set->provisional && d->set->info, "David kommt aus engine/gamedata (nicht vorläufig)");
    check(d && d->handle_id == 65536, "David: Figurnummer 65536 aus charstat.sct");
    check(d && d->hp == 96 && d->hp_max == 96,
          fmt("David: HP %.0f von %.0f (david.sct 96)", d ? d->hp : 0, d ? d->hp_max : 0));
    CombatSystem* cs = s.combat();
    check(cs != nullptr, "Session legt CombatSystem an");
    if (!cs || !d || !d->set || !d->set->info) return;  // oben schon als Fehler gemeldet
    const ItemInfo* w = cs->weapon_item(d->handle);
    check(w && w->id == 16, "David führt das Kurzschwert 16 (david.sct fn_84(script_object, 16))");
    check(w && w->reach == 160, fmt("Kurzschwert: Wort 15 = %.0f (Reichweite, vermutet)", w ? w->reach : 0));
    check(std::fabs(cs->melee_reach(d->handle) - 230) < 1,
          fmt("David: Nahkampfreichweite %.0f", cs->melee_reach(d->handle)));
    const GameDatabase* db = cs->database();
    const CharacterInfo* sg = db ? db->character("sgrunt") : nullptr;
    check(sg && sg->handle == 4128768,
          fmt("sgrunt: Kennung %.0f = 63 << 16 (davhouse wartet auf 4128768 und 4128771)", sg ? sg->handle : 0));
    check(cs->enemy_character(kGrunt) == "fsgrunt", "Gegnertyp 156 = fsgrunt (chartemp.sct)");
    check(cs->enemy_character(98) == "hgrandad.", "Gegnertyp 98 = hgrandad. (davhouse act1)");
    // Der Großvater aus davhouse act1 ist jetzt sichtbar und trägt seine Figurnummer.
    const Actor* g = nullptr;
    for (const auto& kv : s.actors())
        if (kv.second.enemy) g = &kv.second;
    check(g && g->set && g->set->model == "chars/grandad/grandad.chr",
          "Großvater sichtbar (chars/grandad/grandad.chr)");
    check(g && g->handle_id == 393216,
          fmt("Großvater: Figurnummer %.0f (charstat GRANDAD 393216)", g ? g->handle_id : 0));
    check(cs->side(g ? g->handle : 0) == Side::Neutral, "Großvater ist zu Beginn kein Feind (Vorsilbe h, Punkt)");
    // Angriffsanimationen der Codes aus davhouse: David löst sie in seinem Ordner auf (AN2).
    const CharacterInfo* dc = d->set->info;
    int found = 0;
    for (int slot : {0, 10, 12, 14, 16, 17})
        for (const AnimEntry& e : dc->anims.attack)
            if (e.group == 2 && e.slot == slot && !e.file.empty()) {
                ++found;
                std::printf("     Gruppe 2 Platz %2d: %-10s %-26s Code %d, Treffer Bild %d bis %d\n", slot,
                            e.name.c_str(), e.file.c_str(), e.attack.code, e.attack.hit_from, e.attack.hit_to);
                break;
            }
    check(found == 6, fmt("David: Schwertangriffe für alle 6 Übungscodes vorhanden (%.0f)", found));
}

// Treffer bei Reichweite, Schaden nach rules.h, Verfehlen außerhalb von Reichweite und Winkel.
SILVER_TEST_DATA(combat_reach) {
    GameData data(game_dir);
    Arena a(data);
    a.cs->set_fixed_rolls(true);
    const int32_t nearby = a.spawn(180);
    check(nearby != 0, "Grunt angelegt");
    if (!nearby) return;
    const Actor* g = a.s.actor(nearby);
    const int hp0 = g->hp;
    a.s.submit(Command::act(Command::Action::Slash, nearby));
    a.run(40);
    const CharStats ds = a.cs->database()->character("david")->stats;
    rules::MeleeHit mh;
    mh.code = attack_code::kQuick, mh.base_strength = ds.strength;
    const int expect = rules::melee_damage(ds, a.cs->database()->item(16), mh, {0.5, 0.99});
    g = a.s.actor(nearby);
    check(g && hp0 - g->hp == expect,
          fmt("Treffer aus 180: Schaden %.0f, erwartet %.0f (0x4967e0: STR 46, Kurzschwert, keine Rüstung)",
              g ? hp0 - g->hp : -1, expect));
    check(a.count(CombatEvent::Hit, a.david().handle) == 1, "ein Treffer");
    const Fighter* gf = a.cs->fighter(nearby);
    check(gf && gf->hits_taken == 1, "Grunt zählt einen Treffer");
    check(a.s.vars().object_field(nearby, 4, 60) == 1, "character_combat_p+60 am Getroffenen gesetzt");
    check(a.s.vars().object_field(a.david().handle, 4, 44) == attack_code::kQuick,
          "character_combat_p+44 = 28 (schneller Hieb)");

    // Knapp außer Reichweite (das 1,05-fache): der Klick auf den Grunt geht erst heran, statt in die Luft zu schlagen.
    Arena e(data);
    e.cs->set_fixed_rolls(true);
    const CharacterInfo* gi = e.cs->database()->character("sgrunt");
    const float radius = std::max(30.0f, std::max(gi->width, gi->depth) * 0.5f);
    const float just_out = e.cs->melee_reach(e.david().handle) * 1.05f + radius;
    const int32_t edge = e.spawn(just_out);
    e.s.submit(Command::act(Command::Action::Slash, edge));
    e.run(90);
    check(e.count(CombatEvent::Hit, e.david().handle) == 1,
          fmt("Klick aus %.0f: herangegangen und getroffen, Abstand danach %.0f", just_out,
              dist_xz(e.david().position, e.s.actor(edge)->position)));

    // Nah genug im Raum, aber eine Etage tiefer (chains/arches: Fledermaus unter der Treppe, Karte 4086): kein Hieb in
    // die Luft, der Klick geht erst hin.
    Arena f(data);
    const int32_t below = f.spawn(100);
    const float drop = float(f.cs->database()->character("sgrunt")->stats.body_height) + 30;
    f.s.mutable_actor(below)->position.y -= drop;
    f.s.submit(Command::act(Command::Action::Slash, below));
    f.run(1);
    check(f.count(CombatEvent::Swing, f.david().handle) == 0, fmt("Ziel %.0f tiefer: noch kein Hieb", drop));

    // Außer Reichweite: 600 Einheiten vor David, Hieb ins Leere.
    Arena b(data);
    b.cs->set_fixed_rolls(true);
    const int32_t distant = b.spawn(600);
    const int hpf = b.s.actor(distant)->hp;
    b.s.submit(Command::act(Command::Action::Slash, 0));
    b.run(40);
    check(b.count(CombatEvent::Swing, b.david().handle) == 1 && b.count(CombatEvent::Hit) == 0,
          "Hieb außer Reichweite (600): geschwungen, kein Treffer");
    check(b.s.actor(distant)->hp == hpf, "Grunt in 600 unverletzt");

    // Hinter David in Reichweite: der schnelle Hieb trifft nur vorn (±50 Grad), der Hieb nach hinten (Rückhand,
    // Drehung um 180 Grad) trifft.
    Arena c(data);
    c.cs->set_fixed_rolls(true);
    c.spawn(180, 180);
    const float yaw0 = c.david().yaw;
    Command q = Command::act(Command::Action::Slash, 0);
    q.has_point = true;
    q.target = ahead(c.david(), 300);
    c.s.submit(q);
    c.run(40);
    check(c.count(CombatEvent::Hit) == 0, "Grunt hinter David: schneller Hieb nach vorn verfehlt");
    check(std::fabs(c.david().yaw - yaw0) < 1, "David blickt weiter nach vorn");
    c.s.submit(Command::act(Command::Action::Backslash, 0));
    c.run(60);
    check(c.count(CombatEvent::Hit, c.david().handle) == 1, "Hieb nach hinten (rslc180) trifft den Grunt hinter David");
}

// Schaden bis zum Tod: Todesanimation, zählt nicht mehr, verschwindet nach der Liegezeit.
// Der schnelle Hieb lässt den Getroffenen nicht zucken, der Ausfall schon (Exe 0x4bc59f).
SILVER_TEST_DATA(combat_flinch) {
    const GameData data(game_dir);
    for (const Command::Action action : {Command::Action::Slash, Command::Action::Lunge}) {
        Arena a(data);
        a.cs->set_fixed_rolls(true);
        const int32_t g = a.spawn(180);
        check(g != 0, "Grunt angelegt");
        if (!g) return;
        a.s.submit(Command::act(action, g));
        bool flinched = false;
        for (int i = 0; i < 60; ++i) {
            a.run(1);
            const Fighter* f = a.cs->fighter(g);
            flinched = flinched || (f && f->phase == Phase::Hit);
        }
        const bool quick = action == Command::Action::Slash;
        check(a.count(CombatEvent::Hit, a.david().handle) == 1 && flinched != quick,
              quick ? "schneller Hieb: Treffer ohne Zucken" : "Ausfall: Treffer mit Zucken");
    }
}

SILVER_TEST_DATA(combat_death) {
    GameData data(game_dir);
    Arena a(data);
    a.cs->set_fixed_rolls(true);
    const int32_t g = a.spawn(180);
    check(a.cs->enemies_alive() == 1, "ein lebender Feind (get_num_of_enemies)");
    int swings = 0;
    for (; swings < 10 && a.s.actor(g) && !a.s.actor(g)->dead; ++swings) {
        a.s.submit(Command::act(Command::Action::Slash, g));
        a.run(30);
    }
    const Actor* ga = a.s.actor(g);
    check(ga && ga->dead && ga->hp == 0, fmt("Grunt (HP 15) tot nach %.0f Hieben", swings));
    check(a.count(CombatEvent::Death) == 1, "Todesereignis");
    check(a.cs->enemies_alive() == 0, "kein lebender Feind mehr");
    check(ga && ga->hold && ga->anim.find("die") != std::string::npos, "Todesanimation bleibt auf dem letzten Bild");
    a.run(120);
    check(a.s.actor(g) == nullptr, "nach Todesanimation und Liegezeit aus dem Raum");
}

// Tödlicher Treffer auf einen Helden: 1 Lebenspunkt, mit Gegnern im Raum bewusstlos (Exe 0x4bb3a0, 0x47f600).
SILVER_TEST_DATA(combat_knocked_out) {
    const GameData data(game_dir);
    Arena a(data);
    const int32_t david = a.david().handle;
    DamageInfo hit;
    hit.amount = 10000;
    a.cs->take_damage(david, hit);
    a.run(2);
    check(a.david().hp == 1 && !a.david().dead && !a.cs->downed(david), "ohne Gegner bleibt er mit 1 stehen");

    const int32_t g = a.spawn(180);
    a.cs->take_damage(david, hit);
    a.run(30);
    check(a.david().hp == 1 && !a.david().dead && a.cs->downed(david), "mit Gegner liegt er bewusstlos");
    check(!a.cs->take_damage(david, hit).valid, "den Liegenden trifft nichts");
    check(a.cs->party_dead(), "keiner steht mehr: Gruppe besiegt");

    a.cs->heal(david, 5);
    a.run(2);
    check(!a.cs->downed(david), "geheilt steht er auf");
    a.run(60);
    a.cs->take_damage(david, hit);
    check(a.cs->downed(david), "wieder am Boden");
    a.cs->take_damage(g, hit);
    a.run(2);
    check(!a.cs->downed(david) && a.david().hp == 1, "Gegner weg: er steht mit 1 Lebenspunkt auf");

    // Mit dem Großvater (Gegnertyp 98, Typ wie nach dem Übungskampf) geht es weiter (Exe 0x47f6a6).
    Arena b(data);
    const int32_t old_man = b.cs->spawn_enemy(98, 0, ahead(b.david(), 150, 90), 0);
    int32_t r = 0;
    const int32_t type[] = {old_man, 0x00620004};
    b.cs->script_call(15, type, 2, r);
    b.spawn(180);
    b.cs->take_damage(b.david().handle, hit);
    b.run(2);
    check(b.cs->downed(b.david().handle) && !b.cs->party_dead(), "Großvater steht: David liegt, es geht weiter");
    b.cs->take_damage(old_man, hit);
    b.run(2);
    check(b.cs->party_dead(), "fällt auch der Großvater, ist es verloren");
}

// Schild fängt ab, Ausweichen halbiert den Schaden (silver.exe 0x4bbf66).
SILVER_TEST_DATA(combat_defense) {
    GameData data(game_dir);
    Arena a(data);
    a.cs->set_fixed_rolls(true);
    a.cs->equip(a.david().handle, 48);  // Holzschild (woodshld, davhouse Schildübung)
    const int sh0 = a.david().shield;
    check(sh0 > 0, fmt("Holzschild: Stärke %.0f (Wort 20)", sh0));
    const int32_t g = a.spawn(170);
    const int hp0 = a.david().hp;
    int32_t r = 0;
    // Grunt: char_play_attack_anim(Grunt, 28, Lage Davids) als echter Hieb.
    const int32_t david_pos = GameApiImpl::kPosBase + (a.david().handle - GameApiImpl::kActorBase);
    const int32_t args[] = {g, attack_code::kQuick, david_pos};
    a.cs->script_call(13, args, 3, r);
    check(a.count(CombatEvent::Swing, g) == 1, "Skriptfunktion 13: der Grunt holt aus");
    a.cs->attack(g, a.david().handle, 0);
    for (int i = 0; i < 30; ++i) {
        a.s.submit(Command::act(Command::Action::Shield, 0));
        a.s.tick();
    }
    check(a.count(CombatEvent::Blocked) >= 1, "Schild hält den Hieb");
    check(a.david().hp == hp0 && a.david().shield < sh0,
          fmt("keine Lebenspunkte verloren, Schild %.0f -> %.0f", sh0, a.david().shield));

    // The same first blow of a grunt, once taken standing and once during the commanded dodge.
    struct Blow {
        int damage = 0;
        bool dodging = false;
    };
    const auto first_blow = [&](bool dodge) {
        Arena b(data);
        b.cs->set_fixed_rolls(true);
        const int32_t foe = b.spawn(170);
        const int hp = b.david().hp;
        b.cs->attack(foe, b.david().handle, 0);
        Blow blow;
        for (int i = 0; i < 120 && b.david().hp == hp; ++i) {
            const Fighter* f = b.cs->fighter(foe);
            const Phase phase = b.cs->fighter(b.david().handle)->phase;
            if (dodge && phase == Phase::Idle && f && f->phase == Phase::Attack && !f->hit_done)
                b.s.submit(Command::act(Command::Action::Dodge, 0));
            blow.dodging = phase == Phase::Dodge;
            b.s.tick();
        }
        blow.damage = hp - b.david().hp;
        return blow;
    };
    const Blow plain = first_blow(false), dodged = first_blow(true);
    check(plain.damage > 1 && !plain.dodging, fmt("im Stehen: %.0f Schaden", plain.damage));
    check(dodged.dodging && dodged.damage == std::max(1, plain.damage / 2),
          fmt("befohlenes Ausweichen halbiert: %.0f statt %.0f", dodged.damage, plain.damage));
}

// Gegner bemerkt David, nähert sich und greift an.
SILVER_TEST_DATA(combat_enemy_ai) {
    GameData data(game_dir);
    Arena a(data);
    const int32_t g = a.spawn(900, 0, false);
    check(g != 0, "Grunt in 900 angelegt, KI an");
    const float d0 = dist_xz(a.s.actor(g)->position, a.david().position);
    int first_swing = -1;
    for (int i = 0; i < 400 && first_swing < 0; ++i) {
        a.s.tick();
        if (a.count(CombatEvent::Swing, g) > 0) first_swing = i;
    }
    const float d1 = dist_xz(a.s.actor(g)->position, a.david().position);
    check(first_swing > 0,
          fmt("Grunt greift nach %.0f Takten an (Abstand vorher %.0f, dann %.0f)", first_swing, d0, d1));
    check(d1 < 400, "Grunt hat sich genähert");
    check(a.s.actor(g)->engaged == a.david().handle, "Grunt kämpft mit David");
    a.run(400);
    check(a.david().hp < a.david().hp_max, fmt("David verletzt: HP %.0f von %.0f", a.david().hp, a.david().hp_max));
}

// Gefährten kämpfen mit (Handbuch S. 7: die Nebenhelden greifen weiter an, bis der Gegner tot ist).
SILVER_TEST_DATA(combat_companion) {
    GameData data(game_dir);
    Arena a(data);
    const int32_t jug = a.s.add_hero("hjug");
    a.run(5);
    const int32_t g = a.spawn(500, 30, false);
    a.run(200);
    check(a.count(CombatEvent::Swing, jug) > 0, "Jug greift den Grunt von selbst an");
    check(a.cs->fighter(jug) && a.cs->weapon_item(jug), "Jug führt seine Grundwaffe (jug.sct fn_84(…, 20))");
    a.run(800);
    const Actor* ga = a.s.actor(g);
    check(!ga || ga->dead, "Grunt fällt ohne Zutun des Spielers");
}

// Klassische Gesten (Handbuch S. 6, 7) zu Befehlen.
SILVER_TEST_DATA(combat_input_classic) {
    GameData data(game_dir);
    Arena a(data);
    ClassicInput in;
    std::vector<Command> out;
    InputFrame f;
    double t = 1.0;
    auto step = [&](bool ctrl, bool ldown, bool rdown, int x, int y) {
        InputFrame n;
        n.ctrl = ctrl;
        n.ui.mouse_x = x, n.ui.mouse_y = y;
        n.ui.left_down = ldown, n.ui.right_down = rdown;
        n.ui.left_pressed = ldown && !f.ui.left_down;
        n.ui.left_released = !ldown && f.ui.left_down;
        n.ui.right_pressed = rdown && !f.ui.right_down;
        n.ui.right_released = !rdown && f.ui.right_down;
        n.ui.time = t;
        t += 0.05;
        f = n;
        in.update(n, a.s, out);
    };
    auto actions = [&]() {
        std::vector<Command::Action> v;
        for (const Command& c : out)
            if (c.kind == Command::Kind::Action) v.push_back(c.action);
        out.clear();
        return v;
    };
    auto only = [&](Command::Action want) {
        std::vector<Command::Action> v = actions();
        return v.size() == 1 && v[0] == want;
    };
    step(true, true, false, 320, 300);
    step(true, false, false, 320, 300);
    check(only(Command::Action::Slash), "Strg plus Klick: schneller Hieb");
    step(true, true, false, 320, 300);
    step(true, true, false, 290, 302);
    step(true, false, false, 290, 302);
    check(only(Command::Action::SwipeLeft), "Strg, Taste gehalten, Maus nach links: Schwung links");
    step(true, true, false, 320, 300);
    step(true, true, false, 350, 299);
    step(true, false, false, 350, 299);
    check(only(Command::Action::SwipeRight), "Maus nach rechts: Schwung rechts");
    step(true, true, false, 320, 300);
    step(true, true, false, 321, 270);
    step(true, false, false, 321, 270);
    check(only(Command::Action::Lunge), "Maus nach vorn (oben): Ausfall");
    step(true, true, false, 320, 300);
    step(true, true, false, 320, 330);
    step(true, false, false, 320, 330);
    check(only(Command::Action::Backslash), "Maus nach hinten (unten): Rückhand");
    step(true, true, false, 320, 300);
    for (int i = 0; i < 15; ++i) step(true, true, false, 320, 300);
    step(true, false, false, 320, 300);
    check(only(Command::Action::Special), "Strg und linke Taste lange gehalten: Spezialangriff");
    step(true, false, true, 320, 300);
    step(true, false, false, 320, 300);
    check(only(Command::Action::Dodge), "Strg und rechte Taste getippt: Ausweichen");
    step(true, false, true, 320, 300);
    for (int i = 0; i < 10; ++i) step(true, false, true, 320, 300);
    std::vector<Command::Action> v = actions();
    step(true, false, false, 320, 300);
    check(!v.empty() &&
              std::all_of(v.begin(), v.end(), [](Command::Action x) { return x == Command::Action::Shield; }) &&
              actions().empty(),
          fmt("Strg und rechte Taste gehalten: Schild (%.0f Befehle), loslassen: nichts weiter", v.size()));
    step(false, true, false, 320, 300);
    step(false, false, false, 320, 300);
    bool walk = false;
    for (const Command& c : out) walk |= c.kind == Command::Kind::MoveTo;
    check(walk, "ohne Strg: Klick geht");
    out.clear();
    // Gegner unter der Maus: Zielfläche, mit Umschalt größer.
    const int32_t g = a.spawn(400);
    float px = 0, py = 0, dd = 0;
    a.s.room().projection.project(a.s.actor(g)->position + Vec3{0, 120, 0}, px, py, dd);
    const int sx = int(px) - a.s.scroll_x(), sy = int(py) - a.s.scroll_y();
    int bx = 0, by = 0;
    output_to_background(a.s, f, sx, sy, bx, by);
    check(actor_at(a.s, bx, by, ClassicInput::kTargetMargin) == g, "Grunt unter der Maus erkannt");
    // Rand des Umrisses suchen, dann 16 Pixel weiter: nur mit der größeren Zielfläche getroffen.
    int edge = 0;
    while (edge < 300 && actor_at(a.s, bx + edge, by, 0) == g) ++edge;
    const int off = edge + 16;
    check(actor_at(a.s, bx + off, by, ClassicInput::kTargetMargin) == 0 &&
              actor_at(a.s, bx + off, by, ClassicInput::kTargetMarginShift) == g,
          fmt("%.0f Pixel neben der Mitte (16 neben dem Umriss): nur mit Umschalt getroffen", off));
    step(true, true, false, sx, sy);
    check(in.hover().kind == Hover::Kind::Enemy && in.hover().actor == g, "Strg über dem Gegner: Schwertsymbol");
    step(true, false, false, sx, sy);
    std::vector<Command> cmds = out;
    out.clear();
    check(cmds.size() == 1 && cmds[0].target_actor == g, "Strg plus Klick auf den Gegner: Hieb mit Ziel");
}

namespace {

// The first command of a kind in the list, nullptr without one.
const Command* find_command(const std::vector<Command>& list, Command::Kind kind) {
    for (const Command& c : list)
        if (c.kind == kind) return &c;
    return nullptr;
}

}  // namespace

// Karte #3386: belegte Tasten gelten, die alten nicht mehr.
SILVER_TEST_DATA(combat_input_rebound) {
    const GameData data(game_dir);
    const Arena a(data);
    ModernInput in;
    KeyBindings k;
    k.assign(KeyAction::Forward, 'I');
    k.assign(KeyAction::Lunge, 'W');
    in.set_keys(k);
    std::vector<Command> out;
    InputFrame f;
    f.key_down['W'] = true;
    in.update(f, a.s, out);
    check(!find_command(out, Command::Kind::MoveDir), "W bewegt nach der Umbelegung nicht mehr");
    f.key_down['W'] = false;
    f.key_down['I'] = true;
    in.update(f, a.s, out);
    check(find_command(out, Command::Kind::MoveDir) != nullptr, "I bewegt jetzt vorwärts");

    // Schusszahl (klassisch): umgelegt von F5 auf F9.
    ClassicInput classic;
    k = KeyBindings();
    k.assign(KeyAction::Shots1, 0x78);
    classic.set_keys(k);
    InputFrame shots;
    shots.ui.key_pressed[0x74] = true;
    out.clear();
    classic.update(shots, a.s, out);
    check(out.empty(), "F5 setzt nach der Umbelegung keine Schusszahl mehr");
    shots.ui.key_pressed[0x74] = false;
    shots.ui.key_pressed[0x78] = true;
    classic.update(shots, a.s, out);
    check(out.size() == 1 && out[0].kind == Command::Kind::SetShots, "F9 setzt sie");
}

namespace {

// How far David looks past a point, in degrees.
float degrees_off(const Actor& a, const Vec3& point) {
    const Vec3 d = point - a.position;
    return std::fabs(std::remainder(std::atan2(d.x, d.z) * 180.0f / 3.14159265f - a.yaw, 360.0f));
}

// Is the target of the command the floor under the pointer, without a floor there a point at the height of the hero?
bool under_pointer(const GameSession& s, const InputFrame& f, const Command& face, bool& on_floor) {
    int x = 0, y = 0;
    output_to_background(s, f, f.ui.mouse_x, f.ui.mouse_y, x, y);
    Vec3 floor;
    on_floor = floor_point_at(s, x, y, floor);
    if (on_floor) return dist_xz(face.target, floor) < 0.01f;
    return std::fabs(face.target.y - s.primary_actor()->position.y) < 0.5f;
}

}  // namespace

// Modern controls: the hero looks at the point under the mouse pointer (Command::Face).
SILVER_TEST_DATA(combat_input_modern_facing) {
    const GameData data(game_dir);
    Arena a(data);
    ModernInput modern;
    ClassicInput classic;
    int floors = 0, walls = 0, wrong = 0, off = 0, classic_faces = 0;
    for (int i = 0; i < 16 * 12; ++i) {
        InputFrame f;
        f.ui.mouse_x = 20 + i % 16 * 40, f.ui.mouse_y = 20 + i / 16 * 40;
        std::vector<Command> out;
        classic.update(f, a.s, out);
        classic_faces += find_command(out, Command::Kind::Face) != nullptr;
        out.clear();
        modern.update(f, a.s, out);
        const Command* face = find_command(out, Command::Kind::Face);
        bool on_floor = false;
        if (!face || !under_pointer(a.s, f, *face, on_floor)) ++wrong;
        ++(on_floor ? floors : walls);
        for (const Command& c : out) a.s.submit(c);
        a.s.tick();
        if (!face || degrees_off(a.david(), face->target) > 0.1f) ++off;
    }
    check(floors > 20 && walls > 100, fmt("pointer over floor %.0f times, over walls %.0f times", floors, walls));
    check(wrong == 0, fmt("Face with the point under the pointer (%.0f wrong)", wrong));
    check(off == 0, fmt("David looks at the point (%.0f times not)", off));
    check(classic_faces == 0, "the classic scheme never sends Face");
}

// The raised shield turns with the pointer. A blow turns him to the foe, the pointer waits until it is over.
SILVER_TEST_DATA(combat_face_priority) {
    const GameData data(game_dir);
    Arena a(data);
    a.cs->equip(a.david().handle, 48);  // woodshld, as in combat_defense
    const Vec3 side = ahead(a.david(), 300, 90);
    for (int i = 0; i < 20; ++i) {
        a.s.submit(Command::act(Command::Action::Shield));
        if (i >= 15) a.s.submit(Command::face(side));
        a.s.tick();
    }
    check(a.david().hold && degrees_off(a.david(), side) < 0.1f, "the raised shield turns with the pointer");
    for (int i = 0; i < 60; ++i) a.s.tick();

    const int32_t g = a.spawn(150);
    const Vec3 behind = ahead(a.david(), -300);
    a.s.submit(Command::face(behind));
    a.s.submit(Command::act(Command::Action::Slash, g));
    a.s.tick();
    check(a.david().one_shot && degrees_off(a.david(), a.s.actor(g)->position) < 1,
          "the blow turns David to the grunt");
    int ticks = 0;
    bool kept = true;
    for (; ticks < 200 && a.david().one_shot; ++ticks) {
        a.s.submit(Command::face(behind));
        a.s.tick();
        kept = kept && (!a.david().one_shot || degrees_off(a.david(), a.s.actor(g)->position) < 5);
    }
    check(ticks > 5 && kept, fmt("Face does not turn him during the blow (%.0f ticks)", ticks));
    a.s.submit(Command::face(behind));
    a.s.tick();
    check(degrees_off(a.david(), behind) < 0.1f, "after it he looks at the pointer again");
}

namespace {

// Puts the mouse on a room point.
void point_at(const GameSession& s, InputFrame& f, const Vec3& p) {
    float x = 0, y = 0, depth = 0;
    s.room().projection.project(p, x, y, depth);
    f.ui.mouse_x = int(x) - s.scroll_x(), f.ui.mouse_y = int(y) - s.scroll_y();
}

// One picture of the scheme with the left button just pressed.
std::vector<Command> left_click(InputScheme& scheme, const GameSession& s, InputFrame f) {
    f.ui.left_pressed = f.ui.left_down = true;
    std::vector<Command> out;
    scheme.update(f, s, out);
    return out;
}

bool strikes_at(const std::vector<Command>& list, Command::Action action, int32_t target) {
    const Command* c = find_command(list, Command::Kind::Action);
    return c && c->action == action && c->target_actor == target;
}

}  // namespace

// Modernes Schema: WASD relativ zur Kamera, Aktionstasten mit automatischem Ziel.
SILVER_TEST_DATA(combat_input_modern) {
    GameData data(game_dir);
    Arena a(data);
    ModernInput in;
    std::vector<Command> out;
    InputFrame f;
    f.key_down['W'] = true;
    in.update(f, a.s, out);
    Vec3 right, forward;
    camera_ground_axes(a.s, right, forward);
    const Command* walk = find_command(out, Command::Kind::MoveDir);
    check(walk && std::fabs(walk->direction.x - forward.x) < 0.01f && std::fabs(walk->direction.z - forward.z) < 0.01f,
          fmt("W: Richtung in die Tiefe des Bildes (%.2f, %.2f)", forward.x, forward.z));
    // Jede Taste läuft im Bild in ihre Richtung, in Räumen mit verschiedenen Kameras (SIL-6207: A und D vertauscht).
    struct Way {
        char key;
        float x, y;
    };
    for (const char* room : {"gno/boilarea", "gno/screen6"}) {
        for (const Way w : {Way{'W', 0, -1}, Way{'A', -1, 0}, Way{'S', 0, 1}, Way{'D', 1, 0}}) {
            GameSession s(data);
            s.start_in(room, -1, 2);
            for (int i = 0; i < 5; ++i) s.tick();
            const Vec3 p0 = s.primary_actor()->position;
            InputFrame held;
            held.key_down[static_cast<uint8_t>(w.key)] = true;
            for (int i = 0; i < 20; ++i) {
                out.clear();
                in.update(held, s, out);
                for (const Command& c : out) s.submit(c);
                s.tick();
            }
            const Vec3 p1 = s.primary_actor()->position;
            float px0 = 0, py0 = 0, px1 = 0, py1 = 0, d = 0;
            s.room().projection.project(p0, px0, py0, d);
            s.room().projection.project(p1, px1, py1, d);
            const float dx = px1 - px0, dy = py1 - py0;
            const float along = dx * w.x + dy * w.y, across = std::fabs(dx * w.y) + std::fabs(dy * w.x);
            std::printf("     %-12s %c: im Bild %.0f, %.0f, Kamera rechts %.2f, %.2f\n", room, w.key, dx, dy,
                        s.room().projection.right.x, s.room().projection.right.z);
            check(along > 5 && along > across,
                  std::string(1, w.key) + fmt(": im Bild %.0f Pixel in Tastenrichtung, %.0f quer", along, across));
        }
    }
    f.key_down['W'] = false;
    out.clear();
    const int32_t g = a.spawn(200);
    point_at(a.s, f, a.s.actor(g)->position);
    f.ui.key_pressed['J'] = true;
    out.clear();
    in.update(f, a.s, out);
    check(in.target() == g, "Ziel automatisch: der Grunt in Richtung des Mauszeigers");
    bool slash = false;
    for (const Command& c : out)
        slash |= c.kind == Command::Kind::Action && c.action == Command::Action::Slash && c.target_actor == g;
    check(slash, "J: schneller Hieb auf das Ziel");
    a.cs->set_fixed_rolls(true);
    for (const Command& c : out) a.s.submit(c);
    a.run(30);
    check(a.s.actor(g)->hp < a.s.actor(g)->hp_max, "modern: Treffer am Grunt");
}

namespace {

// The right button raises the shield as long as it is down, but not when a menu or a portrait took the press.
void check_right_button(ModernInput& modern, const GameSession& s, InputFrame f, int32_t target) {
    f.ctrl = true;
    f.ui.right_down = f.ui.right_pressed = true;
    std::vector<Command> out;
    int shields = 0;
    for (int i = 0; i < 10; ++i) {
        out.clear();
        modern.update(f, s, out);
        shields += strikes_at(out, Command::Action::Shield, target);
        f.ui.right_pressed = false;
    }
    check(shields == 10, fmt("right button held: the shield in %.0f of 10 pictures", shields));
    f.ui.right_down = false;
    out.clear();
    modern.update(f, s, out);
    check(!find_command(out, Command::Kind::Action), "released: no shield and no dodge");
    f.ctrl = false;
    f.ui.right_down = true;
    out.clear();
    modern.update(f, s, out);
    check(!find_command(out, Command::Kind::Action), "a press that a menu took raises no shield");
    f.ui.right_down = false;
}

void check_click_on_a_figure(ModernInput& modern, const GameData& data) {
    GameSession village(data);
    village.start_in("verdante/burntedg");
    int32_t who = 0;
    for (const auto& kv : village.actors())
        if (kv.second.id == "NMAYOR") who = kv.first;
    check(who && village.can_talk(who), "the mayor of verdante/burntedg can be talked to");
    if (!who) return;
    InputFrame f;
    point_at(village, f, village.actor(who)->position + Vec3{0, 100, 0});
    const std::vector<Command> out = left_click(modern, village, f);
    const Command* talk = find_command(out, Command::Kind::Talk);
    check(talk && talk->target_actor == who && !find_command(out, Command::Kind::Action),
          "a click on the mayor talks to him and does not strike");
}

}  // namespace

// Modern controls: the left button strikes at the enemy under or towards the pointer, the right one holds the shield.
SILVER_TEST_DATA(combat_input_modern_mouse) {
    const GameData data(game_dir);
    Arena a(data);
    ModernInput modern;
    InputFrame f;
    point_at(a.s, f, ahead(a.david(), 150));
    std::vector<Command> out = left_click(modern, a.s, f);
    const Command* blow = find_command(out, Command::Kind::Action);
    check(blow && strikes_at(out, Command::Action::Slash, 0) && blow->has_point,
          "no enemy: a slash at the floor under the pointer");
    check(!find_command(out, Command::Kind::MoveTo), "a click on the floor does not walk");

    const int32_t close_foe = a.spawn(200, 60), distant_foe = a.spawn(350, -60);
    const Vec3 chest{0, 120, 0};
    point_at(a.s, f, a.s.actor(distant_foe)->position + chest);
    out = left_click(modern, a.s, f);
    check(strikes_at(out, Command::Action::Slash, distant_foe) && modern.hover().kind == Hover::Kind::Enemy,
          "click on an enemy: slash at him, not at the nearer one");
    for (const int32_t want : {close_foe, distant_foe}) {
        const Vec3 to = a.s.actor(want)->position - a.david().position;
        point_at(a.s, f, a.david().position + to * 0.25f);
        check(strikes_at(left_click(modern, a.s, f), Command::Action::Slash, want),
              fmt("click towards enemy %.0f, not on him: slash at him", want));
    }
    f.ui.key_pressed['T'] = true;
    out.clear();
    modern.update(f, a.s, out);
    f.ui.key_pressed['T'] = false;
    check(modern.target() == close_foe && strikes_at(left_click(modern, a.s, f), Command::Action::Slash, close_foe),
          "T chooses the other enemy, the click keeps to him");
    point_at(a.s, f, a.s.actor(distant_foe)->position + chest);
    check(strikes_at(left_click(modern, a.s, f), Command::Action::Slash, distant_foe),
          "a click on an enemy ends that choice");

    check_right_button(modern, a.s, f, distant_foe);

    f.ui.key_pressed[0x75] = true;
    out.clear();
    modern.update(f, a.s, out);
    f.ui.key_pressed[0x75] = false;
    const Command* shots = find_command(out, Command::Kind::SetShots);
    check(shots && shots->shots == 3, "F6 sets three shots");

    ClassicInput classic;
    point_at(a.s, f, ahead(a.david(), 150));
    out = left_click(classic, a.s, f);
    check(find_command(out, Command::Kind::MoveTo) && !find_command(out, Command::Kind::Action),
          "classic: the same click walks");

    a.cs->equip(a.david().handle, 10);  // short bow
    check(a.cs->can_shoot(a.david().handle), "David holds a bow");
    point_at(a.s, f, a.s.actor(distant_foe)->position + chest);
    check(strikes_at(left_click(modern, a.s, f), Command::Action::Ranged, distant_foe), "with a bow the click shoots");
    check_click_on_a_figure(modern, data);
}

// Modern controls: a click on an open door leaves the room. Enemies shut the doors, then the click is a blow.
SILVER_TEST_DATA(combat_input_modern_door) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/davhouse", -1, 2);
    for (int i = 0; i < 5; ++i) s.tick();
    constexpr int kHouse = 2;
    const RoomExit* door = s.room().exit(kHouse);
    check(door && !s.exit_blocked(kHouse), "verdante/davhouse: the door of the house is open");
    if (!door) return;
    InputFrame f;
    point_at(s, f, door->center);
    ModernInput modern;
    std::vector<Command> out = left_click(modern, s, f);
    const Command* leave = find_command(out, Command::Kind::UseExit);
    check(leave && leave->exit == kHouse && !leave->run && !find_command(out, Command::Kind::Action),
          "a click on the door leaves and does not strike");
    check(modern.hover().kind == Hover::Kind::Exit, "the pointer shows the door");
    out = left_click(modern, s, f);
    leave = find_command(out, Command::Kind::UseExit);
    check(leave && leave->run, "a double click runs");

    const int32_t guard = s.combat()->spawn_enemy(kGrunt, 0, ahead(*s.primary_actor(), 150), 0);
    s.tick();
    check(s.exit_blocked(kHouse), "an enemy in the room shuts the door");
    out = left_click(modern, s, f);
    check(strikes_at(out, Command::Action::Slash, guard) && !find_command(out, Command::Kind::UseExit),
          "a click on the shut door behind him strikes the enemy");

    const Arena empty(data);
    point_at(empty.s, f, empty.s.room().exits.front().center);
    out = left_click(modern, empty.s, f);
    check(modern.hover().kind == Hover::Kind::ExitBlocked && !find_command(out, Command::Kind::Action),
          "a shut door without an enemy near: no blow");
}

// Trefferzeitpunkt: im Bild hit_from (Wort 5) ist die Waffenhand weiter vorn als zu Beginn der Animation (Beleg für
// die Deutung von Wort 5 als Trefferbild, gemessen an Davids Schwertangriffen).
SILVER_TEST_DATA(combat_hit_frame) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea");
    const CharacterInfo* dc = s.combat()->database()->character("david");
    const std::vector<uint8_t> mb = read_file(data.path(dc->model));
    const Model m = parse_model({mb.data(), mb.size()});
    int ok = 0, total = 0;
    for (const AnimEntry& e : dc->anims.attack) {
        if (e.group != 2 || e.file.empty() || e.attack.hit_from <= 0) continue;
        if (e.slot != 0 && e.slot != 10 && e.slot != 12 && e.slot != 14) continue;
        const std::vector<uint8_t> ab = read_file(data.path(e.file));
        const Animation an = parse_animation({ab.data(), ab.size()});
        if (an.other_layout) continue;
        auto reach = [&](float frame) {
            std::vector<AnimSample> smp = sample_animation(an, m.nodes.size(), frame);
            if (!smp.empty()) smp[0].pos[0] = smp[0].pos[2] = smp[0].pos_first[0] = smp[0].pos_first[2] = 0;
            const Pose p = model_anim_pose(m, smp);
            const Mat4& w = p[19];                                  // Schwerthand (docs/module-szene.md)
            return std::sqrt(w.m[3] * w.m[3] + w.m[11] * w.m[11]);  // waagrechter Abstand von der Körperachse
        };
        const float r0 = reach(0), rh = reach(float(e.attack.hit_from));
        std::printf("     %-10s Bild 0: Hand %.0f, Bild %d: Hand %.0f\n", e.name.c_str(), r0, e.attack.hit_from, rh);
        ++total;
        if (rh > r0) ++ok;
    }
    check(total == 4 && ok == total,
          fmt("%.0f von %.0f Angriffen: Hand im Trefferbild weiter draußen als zu Beginn", ok, total));
}

// A left swing goes to the hero's left: on screen, where the blade sweeps past his front, and in the foe it hits.
SILVER_TEST_DATA(combat_swing_side) {
    const GameData data(game_dir);
    struct Swing {
        int slot;
        Command::Action action;
        float side;  // -1 left, 1 right
    };
    for (const Swing& swing : {Swing{12, Command::Action::SwipeLeft, -1}, Swing{14, Command::Action::SwipeRight, 1}}) {
        Arena a(data);
        const CharacterInfo* david = a.cs->database()->character("david");
        const std::vector<uint8_t> model_file = read_file(data.path(david->model));
        const Model model = parse_model({model_file.data(), model_file.size()});
        // The hero looks away from the camera, so his left is left on screen.
        const CameraProjection& camera = a.s.room().projection;
        const float yaw = std::atan2(camera.forward.x, camera.forward.z) * 180.0f / 3.14159265f;
        const Mat4 to_world = RoomScene::actor_to_world(a.david().position, yaw);
        for (const AnimEntry& e : david->anims.attack) {
            if (e.group != 2 || e.slot != swing.slot) continue;
            const std::vector<uint8_t> anim_file = read_file(data.path(e.file));
            const Animation anim = parse_animation({anim_file.data(), anim_file.size()});
            auto tip = [&](int frame) {  // blade tip in the axes of the figure, daveswrd.chr is 176 long
                std::vector<AnimSample> samples = sample_animation(anim, model.nodes.size(), float(frame));
                samples[0].pos[0] = samples[0].pos[2] = samples[0].pos_first[0] = samples[0].pos_first[2] = 0;
                return model_anim_pose(model, samples)[19].transform({0, 0, 176});
            };
            int front = 2;
            for (int f = 2; f + 2 <= int(anim.last_frame); ++f)
                if (tip(f).z > tip(front).z) front = f;
            auto screen_x = [&](const Vec3& p) {
                float x = 0, y = 0, depth = 0;
                camera.project(to_world.transform(p), x, y, depth);
                return x;
            };
            const float middle = screen_x({0, 0, 0});
            const float from = screen_x(tip(front - 2)) - middle, to = screen_x(tip(front + 2)) - middle;
            check(from * swing.side < 0 && to * swing.side > 0,
                  e.name + fmt(": blade passes the front in frame %.0f, on screen from %.0f to %.0f", front, from, to));
        }
        for (const float side : {-1.0f, 1.0f}) {
            Arena b(data);
            b.cs->set_fixed_rolls(true);
            const int32_t foe = b.spawn(180, 80 * side);
            check(foe != 0, "foe placed");
            if (!foe) continue;
            const int hp = b.s.actor(foe)->hp;
            b.s.submit(Command::act(swing.action, 0));
            b.run(40);
            check((b.s.actor(foe)->hp < hp) == (side == swing.side),
                  fmt("swing to side %.0f, foe on side %.0f: only the same side is hit", swing.side, side));
        }
    }
}

namespace {

// Spieler für den Übungskampf: liest die Hinweise SYSTEM/<übung> (start_dialog) und antwortet mit der verlangten
// Aktion, sobald der Hinweis zu Ende ist; im Kampf schlägt David den nächsten Gegner. Die Dialoge laufen echt
// (DialogRunner: Zeilen mit Sprachdauer, BREAKn, Eingabe gesperrt); der Spieler klickt jede Zeile nach einer kurzen
// Lesezeit weiter (Command::DialogNext) und beantwortet Fragen mit Ja. Ereignisnamen kommen in der Schreibung der ENG
// ("S_DVDHUR"), verglichen wird ohne Groß-/Kleinschreibung.
std::string lower(std::string v) {
    for (char& c : v) c = char(std::tolower(static_cast<unsigned char>(c)));
    return v;
}

class TrainingDialogs : public DialogSink {
public:
    std::vector<std::string> log;
    std::string pending;
    void dialog_started(const std::string& event, const std::string& trigger, const std::string& /*topic*/) override {
        const std::string e = lower(event), t = lower(trigger);
        log.push_back(e == "system" ? "system:" + t : e);
        if (e == "system") pending = t;
    }
};

// Lesezeit je Zeile, bevor der Test-Spieler weiterklickt (eigene Wahl, 0,5 s).
constexpr int kReadTicks = 10;

void drive_dialog(GameSession& s) {
    const DialogRunner& d = s.dialog();
    if (d.phase() == DialogPhase::Line && s.ticks() - d.line_start() >= kReadTicks)
        s.submit(Command::simple(Command::Kind::DialogNext));
    else if (d.phase() == DialogPhase::Question)
        s.submit(Command::dialog_answer(true));
}

struct TrainingResult {
    int64_t ticks = 0;
    uint64_t hash = 0;
    int room_state = 0;
    bool exit0_open = false, exit1_blocked = false;
    std::vector<std::string> dialogs;
    int david_hits = 0, grandad_hits = 0;
    bool party_dead = false;
    int deaths = 0;
};

// Ein Takt des Test-Spielers im Übungskampf (act2): Hinweise beantworten, Schild halten, im Kampf schlagen.
void training_step(GameSession& s, TrainingDialogs& dlg, int& shield_ticks, int i) {
    CombatSystem* cs = s.combat();
    const Actor* d = s.primary_actor();
    drive_dialog(s);
    if (!d || s.dialog().blocks_input()) return;  // während eines Dialogs nimmt der Kern keine Handlung an
    if (!dlg.pending.empty()) {
        const std::string p = dlg.pending;
        Command::Action a = Command::Action::None;
        if (p == "attack")
            a = Command::Action::Slash;
        else if (p == "lunge")
            a = Command::Action::Lunge;
        else if (p == "swipe_r")
            a = Command::Action::SwipeRight;
        else if (p == "swipe_l")
            a = Command::Action::SwipeLeft;
        else if (p == "turn")
            a = Command::Action::Backslash;
        else if (p == "dodge")
            a = Command::Action::Dodge;
        else if (p == "shield")
            shield_ticks = 20;
        if (a != Command::Action::None && cs->fighter(d->handle)->phase == Phase::Idle) {
            s.submit(Command::act(a, 0));
            dlg.pending.clear();
        } else if (p == "shield" || a == Command::Action::None) {
            dlg.pending.clear();
        }
    }
    if (shield_ticks > 0) {
        s.submit(Command::act(Command::Action::Shield, 0));
        --shield_ticks;
    }
    // Kampf: nächster Feind, Klick auf ihn (außer Reichweite läuft David hin).
    const int32_t foe = cs->nearest_hostile(d->handle, 3000, 0);
    if (foe && dlg.pending.empty() && cs->fighter(d->handle)->phase == Phase::Idle && i % 4 == 0 &&
        s.input_system() != 2)
        s.submit(Command::act(Command::Action::Slash, foe));
}

// act1 und der Gang ins Haus: bis David nach dem Gespräch mit dem Großvater (s_dvdhur) ins Haus geht und zurück.
void training_act1(GameSession& s, TrainingDialogs& dlg) {
    auto step = [&]() {
        drive_dialog(s);
        s.tick();
    };
    auto talked = [&]() { return std::find(dlg.log.begin(), dlg.log.end(), "s_dvdhur") != dlg.log.end(); };
    for (int i = 0; i < 6000 && !(talked() && !s.dialog().active()); ++i) step();
    for (int i = 0; i < 40; ++i) step();
    s.submit(Command::use_exit(2, true));
    for (int i = 0; i < 600 && s.room().name != "verdante/davinner"; ++i) step();
    for (int i = 0; i < 600 && s.room().name != "verdante/davhouse"; ++i) {
        // Die Tür führt erst nach 32 Takten, und während des Gesprächs nimmt der Kern keinen Klick an.
        if (i % 40 == 39 && !s.exit_blocked(0)) s.submit(Command::use_exit(0, true));
        step();
    }
}

TrainingResult run_training(const GameData& data) {
    TrainingDialogs dlg;
    GameSession::Sinks sinks;
    sinks.dialog = &dlg;
    GameSession s(data, sinks);
    s.new_game();
    TrainingResult r;
    // act1: David geht zum Großvater, Gespräch "geh ins Haus und hol dein Schwert"; dann ins Haus (Ausgang 2) und
    // zurück (davinner Ausgang 0): davhouse steht dann auf room_state 2 (act2, Übung).
    training_act1(s, dlg);
    CombatSystem* cs = s.combat();
    const std::string room = "verdante/davhouse";
    std::printf("     nach Haus und zurück: %s, room_state %d, Takt %lld\n", s.room().name.c_str(),
                s.vars().scene_field(room, GameVars::kRoomState), (long long)s.ticks());
    int shield_ticks = 0;
    for (int i = 0; i < 30000; ++i) {
        if (!s.primary_actor()) break;
        training_step(s, dlg, shield_ticks, i);
        s.tick();
        if (s.vars().scene_field(room, GameVars::kRoomState) == 3) {
            r.ticks = s.ticks();
            break;
        }
        if (cs->party_dead()) break;
    }
    // Nach dem Ende noch etwas laufen lassen (Skript setzt die Sperre neu).
    for (int i = 0; i < 5; ++i) s.tick();
    r.room_state = s.vars().scene_field(room, GameVars::kRoomState);
    r.exit0_open = s.room().name == room && !s.exit_blocked(0);
    r.exit1_blocked = s.room().name == room && s.exit_blocked(1);
    r.dialogs = dlg.log;
    r.hash = s.state_hash();
    r.party_dead = cs->party_dead();
    for (const CombatEvent& e : cs->events()) r.deaths += e.kind == CombatEvent::Death ? 1 : 0;
    for (const auto& kv : s.actors())
        if (kv.second.id == "hgrandad.")
            if (const Fighter* f = cs->fighter(kv.first)) r.grandad_hits = f->hits_taken;
    if (const Fighter* f = cs->fighter(s.primary_actor()->handle)) r.david_hits = f->hits_taken;
    return r;
}

bool has(const std::vector<std::string>& v, const std::string& x) {
    return std::find(v.begin(), v.end(), lower(x)) != v.end();
}

}  // namespace

// Der Übungskampf in verdante/davhouse (Handbuch S. 3: der Großvater übt mit David das Schwert) läuft bis zu seinem
// Skriptende: room_state 3, door_restriction_p {1, -1}, Ausgang 0 (nach barabott) offen.
SILVER_TEST_DATA(combat_training_davhouse) {
    GameData data(game_dir);
    TrainingResult r = run_training(data);
    std::string seq;
    for (const std::string& d : r.dialogs) seq += d + " ";
    std::printf("     Dialoge: %s\n", seq.c_str());
    check(has(r.dialogs, "s_dvdhur"), "act1: Großvater schickt David nach dem Schwert (s_dvdhur)");
    check(has(r.dialogs, "E_DvdWel"), "Übung schneller Hieb (28) bestanden: E_DvdWel");
    check(has(r.dialogs, "L_DvdWel"), "Übung Ausfall (29) bestanden: L_DvdWel");
    check(has(r.dialogs, "R_DvdWel"), "Übung Schwung rechts (31) bestanden: R_DvdWel");
    check(has(r.dialogs, "S_DvdWel"), "Übung Schwung links (30) bestanden: S_DvdWel");
    check(has(r.dialogs, "T_DvdWel"), "Übung Drehung (16/17) bestanden: T_DvdWel");
    check(has(r.dialogs, "D_DvdWel"), "Übung Ausweichen (Zustand 26) bestanden: D_DvdWel");
    check(has(r.dialogs, "S_DvdPra"), "Übungskampf beginnt: S_DvdPra");
    check(has(r.dialogs, "N_DvdJen") || has(r.dialogs, "S_DvdJen"),
          fmt("Übungskampf nach 5 Treffern beendet (Großvater %.0f, David %.0f getroffen)", r.grandad_hits,
              r.david_hits));
    check(has(r.dialogs, "grafug"), "Fuge erscheint (grafug)");
    check(!r.party_dead, "David überlebt");
    check(r.deaths == 2,
          fmt("genau die zwei übrigen Grunts fallen (%.0f Tote; in Zwischenszenen greift David nicht an)", r.deaths));
    check(r.room_state == 3, fmt("Skriptende: room_state 3 nach %.0f Takten", double(r.ticks)));
    check(r.exit0_open && r.exit1_blocked, "Ausgang 0 offen, Ausgang 1 weiter gesperrt (door_restriction_p {1, -1})");
    TrainingResult again = run_training(data);
    check(again.ticks == r.ticks && again.hash == r.hash, "zweiter Lauf gleich (deterministisch)");
}

// Ein Kampf mit KI auf beiden Seiten zweimal: gleicher Zustand.
SILVER_TEST_DATA(combat_determinism) {
    GameData data(game_dir);
    uint64_t h[2] = {};
    for (int k = 0; k < 2; ++k) {
        Arena a(data);
        a.s.add_hero("hjug");
        a.spawn(700, 0, false);
        a.spawn(800, 40, false);
        a.run(600);
        h[k] = a.s.state_hash();
    }
    check(h[0] == h[1], "zwei Läufe mit Gegner-KI und Gefährte: gleicher state_hash");
}

// Karte 3479: apocalypse steht beim ersten Tod wieder auf (1 Lebenspunkt, unverwundbar während des Flugs), erst der
// zweite zählt, auch über einen Spielstand.
SILVER_TEST_DATA(combat_apocalypse_second_life) {
    GameData data(game_dir);
    Arena a(data);
    int32_t type = -1;
    for (const EnemyType& e : a.cs->database()->enemies)
        if (e.ai_kind == 19) type = e.id;
    const int32_t h = a.cs->spawn_enemy(type, 0, ahead(a.david(), 300), 0);
    check(h != 0, "apocalypse angelegt");
    if (!h) return;
    DamageInfo d;
    d.amount = 100000;
    a.cs->take_damage(h, d);
    check(!a.s.actor(h)->dead && a.s.actor(h)->hp == 1, "erster Tod: 1 Lebenspunkt");
    check(a.cs->intro_running() && a.cs->take_damage(h, d).dealt == 0, "im Flug unverwundbar");
    bool flew = false;
    for (int i = 0; i < 2000 && a.cs->intro_running(); ++i)
        a.s.tick(), flew = flew || a.s.actor(h)->anim.find("apocfly") != std::string::npos;
    check(flew, "fliegt im Bild apocfly");
    int32_t after = 0;
    const int32_t ask[] = {h, 2};
    a.cs->script_call(101, ask, 2, after);
    check(!a.cs->intro_running() && (after == 19 || after == 20), "schießt wieder, aus der Luft");
    GameSession l(data);
    const std::vector<uint8_t> save = save_session(a.s);
    load_session(l, {save.data(), save.size()});
    l.combat()->take_damage(h, d);
    check(l.actor(h) && l.actor(h)->dead, "zweiter Tod zählt, auch nach dem Laden");
}

// dragade: fn_1(x, 4) hält ihn, fn_2 lässt ihn aus 1200 Höhe herabsteigen (600 Takte), danach führt der Spieler;
// get_char_state_value meldet unterwegs den Zustand der Exe, spires/window wartet auf 4.
SILVER_TEST_DATA(combat_dragade_descends) {
    GameData data(game_dir);
    Arena a(data);
    const int32_t h = a.cs->spawn_enemy(208, 0, ahead(a.david(), 300), 0);
    check(h != 0, "dragade angelegt");
    if (!h) return;
    const float ground = a.s.actor(h)->position.y;
    int32_t r = 0;
    const int32_t hold[] = {h, 4}, release[] = {h}, ask[] = {h, 2};
    a.cs->script_call(1, hold, 2, r);
    check(!a.cs->fighter(h)->ai, "fn_1(x, 4) hält ihn");
    a.cs->script_call(2, release, 1, r);
    a.run(2);
    check(a.s.actor(h)->position.y > ground + 1190,
          fmt("hoch oben (%.0f über dem Boden)", a.s.actor(h)->position.y - ground));
    std::vector<int32_t> states;
    int ticks = 2;
    for (; ticks < 3000 && a.cs->intro_running(); ++ticks) {
        a.run(1);
        a.cs->script_call(101, ask, 2, r);
        if (states.empty() || states.back() != r) states.push_back(r);
    }
    check(ticks > 600 && !a.cs->intro_running(), fmt("Auftritt nach %.0f Takten vorbei", ticks));
    check(std::find(states.begin(), states.end(), 4) != states.end(), "Zustand 4 gemeldet");
    check(std::fabs(a.s.actor(h)->position.y - ground) < 1, "wieder unten");
    int32_t after = 0;
    a.cs->script_call(101, ask, 2, after);
    check(a.s.input_system() == 1 && after == 24, "Spieler führt, danach 200 Takte Pause (Zustand 24)");
}

// 209: ein Geschoss jenseits der Schwelle; 287: Kamerafahrt mit festem Tempo, bis das Ziel im Fenster liegt.
SILVER_TEST_DATA(combat_projectile_line_and_pan) {
    GameData data(game_dir);
    Arena a(data);
    GameApiImpl api(a.s);
    const Vec3 p = a.david().position;
    // Ein Aufruf wie aus einem Raumskript: function(Adresse der Datenwörter, rest...).
    auto call = [&](uint32_t function, std::vector<int32_t> words, const std::vector<int32_t>& rest) {
        const uint32_t out = uint32_t(words.size());
        words.push_back(0);
        ScriptOperand fn;
        fn.kind = ScriptOperandKind::Call;
        fn.value = function;
        ScriptExpr address;
        address.items.resize(1);
        address.items[0].kind = ScriptItemKind::Operand;
        address.items[0].operand.kind = ScriptOperandKind::AddrOf;
        fn.args.push_back(address);
        for (int32_t v : rest) {
            ScriptExpr e;
            e.items.resize(1);
            e.items[0].kind = ScriptItemKind::Int;
            e.items[0].value = v;
            fn.args.push_back(e);
        }
        ScriptStmt st;
        st.kind = ScriptStmtKind::Assign;
        st.assign = ScriptAssignOp::Set;
        st.target.kind = ScriptOperandKind::Var;
        st.target.value = out;
        st.expr.items.resize(1);
        st.expr.items[0].kind = ScriptItemKind::Operand;
        st.expr.items[0].operand = fn;
        ScriptFile f;
        f.scripts.resize(1);
        f.scripts[0].body.push_back(st);
        f.data.resize(words.size() * 4);
        std::memcpy(f.data.data(), words.data(), f.data.size());
        ScriptVm vm(api, a.s.vars());
        vm.load(f, a.s.room().name, a.s.room().zone);
        vm.run(0);
        return vm.data_var(out);
    };
    auto beyond = [&](float dx) {  // Schwelle quer vor oder hinter David
        return call(209, {int32_t(p.x + dx), 0, int32_t(p.z - 1000), int32_t(p.x + dx), 0, int32_t(p.z + 1000)}, {});
    };
    check(beyond(-3000) + beyond(3000) == 0, "ohne Geschoss 0");
    const int32_t foe = a.spawn(900);
    a.s.magic().cast_scripted(a.david().handle, foe, 0, 0);
    for (int i = 0; i < 60 && a.s.magic().projectiles().empty(); ++i) a.s.tick();
    check(!a.s.magic().projectiles().empty(), "Geschoss unterwegs");
    check(beyond(-3000) + beyond(3000) == 1, "genau auf einer Seite jenseits");

    a.s.set_viewport({160, 120});
    const int x0 = a.s.scroll_x(), y0 = a.s.scroll_y();
    call(287, {int32_t(p.x + 900), int32_t(p.y), int32_t(p.z + 900)}, {65536 * 2});
    check(api.is_not_force_scrolling() == 0, "Fahrt läuft");
    a.run(10);
    const int moved = std::max(std::abs(a.s.scroll_x() - x0), std::abs(a.s.scroll_y() - y0));
    check(moved > 0 && moved <= 20, fmt("2 Pixel je Takt (%.0f in 10 Takten)", moved));
    for (int i = 0; i < 3000 && !api.is_not_force_scrolling(); ++i) a.s.tick();
    check(api.is_not_force_scrolling() == 1, "Fahrt endet");
    // 288 mit get_char_movement_ptr wie in davhouse: die Kamera fährt zur Figur.
    const int32_t far_foe = a.spawn(900, 90);
    api.fn_288(api.get_char_movement_ptr(far_foe), 65536 * 4);
    check(far_foe != 0 && api.is_not_force_scrolling() == 0, "288 fährt zur Figur");
}

// Flächen im Flug eines Geschosses (Exe 0x492930): nur von vorn, die nächste gewinnt, offene Türen lassen durch.
SILVER_TEST(combat_shot_faces) {
    // Zwei Quadrate quer zur Flugrichtung +z, Normalen nach -z: eine Wand bei z 100, eine Klickfläche 19 bei z 50.
    RoomGeometry g;
    auto quad = [&g](float z, uint32_t flags) {
        RoomFace f;
        f.first_index = uint32_t(g.indices.size());
        f.vertex_count = 4;
        f.flags = flags;
        f.plane_d = z;  // n . p + d = 0 mit n = (0, 0, -1)
        f.min[0] = -50, f.max[0] = 50, f.min[1] = -50, f.max[1] = 50, f.min[2] = f.max[2] = z;
        for (const Vec3& v : {Vec3{-50, -50, z}, Vec3{50, -50, z}, Vec3{50, 50, z}, Vec3{-50, 50, z}}) {
            g.indices.push_back(uint16_t(g.vertices.size()));
            g.vertices.push_back(v);
        }
        g.faces.push_back(f);
    };
    quad(100, 2);
    quad(50, 4 | (19u << 8));
    const std::vector<Vec3> normals = {{0, 0, -1}};
    const auto open = [](int) { return false; };
    ShotHit h = shot_hit(g, normals, {0, 0, 0}, {0, 0, 200}, open);
    check(h.hit && h.kind == 19 && std::fabs(h.at.z - 50) < 0.01f, "von vorn: die nächste Fläche, Art 19");
    check(!shot_hit(g, normals, {0, 0, 200}, {0, 0, 0}, open).hit, "von hinten: kein Treffer");
    check(!shot_hit(g, normals, {0, 0, 0}, {0, 0, 40}, open).hit, "zu kurz");
    check(!shot_hit(g, normals, {80, 0, 0}, {80, 0, 200}, open).hit, "daneben");
    g.faces[1].flags = 3 | (1u << 8) | (2u << 24);  // Türfläche von Ausgang 2
    h = shot_hit(g, normals, {0, 0, 0}, {0, 0, 200}, open);
    check(h.hit && std::fabs(h.at.z - 100) < 0.01f, "offene Tür: weiter bis zur Wand");
    h = shot_hit(g, normals, {0, 0, 0}, {0, 0, 200}, [](int exit) { return exit == 2; });
    check(h.hit && std::fabs(h.at.z - 50) < 0.01f, "verschlossene Tür: dort ist Schluss");

    // Bogenschuss (0x4747d0): mit der Steigung und der Gravitation je Takt kommt der Kurzbogen am Ziel vorbei.
    const ShotKind* bow = shot_kind(36);
    check(bow && bow->kind == 3 && bow->arc && bow->speed == 45, "Wort 13 = 36: Geschossart 3, Bogenbahn");
    if (!bow) return;
    Vec3 pos{0, 150, 0}, vel = shot_velocity(*bow, pos, {0, 120, 900});
    float best = 1e9f;
    for (int t = 0; t < 60; ++t) {
        const Vec3 before = pos;
        vel.y -= 0.5f;
        pos = pos + vel;
        if (before.z <= 900 && pos.z >= 900)
            best = std::fabs(before.y + (pos.y - before.y) * (900 - before.z) / (pos.z - before.z) - 120);
    }
    check(best < 20, fmt("Pfeil kreuzt das Ziel in 900 Entfernung (%.1f daneben)", best));
}

// Ein Pfeil fliegt (Exe 0x475eb0, 0x4770e0): der Schaden kommt erst mit dem Geschoss an, auch aus dem Spielstand.
SILVER_TEST_DATA(combat_arrow_flies) {
    GameData data(game_dir);
    Arena a(data);
    const int32_t david = a.david().handle;
    const int32_t g = a.spawn(900);
    a.cs->equip(david, 10);  // Kurzbogen
    a.s.tick();
    const int hp = a.s.actor(g)->hp;
    a.s.submit(Command::act(Command::Action::Ranged, g));
    for (int i = 0; i < 90 && a.cs->shots().empty(); ++i) a.s.tick();
    check(a.cs->shots().size() == 1, "beim Abschuss fliegt ein Pfeil");
    if (a.cs->shots().empty()) return;
    check(a.s.actor(g)->hp == hp, "beim Abschuss noch kein Schaden");
    const std::vector<uint8_t> flying = save_session(a.s);
    const Vec3 start = a.cs->shots().front().pos;
    int t = 0;
    for (; t < 90 && !a.cs->shots().empty(); ++t) a.s.tick();
    check(t >= 10, fmt("Flug über 900 Einheiten dauert %.0f Takte", t));
    check(a.s.actor(g)->hp < hp, fmt("der Pfeil trifft den Grunt (%.0f Schaden)", hp - a.s.actor(g)->hp));
    load_session(a.s, {flying.data(), flying.size()});
    check(a.cs->shots().size() == 1 && a.cs->shots().front().pos.x == start.x, "Spielstand: der Pfeil fliegt noch");
    for (int i = 0; i < 90 && !a.cs->shots().empty(); ++i) a.s.tick();
    check(a.s.actor(g)->hp < hp, "nach dem Laden trifft er ebenso");
}

// Alle Zielflächen (Art 18 bis 25) der Spieldaten: von der Seite ihrer Normale her ist jede die erste Fläche, die
// ein Geschoss trifft, von hinten keine.
SILVER_TEST_DATA(combat_target_zones) {
    GameData data(game_dir);
    const LevelTable levels = load_level_table(data);
    int total = 0, front = 0, back = 0;
    for (const LevelZone& zone : levels.zones)
        for (const LevelRoom& room : zone.rooms) {
            const std::string name = zone.folder + "/" + room.folder;
            if (!file_exists(data.room_variant_pak(name, 0))) continue;
            const std::unique_ptr<Room> r = load_room(data, levels, name, 0);
            const RoomGeometry& g = r->data.geometry;
            for (const RoomFace& f : g.faces) {
                const int kind = int((f.flags >> 8) & 0xff);
                if ((f.flags & 0xff) != 4 || kind < 18 || kind > 25) continue;
                Vec3 c;
                for (uint16_t i = 0; i < f.vertex_count; ++i)
                    c = c + g.vertices[g.indices[f.first_index + i]] * (1.0f / float(f.vertex_count));
                const Vec3 n = r->walk.plane_normals[f.group];
                const auto open = [](int) { return false; };
                const ShotHit h = shot_hit(g, r->walk.plane_normals, c + n * 100.0f, c - n * 20.0f, open);
                const ShotHit r2 = shot_hit(g, r->walk.plane_normals, c - n * 20.0f, c + n * 20.0f, open);
                ++total;
                front += h.hit && h.kind == kind;
                back += r2.hit && r2.kind == kind;
            }
        }
    check(total == 21 && front == total && back == 0,
          fmt("%.0f Zielflächen, %.0f von vorn getroffen, %.0f von hinten", total, front, back));
}

// Verhaltensart 14 (Karte 3583, Exe 0x469ea0): der Erdflayer in palace/s_room_1 bekommt acht Plätze und springt vor
// David auf den entferntesten, unterwegs unverwundbar, auch über einen Spielstand. Silver bekommt keine Plätze.
SILVER_TEST_DATA(combat_teleporting_flayer) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("palace/s_room_1", -1, -1);
    CombatSystem* cs = s.combat();
    int32_t h = 0;
    for (int i = 0; i < 300 && !h; ++i) {
        s.tick();
        for (const auto& kv : s.actors())
            if (cs->fighter(kv.first) && cs->fighter(kv.first)->enemy_type == 170) h = kv.first;
    }
    check(h != 0, "Erdflayer erscheint");
    if (!h) return;
    const std::vector<Vec3> points = cs->fighter(h)->tele_points;
    check(points.size() == 8, fmt("8 Plätze aus 262 (%.0f)", double(points.size())));
    if (points.empty()) return;
    int32_t r = 0;
    cs->script_call(2, &h, 1, r);  // fn_2: sucht im ganzen Raum
    int t = 0;
    for (; t < 3000 && cs->fighter(h)->tele_state != 7; ++t) {
        cs->heal(s.primary_actor()->handle, 999);
        s.tick();
    }
    check(cs->fighter(h)->tele_state == 7, fmt("springt nach %.0f Takten", t));
    if (cs->fighter(h)->tele_state != 7) return;
    DamageInfo d;
    d.amount = 100000;
    check(cs->take_damage(h, d).dealt == 0, "im Sprung unverwundbar");
    const Vec3 to = cs->fighter(h)->tele_to, hero = s.primary_actor()->position;
    bool farthest = true;
    for (const Vec3& p : points) farthest = farthest && dist_xz(p, hero) <= dist_xz(to, hero) + 60;
    check(farthest, "der Platz am weitesten von David");
    const std::vector<uint8_t> save = save_session(s);
    GameSession l(data);
    load_session(l, {save.data(), save.size()});
    check(l.combat()->fighter(h) && l.combat()->fighter(h)->tele_state == 7 &&
              l.combat()->fighter(h)->tele_points.size() == 8,
          "Spielstand mitten im Sprung");
    for (t = 0; t < 200 && cs->fighter(h)->tele_state != 3; ++t) s.tick(), l.tick();
    check(cs->fighter(h)->tele_state == 3 && dist_xz(s.actor(h)->position, to) < 80 && t > 10,
          fmt("steht nach %.0f Takten am neuen Platz", t));
    check(l.actor(h) && dist_xz(l.actor(h)->position, to) < 80, "nach dem Laden ebenso");

    // Silver (Vorlage 159, auch Art 14) bekommt in seinen Räumen keine Plätze: kein 262 in den Skripten, kein Feld 1
    // in der Vorlage. Seine Sprünge macht das Raumskript.
    auto calls_262 = [&](const std::string& room) {
        const std::vector<uint8_t> file = read_file(data.path("levels/" + room + ".sct"));
        int n = 0;
        visit_script_calls(parse_script({file.data(), file.size()}),
                           [&](const ScriptCallRef& c) { n += c.function == 262; });
        return n;
    };
    check(calls_262("palace/s_room_1/s_room_1") > 0, "Gegenprobe: s_room_1 ruft 262");
    check(calls_262("palace/s_throne/s_throne") == 0 && calls_262("palace/nether/nether") == 0,
          "s_throne und nether rufen 262 nicht");
    const EnemyType* silver = cs->database()->enemy(159);
    check(silver && silver->template_name == "fsilver" && silver->ai_kind == 14, "fsilver hat Art 14");
    bool list = false;
    for (size_t i = 2; silver && i + 1 < silver->ai.size() && silver->ai[i] != -1; i += 2)
        list = list || silver->ai[i] == 1;
    check(!list, "seine Vorlage setzt keine Platzliste");
}

// Element-Masken (Exe 0x4bb3a0): die Regel selbst, die Masken aus den Figurenskripten und ein Treffer im Spiel.
SILVER_TEST_DATA(combat_element_masks) {
    const rules::ElementMasks m{2, 8, 1, 16};
    check(rules::element_damage(m, 8, 50, false, false) == -50, "heilt");
    check(rules::element_damage(m, 2, 50, false, false) == 0, "immun");
    check(rules::element_damage(m, 1, 50, false, false) == 90, "mal 1,81");
    check(rules::element_damage(m, 16, 50, false, false) == 11, "mal 0,22");
    check(rules::element_damage(m, 16, 3, false, false) == 1, "mindestens 1");
    check(rules::element_damage(m, 0, 50, false, false) == 50, "ohne Element unverändert");
    check(rules::element_damage({0, 0, 0, 0x100}, 0x20000, 50, true, false) == 11, "Pfeil gegen Maske in 0xff00");
    check(rules::element_damage({0, 0, 0x100, 0}, 0, 50, false, true) == 90, "Spezialangriff gegen Schwäche");

    GameData data(game_dir);
    Arena a(data);
    // dragade (Typ 208): immun gegen Steine und Pfeile, Kugeln gedämpft; aus chars/dragade/dragade.sct.
    const int32_t h = a.cs->spawn_enemy(208, 0, ahead(a.david(), 300), 0);
    check(h != 0, "dragade angelegt");
    if (!h) return;
    const GameVars& v = a.s.vars();
    check(v.object_field(h, GameVars::kCharacterStats, 108) == 458752 &&
              v.object_field(h, GameVars::kCharacterStats, 116) == 8388608 &&
              v.object_field(h, GameVars::kCharacterStats, 168) == 255,
          "Masken aus dem Figurenskript");
    const int hp = a.s.actor(h)->hp;
    DamageInfo d;
    d.amount = 100;
    d.element = 0x20000;  // Pfeil
    check(a.cs->take_damage(h, d).dealt == 0 && a.s.actor(h)->hp == hp, "Pfeil richtet nichts aus");
    d.element = 1;  // Feuer
    check(a.cs->take_damage(h, d).dealt == 22, "Feuer gedämpft");
    const ItemInfo* sword = a.cs->database()->item(16);
    check(sword && sword->element == 0x200000, "das Kurzschwert ist eine Klinge (0x200000)");
}

// Rend (KI-Art 18, Exe 0x464c90) in lmetalon/blacjohn: Auftritt, Element-Masken, Ansturm mit Betäubung, Spucker und
// Mondminen. David bleibt stehen und hat dafür viele Lebenspunkte. Zustände wie in der Exe (101 mit Feld 2).
SILVER_TEST_DATA(combat_rend) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("lmetalon/blacjohn", -1, 1);
    CombatSystem* cs = s.combat();
    s.tick();
    int32_t h = 0;
    for (const auto& kv : s.actors())
        if (cs->fighter(kv.first) && cs->fighter(kv.first)->enemy_type == 121) h = kv.first;
    check(h != 0, "Rend steht im Raum");
    if (!h) return;
    const int32_t ask[] = {h, 2};
    auto state = [&] {
        int32_t r = -1;
        cs->script_call(101, ask, 2, r);
        return r;
    };
    auto mask = [&](uint32_t offset) { return uint32_t(s.vars().object_field(h, GameVars::kCharacterStats, offset)); };
    s.tick();
    check(s.input_system() == 2 && state() == 21, "Auftritt: Eingabesystem 2, wartet");
    check(mask(112) == 0x8008u && mask(168) == 0xffff7ff7u, "Blitz heilt, alles andere ist gedämpft");
    int ticks = 0;
    while (state() == 21 && ticks < 400) s.tick(), ++ticks;
    check(ticks >= 238 && ticks <= 242, fmt("nach 240 Takten geht er los (%.0f)", ticks));
    while (state() == 20 && ticks < 2000) s.tick(), ++ticks;
    check(state() == 1 && s.input_system() == 1, "am Platz: Eingabe an");
    check(dist_xz(s.actor(h)->position, {-4946, -436, -883}) < 150,
          fmt("steht bei 0x6b8850 (%.0f daneben)", dist_xz(s.actor(h)->position, {-4946, -436, -883})));

    DamageInfo d;
    d.amount = 100;
    d.element = 0x200000;  // Klinge
    const int hp = s.actor(h)->hp;
    check(cs->take_damage(h, d).dealt == 22, "die Klinge zählt 0,22");
    d.element = 8;
    d.amount = 10;
    cs->take_damage(h, d);
    check(s.actor(h)->hp == hp - 12, "Blitz heilt ihn");

    const int32_t david = s.primary_actor()->handle;
    s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    int waited = 0, stun_ticks = 0, spits = 0, last = state();
    bool charged = false, window = false, mine = false, exploded = false;
    std::string seen;
    // David läuft zwischen zwei Verstecken hin und her, damit Rend ihn aus allen Abständen angreift.
    const Vec3 places[] = {{-6465, -436, 895}, {-6718, -436, -2530}};
    for (int i = 0; i < 12000 && !(window && spits && exploded); ++i) {
        if (i % 90 == 0) s.submit(Command::move_to(places[(i / 900) % 2], true));
        s.tick();
        const int now = state();
        if (now == 1) ++waited;
        if (now != last) seen += std::to_string(now) + " ";
        if (now == 13 && last != 13) ++spits;
        charged = charged || now == 9;
        if (now == 10) {
            if (++stun_ticks == 100 && !window) {
                window = true;
                check(true, "die erste Betäubung hält mindestens 100 Takte (Exe: 90 mal 1,25)");
                check(mask(116) == 0xffff7ff7u && mask(168) == 0, "betäubt: alles außer Blitz mal 1,81");
                DamageInfo blade;
                blade.amount = 20;
                blade.element = 0x200000;
                const int before = s.actor(h)->hp;
                check(cs->take_damage(h, blade).dealt == 36, "die Klinge zählt jetzt 1,81");
                s.vars().set_object_field(h, GameVars::kCharacterStats, 28, before);
            }
        } else if (last == 10) {
            check(stun_ticks < 105, "der Treffer ohne Hieb-Code lässt ihn zucken und beendet die Betäubung");
            stun_ticks = 0;
        }
        last = now;
        for (const auto& kv : s.actors())
            if (!exploded && cs->fighter(kv.first) && cs->fighter(kv.first)->enemy_type == 212 && !kv.second.dead &&
                dist_xz(kv.second.position, s.actor(david)->position) < 100) {
                mine = true;
                const int before = s.actor(david)->hp;
                DamageInfo hit;
                hit.amount = 10;
                hit.element = 0x200000;
                cs->take_damage(kv.first, hit);
                exploded = s.actor(david)->hp < before;
                check(exploded, "die erschlagene Mine explodiert und trifft David");
                break;
            }
    }
    check(waited >= 355, fmt("wartet erst 360 Takte (%.0f)", waited));
    check(charged, "stürmt an");
    check(window, "läuft gegen den Rand und ist betäubt");
    check(spits > 0, "spuckt");
    check(mine && exploded, "Mondminen erscheinen und kommen zu David");
    std::printf("     Zustände: %.600s\n", seen.c_str());

    GameSession l(data);
    const std::vector<uint8_t> save = save_session(s);
    load_session(l, {save.data(), save.size()});
    int32_t after = -1;
    l.combat()->script_call(101, ask, 2, after);
    check(after == state(), "Zustand überlebt den Spielstand");
}

// Eisdrache (Exe 0x4589c0) in winter/palace33: der Auftritt vereist den Gefährten, danach die Schleife aus
// Geschossen, Sprühatem, offenem Fenster und Flügen; Masken und Zustände wie in der Exe.
SILVER_TEST_DATA(combat_ice_dragon) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("winter/palace33", -1, 1);
    CombatSystem* cs = s.combat();
    const int32_t jug = s.add_hero("hjug");
    int32_t h = 0;
    for (int i = 0; i < 2000 && !h; ++i) {
        s.tick();
        for (const auto& kv : s.actors())
            if (cs->fighter(kv.first) && cs->fighter(kv.first)->behaviour == 11) h = kv.first;
    }
    check(h != 0, "der Drache ist da");
    if (!h) return;
    const int32_t david = s.primary_actor()->handle;
    s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    const int32_t ask[] = {h, 2};
    auto state = [&] {
        int32_t r = -1;
        cs->script_call(101, ask, 2, r);
        return r;
    };
    auto mask = [&](uint32_t offset) { return uint32_t(s.vars().object_field(h, GameVars::kCharacterStats, offset)); };
    check(mask(108) == 0xfffbfffeu && mask(112) == 2 && mask(168) == 0x40001u && mask(116) == 0,
          "nur Feuer wirkt (0,22), Eis heilt");
    for (int i = 0; i < 3000 && state() != 4; ++i) s.tick();
    check(state() == 4, "Auftritt vorbei");
    check(cs->fighter(jug) && cs->fighter(jug)->frozen_until == -1, "der Gefährte ist vereist");
    DamageInfo d;
    d.amount = 100;
    check(!cs->take_damage(jug, d).valid, "vereist nimmt er keinen Schaden");
    const Vec3 iced = s.actor(jug)->position;
    d.element = 0x200000;
    check(cs->take_damage(h, d).dealt == 0, "die Klinge richtet nichts aus");
    d.element = 1;
    d.amount = 20;
    check(cs->take_damage(h, d).dealt == 4, "Feuer zählt 0,22");

    const Vec3 home = s.actor(h)->position;
    std::string seen;
    int last = state(), open = 0;
    bool window = false;
    for (int i = 0; i < 12000 && !(window && last == 14); ++i) {
        // David hält Abstand: so weit vom Drachen wie der Raum es zulässt.
        if (i % 90 == 0) {
            const Vec3 away = s.primary_actor()->position - s.actor(h)->position;
            const float len = std::max(1.0f, std::sqrt(away.x * away.x + away.z * away.z));
            s.submit(Command::move_to(s.actor(h)->position + away * (2200.0f / len), true));
        }
        s.tick();
        const int now = state();
        if (now != last) seen += std::to_string(now) + " ";
        if (now == 8 && ++open == 50) {
            window = true;
            check(mask(108) == (0xfffbfffeu & ~0x200000u) && mask(168) == 0, "im Fenster wirken Klingen");
        }
        last = now;
    }
    check(window, "der Sprühatem endet im offenen Fenster");
    check(dist_xz(s.actor(h)->position, home) < 1, "er bleibt an seinem Platz, auch nach Treffern");
    check(last == 14, "Fenster, Flug, offen für Feuer und großes Geschoss laufen durch");
    check(dist_xz(s.actor(jug)->position, iced) < 1, "der Vereiste steht noch dort");
    std::printf("     Zustände: %.600s\n", seen.c_str());

    GameSession l(data);
    const std::vector<uint8_t> save = save_session(s);
    load_session(l, {save.data(), save.size()});
    int32_t after = -1;
    l.combat()->script_call(101, ask, 2, after);
    check(after == state() && l.combat()->fighter(jug)->frozen_until == -1, "Zustand und Eis überleben den Spielstand");
    DamageInfo kill;
    kill.amount = 100000;
    kill.element = 1;
    cs->take_damage(h, kill);
    for (int i = 0; i < 5; ++i) s.tick();
    check(s.actor(h)->dead && cs->fighter(jug)->frozen_until == 0, "mit seinem Tod taut er auf");
}

// apocalypse nach dem Auftritt (Exe 0x4556e0, Zustände 0xb bis 0x14): 200 Takte am Boden, Salve, Geschosse aus der
// Luft, Landung; beim zweiten Mal die Löcher. Nach dem zweiten Leben bleibt er oben und schießt.
SILVER_TEST_DATA(combat_apocalypse_air) {
    GameData data(game_dir);
    Arena a(data);
    int32_t type = -1;
    for (const EnemyType& e : a.cs->database()->enemies)
        if (e.ai_kind == 19) type = e.id;
    const int32_t h = a.cs->spawn_enemy(type, 0, ahead(a.david(), 300), 0);
    check(h != 0, "apocalypse angelegt");
    if (!h) return;
    const int32_t david = a.david().handle;
    a.s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    int32_t r = 0;
    const int32_t release[] = {h}, ask[] = {h, 2};
    const int32_t hold[] = {h, 4};
    a.cs->script_call(1, hold, 2, r);
    a.cs->script_call(2, release, 1, r);
    for (int i = 0; i < 3000 && a.cs->intro_running(); ++i) a.run(1);
    check(!a.cs->intro_running(), "Auftritt vorbei");
    auto state = [&] {
        int32_t v = -1;
        a.cs->script_call(101, ask, 2, v);
        return v;
    };
    std::vector<int32_t> seen;
    int ground = 0, bolts = 0;
    bool at_point = false;
    for (int i = 0; i < 6000 && !(std::count(seen.begin(), seen.end(), 18) && seen.back() == 12); ++i) {
        a.run(1);
        const int32_t now = state();
        if (seen.empty() || seen.back() != now) seen.push_back(now);
        if (now == 12 && std::count(seen.begin(), seen.end(), 15) == 0) ++ground;
        bolts = std::max(bolts, int(a.s.magic().projectiles().size()));
        at_point = at_point || (now == 20 && std::fabs(a.s.actor(h)->position.y + 200) < 1);
    }
    auto saw = [&](int32_t s) { return std::count(seen.begin(), seen.end(), s) > 0; };
    check(ground >= 199, fmt("erst 200 Takte am Boden (%.0f)", ground));
    check(saw(15) && saw(19) && saw(20), "Salve, Flug, Geschosse");
    check(bolts > 0, "Geschosse fliegen");
    check(at_point, "schießt von einem der drei Punkte bei y -200");
    check(saw(16) && saw(18), "beim zweiten Mal die Löcher");
    check(a.s.actor(david)->hp < 1000000, "David wird getroffen");

    DamageInfo d;
    d.amount = 100000;
    a.cs->take_damage(h, d);
    for (int i = 0; i < 3000 && a.cs->intro_running(); ++i) a.run(1);
    int shots = 0;
    int32_t last = 0;
    bool only_air = true;
    for (int i = 0; i < 900; ++i) {
        a.run(1);
        const int32_t now = state();
        if (now == 20 && last != 20) ++shots;
        only_air = only_air && (now == 19 || now == 20);
        last = now;
    }
    check(only_air && shots >= 2, fmt("zweites Leben: bleibt in der Luft und schießt (%.0f Mal)", shots));
    a.cs->take_damage(h, d);
    check(a.s.actor(h)->dead, "der nächste Treffer tötet ihn");
}

// fplguebos (Exe 0x4644d0) mit den Daten aus haven/pathend: drei Wellen aus seinem eigenen Generator, Sprung vor
// David auf den entferntesten Platz, danach greift er selbst an.
SILVER_TEST_DATA(combat_plague_boss) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("haven/pathend", -1, 1);
    CombatSystem* cs = s.combat();
    for (int i = 0; i < 5; ++i) s.tick();
    const int32_t david = s.primary_actor()->handle;
    s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    // Wie Skript 3 nach den Wanderern: anlegen und die fünf Aufrufe von 262.
    const Vec3 at = s.primary_actor()->position + Vec3{1500, 0, 0};
    const int32_t h = cs->spawn_enemy(83, 0, at, 180);
    check(h != 0, "plague_boss angelegt");
    if (!h) return;
    const int32_t params[][2] = {{0, 556}, {1, 586}, {2, 619}, {5, 31}, {6, 462}};
    for (const auto& p : params) {
        int32_t r = 0;
        const int32_t args[] = {h, 2, p[0], p[0] == 5 ? p[1] : ScriptVm::data_address(uint32_t(p[1]))};
        cs->script_call(262, args, 4, r);
    }
    const int32_t ask[] = {h, 2};
    auto state = [&] {
        int32_t r = -1;
        cs->script_call(101, ask, 2, r);
        return r;
    };
    auto foes = [&] { return cs->enemies_alive(); };
    const int before = foes();
    for (int i = 0; i < 300; ++i) s.tick();
    check(foes() > before, "die erste Welle erscheint");
    check((uint32_t(s.vars().object_field(h, GameVars::kCharacterStats, 168)) & 8) != 0, "Blitz zählt 0,22");
    check(state() == 5, "er wartet");
    // Nähert sich David, springt er, solange die Welle lebt, sonst ruft er die nächste.
    int jumps = 0, waves = 1, last = state();
    for (int i = 0; i < 6000 && !(jumps && last == 5 && cs->fighter(h)->ai); ++i) {
        const Actor* boss = s.actor(h);
        if (i % 60 == 0) s.submit(Command::move_to(boss->position, true));
        // David erschlägt die Männer erst nach 500 Takten: solange eine Welle lebt, springt der Boss.
        if (i % 500 == 499)
            for (const auto& kv : s.actors())
                if (cs->fighter(kv.first) && cs->fighter(kv.first)->enemy_type == 95) {
                    DamageInfo d;
                    d.amount = 100000;
                    cs->take_damage(kv.first, d);
                }
        const Vec3 where = boss->position;
        s.tick();
        const int now = state();
        if (now == 9 && last != 9) ++jumps;
        if (now == 2 && last != 2) ++waves;
        if (jumps == 1 && now == 9 && dist_xz(s.actor(h)->position, where) > 100)
            check(dist_xz(s.actor(h)->position, s.primary_actor()->position) > 500, "springt weit von David weg");
        last = now;
    }
    check(waves >= 3 || cs->fighter(h)->ai, fmt("alle drei Wellen (%.0f)", waves));
    check(cs->fighter(h)->ai, "danach greift er selbst an");
    std::printf("     Sprünge %d\n", jumps);
}

// Schamanen-Imp (Exe 0x4668d0, 0x47e420) mit den Daten aus gno/screen2: gefallene Golems bleiben liegen, er zeigt
// sich nur zum Beleben, und mit seinem Tod ist es damit vorbei.
SILVER_TEST_DATA(combat_shaman) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/screen2", -1, 1);
    CombatSystem* cs = s.combat();
    for (int i = 0; i < 5; ++i) s.tick();
    s.vars().set_object_field(s.primary_actor()->handle, GameVars::kCharacterStats, 28, 1000000);
    int32_t shaman = 0;
    std::vector<int32_t> golems;
    for (const auto& kv : s.actors()) {
        const Fighter* f = cs->fighter(kv.first);
        if (f && f->enemy_type == 135) shaman = kv.first;
        if (f && f->enemy_type == 137) golems.push_back(kv.first);
    }
    check(shaman != 0 && golems.size() == 4, "Schamane und vier Golems");
    if (!shaman || golems.empty()) return;
    check(s.hidden(shaman), "der Schamane ist unsichtbar");
    for (int i = 0; i < 900; ++i) s.tick();
    check(cs->enemies_alive() == 5, "sein Generator wartet, bis weniger als fünf Gegner stehen");

    const int32_t g = golems[0];
    DamageInfo hit;
    hit.amount = 100000;
    const int full = s.actor(g)->hp_max;
    cs->take_damage(g, hit);
    check(!s.actor(g)->dead && s.actor(g)->hp == full / 2, fmt("er bleibt liegen, Leben %.0f", s.actor(g)->hp));
    cs->take_damage(g, hit);
    check(!s.actor(g)->dead && s.actor(g)->hp == full / 2, "liegend nimmt er keinen Schaden");
    bool shown = false, up = false;
    for (int i = 0; i < 3000 && !up; ++i) {
        s.tick();
        shown = shown || !s.hidden(shaman);
        up = cs->fighter(g)->phase != Phase::Dying;
    }
    check(shown && up, "der Schamane zeigt sich und belebt ihn");
    for (int i = 0; i < 300; ++i) s.tick();
    check(s.hidden(shaman), "danach ist er wieder unsichtbar");

    cs->take_damage(g, hit);
    check(!s.actor(g)->dead && s.actor(g)->hp == full / 4, fmt("zweiter Tod, Leben %.0f", s.actor(g)->hp));
    cs->take_damage(shaman, hit);
    s.tick();
    check(s.actor(shaman)->dead && cs->fighter(g)->phase != Phase::Dying, "ohne Schamanen steht er auf");
    for (int i = 0; i < 200; ++i) s.tick();
    cs->take_damage(g, hit);
    check(s.actor(g)->dead, "danach stirbt er wirklich");
}

// Rattengott (Exe 0x4697c0) mit den Daten aus rain/ratunder: Nahkampf mit Zauber-Immunität, geladener Flächenzauber
// mit Schwäche gegen Eis (Satz 16), Pause, schwerer Hieb mit doppelter Stärke.
SILVER_TEST_DATA(combat_ratgod) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("rain/ratunder", -1, 1);
    CombatSystem* cs = s.combat();
    for (int i = 0; i < 5; ++i) s.tick();
    const int32_t david = s.primary_actor()->handle;
    s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    const int32_t h = cs->spawn_enemy(146, 0, s.primary_actor()->position + Vec3{600, 0, 0}, 0);
    check(h != 0, "Rattengott angelegt");
    if (!h) return;
    const int32_t ask[] = {h, 2};
    auto state = [&] {
        int32_t r = -1;
        cs->script_call(101, ask, 2, r);
        return r;
    };
    auto field = [&](uint32_t offset) { return uint32_t(s.vars().object_field(h, GameVars::kCharacterStats, offset)); };
    auto until = [&](int32_t want, int max) {
        for (int i = 0; i < max; ++i) {
            s.tick();
            if (state() == want) return i + 1;
        }
        return 0;
    };
    check(until(4, 600) > 0, "er beginnt den Nahkampf");
    check((field(108) & 0xff) == 0xff && field(116) == 0, "im Nahkampf immun gegen Zauber");
    check((field(168) & 0xff00) == 0xff00, "die oberen Elemente zählen 0,22");
    const int fight = until(7, 2000);
    check(fight >= 500, fmt("nach 500 Takten lädt er (%.0f)", fight));
    check(field(116) == 16 && (field(108) & 16) == 0 && (field(108) & 1) != 0, "beim Laden schwach nur gegen Satz 16");
    const int before = s.primary_actor()->hp;
    // David stellt sich zu ihm: der Flächenzauber reicht 250.
    s.submit(Command::move_to(s.actor(h)->position, true));
    check(until(8, 600) > 0, "der Zauber geht los");
    check(until(9, 600) > 0 && until(3, 400) >= 190, "danach ruht er 200 Takte");
    for (int i = 0; i < 100; ++i) s.tick();
    check(s.primary_actor()->hp < before, "der Flächenzauber trifft David");
    // Zweite Runde: statt zu laden holt er zum Hieb aus.
    check(until(4, 100) > 0 || state() == 4, "wieder Nahkampf");
    const int strength = int(field(8));
    check(until(12, 2000) > 0 && int(field(8)) == 2 * strength, "schwerer Hieb mit doppelter Stärke");
    check(until(4, 600) > 0 && int(field(8)) == strength, "danach wieder wie vorher");
    // Mehr als 7 Prozent Verlust im Nahkampf: er zaubert sofort.
    DamageInfo d;
    d.amount = s.actor(h)->hp_max / 5;
    cs->take_damage(h, d);
    check(until(5, 200) > 0 || until(8, 200) > 0, "verletzt zaubert er sofort");
}

// Tarasque (Typ 187, verdante/swamp3): Anlauf 100 Takte, Schwäche beim Laden Satz 2; ein Treffer bricht ab.
SILVER_TEST_DATA(combat_tarasque) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/swamp3", -1, 1);
    CombatSystem* cs = s.combat();
    for (int i = 0; i < 5; ++i) s.tick();
    s.vars().set_object_field(s.primary_actor()->handle, GameVars::kCharacterStats, 28, 1000000);
    const int32_t h = cs->spawn_enemy(187, 0, s.primary_actor()->position + Vec3{900, 0, 0}, 0);
    check(h != 0, "Tarasque angelegt");
    if (!h) return;
    const int32_t ask[] = {h, 2};
    auto state = [&] {
        int32_t r = -1;
        cs->script_call(101, ask, 2, r);
        return r;
    };
    int ticks = 0;
    while (state() != 2 && ++ticks < 400) s.tick();
    check(ticks >= 100 && ticks < 110, fmt("Auftritt nach 100 Takten (%.0f)", ticks));
    for (int i = 0; i < 2000 && state() != 7; ++i) s.tick();
    check(s.vars().object_field(h, GameVars::kCharacterStats, 116) == 2, "beim Laden schwach gegen Satz 2");
    DamageInfo d;
    d.amount = 5;
    cs->take_damage(h, d);
    s.tick();
    check(state() == 13, "der Treffer bricht den Zauber ab");
    for (int i = 0; i < 600 && state() != 4; ++i) s.tick();
    check(state() == 4 && s.vars().object_field(h, GameVars::kCharacterStats, 116) == 0, "wieder im Nahkampf");
}

// Feuerboss (Exe 0x45a460) mit den Plätzen aus verdante/arena: Masken, Abtauchen, Auftauchen am Loch bei David,
// Schüsse, ein Feuergeist je verlorenem Viertel, Rückzug bis die Geister tot sind.
SILVER_TEST_DATA(combat_fire_boss) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/arena", -1, 1);
    CombatSystem* cs = s.combat();
    for (int i = 0; i < 5; ++i) s.tick();
    const int32_t david = s.primary_actor()->handle;
    s.vars().set_object_field(david, GameVars::kCharacterStats, 28, 1000000);
    const int32_t h = cs->spawn_enemy(0, 0, s.primary_actor()->position + Vec3{900, 0, 0}, 0);
    check(h != 0, "Feuerboss angelegt");
    if (!h) return;
    const int32_t ask[] = {h, 2};
    auto state = [&] {
        int32_t r = -1;
        cs->script_call(101, ask, 2, r);
        return r;
    };
    check(state() == 1, "er wartet auf seine Plätze");
    const int32_t params[][2] = {{0, 23}, {1, 5}, {2, 3}, {13, 47}, {14, 12}, {11, 1}};
    for (const auto& p : params) {
        int32_t r = 0;
        const bool list = p[0] == 0 || p[0] == 13;
        const int32_t args[] = {h, 2, p[0], list ? ScriptVm::data_address(uint32_t(p[1])) : p[1]};
        cs->script_call(262, args, 4, r);
    }
    auto field = [&](uint32_t offset) { return uint32_t(s.vars().object_field(h, GameVars::kCharacterStats, offset)); };
    auto until = [&](int32_t want, int max) {
        for (int i = 0; i < max; ++i) {
            s.tick();
            if (state() == want) return i + 1;
        }
        return 0;
    };
    check(until(8, 600) > 0 && s.hidden(h), "er taucht ab");
    check((field(116) & 2) && (field(108) & 0x80001) == 0x80001 && (field(168) & 0x330000) == 0x330000, "Masken");
    DamageInfo d;
    d.amount = 50;
    const int full = s.actor(h)->hp;
    cs->take_damage(h, d);
    check(s.actor(h)->hp == full, "unten unverwundbar");
    check(until(6, 600) >= 180 && !s.hidden(h), "er taucht am Loch wieder auf");
    check(until(2, 300) > 0, "und steht");
    // David bleibt weg: nach 180 Takten schießt er.
    if (dist_xz(s.actor(h)->position, s.primary_actor()->position) >= 600) {
        const int before = s.primary_actor()->hp;
        check(until(10, 400) > 0, "er schießt");
        for (int i = 0; i < 200; ++i) s.tick();
        std::printf("     Schaden durch die Feuerbälle %d\n", before - s.primary_actor()->hp);
    }
    for (int i = 0; i < 2000 && state() != 2; ++i) s.tick();
    d.amount = s.actor(h)->hp_max / 3;
    cs->take_damage(h, d);
    const int foes = cs->enemies_alive();
    check(until(15, 1500) > 0, "ein Viertel verloren: er ruft einen Geist");
    check(until(19, 2000) > 0 && cs->enemies_alive() > foes, "der Geist ist da, er taucht ab");
    for (int i = 0; i < 300; ++i) s.tick();
    check(state() == 19, "er bleibt unten, solange der Geist lebt");
    for (const auto& kv : s.actors())
        if (cs->fighter(kv.first) && cs->fighter(kv.first)->enemy_type == 1) {
            DamageInfo kill;
            kill.amount = 100000;
            cs->take_damage(kv.first, kill);
        }
    check(until(6, 1500) > 0, "danach kommt er wieder");
}

// Spielkern (engine/game, docs/module-spiel.md) ohne Fenster: neues Spiel, Raumskripte mit Figuren, Gehen auf dem
// Laufnetz, Raumwechsel über Ausgänge, viele Räume ohne Ausnahme, Determinismus, Gruppe und Eingabe.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "assets/game_data.h"
#include "check.h"
#include "game/animation_set.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/generators.h"
#include "game/input.h"
#include "game/magic.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "script/vm.h"
#include "world/exits.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;
using silver::test::wait_doors;

namespace {

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

const Actor* find_id(const GameSession& s, const std::string& id) {
    for (const auto& kv : s.actors())
        if (lower_ascii(kv.second.id) == lower_ascii(id)) return &kv.second;
    return nullptr;
}

// gno/boilarea in Zustand 2: ohne die Tür-Szene des ersten Besuchs (game_group_walk).
// Erster Ausgang mit Ziel, der nicht gesperrt ist.
const RoomExit* usable_exit(const GameSession& s) {
    for (const RoomExit& e : s.room().exits)
        if (!s.exit_blocked(e.exit)) return &e;
    return nullptr;
}

}  // namespace

// Getrennte Böden in Gno sind kein Fehler des Laufnetzes (Karte 3503): die Truhe im unteren Stock von gnostair liegt
// am Ausgang zur Veranda, der Katapult-Imp in gotolift auf einem Sims, den auch kein Ausgang erreicht.
SILVER_TEST_DATA(game_gno_split_floors) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/gnostair");
    const Vec3 chest{-1998, 3, -2593};
    const RoomExit* top = s.room().exit(0);
    const RoomExit* veranda = s.room().exit(3);
    check(top && veranda && veranda->target == "gno/veranda", "gnostair: Ausgang 3 führt zur Veranda");
    if (!top || !veranda) return;
    check(!s.room().mesh.find_path(top->walk_to, chest).found, "kein Weg vom oberen Eingang zur Truhe");
    check(s.room().mesh.find_path(veranda->walk_to, chest).found, "Weg vom Eingang der Veranda zur Truhe");
    s.start_in("gno/gotolift");
    for (const RoomExit& e : s.room().exits)
        check(!s.room().mesh.find_path(e.walk_to, {-2384, 2, 3983}).found, "gotolift: Sims des Katapult-Imps ohne Weg");
}

// 161 create_char_from_preset (gno/gnolast, Zustand 1): Tyronis und eine Truhe an den Lagen aus den Spielvariablen.
SILVER_TEST_DATA(game_create_from_preset) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/gnolast", -1, 1);
    s.tick();
    const Actor* tyronis = find_id(s, "ntyronis");
    const Actor* chest = find_id(s, "btreasure");
    check(tyronis && chest, "Tyronis und Truhe angelegt");
    if (!tyronis || !chest) return;
    check(dist_xz(tyronis->position, {1544, 21, 4232}) < 5,
          fmt("Tyronis bei %.0f %.0f", tyronis->position.x, tyronis->position.z));
    check(dist_xz(chest->position, {1411, 21, 4459}) < 5,
          fmt("Truhe bei %.0f %.0f", chest->position.x, chest->position.z));
    check(s.unhandled_counts().count(161) == 0, "161 umgesetzt");
}

// 207 mit 169 und 179 (haven/havenadd): Gegner vor der Schwelle verschwinden mit einem Blitz.
SILVER_TEST_DATA(game_gate_lightning) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("haven/havenadd", -1, 2);
    GameApiImpl api(s);
    const Vec3 at = s.primary_actor()->position;
    const int32_t enemy = s.combat()->spawn_enemy(150, 0, at, 0);
    check(enemy != 0, "Gegner angelegt");
    api.fn_207(ScriptVm::kFuncRefBase + 169, ScriptVm::kFuncRefBase + 179, int32_t(at.x) + 100, 0);
    check(!s.actor(enemy) || s.actor(enemy)->gone, "Gegner vor der Schwelle ist weg");
    int bolts = 0;
    for (const Effect& e : s.magic().effects())
        if (e.kind == Effect::Kind::Emitter && e.emitter.name == "BOLT") ++bolts;
    check(bolts >= 1, "Blitz als Effekt");
}

// winter/turt Ausgang 1 führt in den Raum winter/inturt, den es nicht gibt (Karte 3501): David bleibt im Raum, dessen
// Abschlussskript läuft nicht, und das Spiel geht weiter.
SILVER_TEST_DATA(game_missing_room) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("winter/turt", -1, 2);
    for (int i = 0; i < 5; ++i) s.tick();
    const RoomExit* gone = s.room().exit(1);
    check(gone && gone->target == "winter/inturt", "Ausgang 1 führt nach winter/inturt");
    if (!gone) return;
    const Vec3 door = gone->walk_to;
    wait_doors(s);
    s.submit(Command::use_exit(1, true));
    for (int i = 0; i < 900; ++i) s.tick();
    check(dist_xz(s.primary_actor()->position, door) < 150, "David ist zur Tür gegangen");
    check(s.room().name == "winter/turt", "er bleibt im Raum");
    check(s.vars().scene_field("winter/turt", GameVars::kRoomState) == 2, "das Abschlussskript lief nicht");
    s.debug_goto("winter/inturt");
    s.tick();
    check(s.room().name == "winter/turt", "auch ein direkter Wechsel bleibt im Raum");
    s.submit(Command::use_exit(0, true));
    for (int i = 0; i < 1500 && s.room().name == "winter/turt"; ++i) s.tick();
    check(s.room().name == "haven/h_sentl", "ein anderer Ausgang geht danach noch (" + s.room().name + ")");
}

// Vorläufige Figurenzuordnung (animation_set.h): allgemeine Tabelle aus gen_anim.sct und Heuristik.
SILVER_TEST_DATA(game_characters) {
    GameData data(game_dir);
    CharacterLibrary lib(data);
    const std::map<int, std::string>& gen = lib.general_table();
    check(gen.count(0) && gen.at(0) == "ustand", "gen_anim.sct Ereignis 0 = UStand");
    check(gen.count(2) && gen.at(2) == "walk", "gen_anim.sct Ereignis 2 = Walk");
    check(gen.count(8) && gen.at(8) == "run", "gen_anim.sct Ereignis 8 = Run");
    std::printf("     allgemeine Tabelle: %zu Einträge\n", gen.size());
    const char* ids[][2] = {{"HDAVID", "david"},       {"nimp", "imp"},      {"NJANITOR", "janitor"},
                            {"htyronis.", "tyronis"},  {"nrebel1", "rebel"}, {"nrebel!", "rebel"},
                            {"btreasure9", "treasure"}};
    for (auto& p : ids) check(lib.folder_for(p[0]) == p[1], std::string("Ordner zu ") + p[0] + " = " + p[1]);
    const game::AnimationSet& d = lib.get("HDAVID");
    check(d.model == "chars/david/david.chr", "David: Modell");
    check(d.hp == 96 && d.mp == 37, fmt("David: HP %.0f, MAGIC %.0f aus david.sct", d.hp, d.mp));
    check(std::fabs(d.walk_speed - 7.6f) < 0.2f,
          fmt("David: Gehen %.2f Einheiten je Takt (walk.anm 228 in 30)", d.walk_speed));
    check(d.run_speed > d.walk_speed, fmt("David: Laufen %.2f je Takt", d.run_speed));
    const game::AnimationSet& imp = lib.get("nimp");
    check(imp.overrides.count(0) && imp.overrides.at(0) == "impish", "imp.sct ersetzt Ereignis 0 durch impish");
    check(imp.stand == "chars/imp/impish.anm", "imp: Stehen = chars/imp/impish.anm");
}

// Raumzustände aus levels.sct, davhouse act1 (nach dem Vorspiel in dockside, tests/test_story.cpp story_prologue).
SILVER_TEST_DATA(game_new_game) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    check(s.room().name == "verdante/davhouse", "davhouse act1 (Start nach dem Vorspiel)");
    int rooms = 0, state1 = 0;
    for (const LevelZone& z : s.levels().zones)
        for (const LevelRoom& r : z.rooms) {
            ++rooms;
            if (s.vars().scene_field(z.folder + "/" + r.folder, GameVars::kRoomState) == 1) ++state1;
        }
    check(rooms > 0 && state1 == rooms, fmt("room_state 1 aus levels.sct in %.0f von %.0f Räumen", state1, rooms));
    check(s.exit_blocked(0) && s.exit_blocked(1), "davhouse act1: Ausgänge 0 und 1 gesperrt (door_restriction_p)");
    const Actor* d = s.primary_actor();
    check(d && lower_ascii(d->id) == "hdavid", "primärer Held ist David");
    const Vec3 start = d ? d->position : Vec3();
    check(dist_xz(start, {-1053, 0, -3599}) < 50, fmt("David steht an init_position (%.0f, %.0f)", start.x, start.z));
    for (int i = 0; i < 200; ++i) s.tick();
    d = s.primary_actor();
    check(d && dist_xz(d->position, start) > 100, "David geht los (char_walk_to aus act1)");
    check(lower_ascii(s.music()) == "dfight", "Musik dfight");
    check(!s.room_anims().empty() && s.room_anims().front().name == "davhouse", "Raumanimation davhouse läuft");
    int enemies = 0;
    for (const auto& kv : s.actors()) enemies += kv.second.enemy ? 1 : 0;
    check(enemies >= 1, "Großvater als Gegner angelegt (create_enemy, Platzhalter)");
    check(s.vm().stats().aborted == 0, "kein Skriptabbruch");
}

// Raum betreten, 200 Takte: die Skripte legen Figuren an.
SILVER_TEST_DATA(game_room_scripts) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilintr");
    for (int i = 0; i < 200; ++i) s.tick();
    const Actor* j = find_id(s, "NJANITOR");
    check(j != nullptr, "gno/boilintr: NJANITOR vom Skript angelegt");
    check(j && j->set && j->set->model == "chars/janitor/janitor.chr", "NJANITOR: Modell chars/janitor/janitor.chr");
    check(s.actors().size() >= 2, fmt("%.0f Figuren im Raum", double(s.actors().size())));
    check(s.handled_counts().count(147) == 1, "create_char bedient");
    s.start_in("gno/boilarea", -1, 2);
    for (int i = 0; i < 200; ++i) s.tick();
    std::printf("     gno/boilarea nach 200 Takten: %zu Figuren, %zu Raumanimationen\n", s.actors().size(),
                s.room_anims().size());
}

// Gehbefehl erreicht das Ziel auf dem Laufnetz; jeder Zwischenschritt steht auf einem Boden.
SILVER_TEST_DATA(game_walk) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    const Actor* d = s.primary_actor();
    check(d != nullptr, "David im Raum");
    if (!d) return;
    const NavMesh& mesh = s.room().mesh;
    // Ziel: Mitte des Bodens, der am weitesten weg und erreichbar ist.
    Vec3 target;
    float best = 0;
    for (const NavFloor& f : mesh.floors()) {
        NavPath p = mesh.find_path(d->position, f.centroid);
        if (p.found && p.length > best && p.length < 3000) best = p.length, target = p.points.back();
    }
    check(best > 300, fmt("Ziel %.0f Einheiten Weg entfernt", best));
    s.submit(Command::move_to(target, false));
    int ticks = 0, off_floor = 0;
    for (; ticks < 2000; ++ticks) {
        s.tick();
        d = s.primary_actor();
        if (mesh.floor_at(d->position.x, d->position.z, d->position.y) < 0) {
            Vec3 g;
            mesh.nearest_floor_point(d->position, g);
            if (dist_xz(g, d->position) > 2) ++off_floor;
        }
        if (d->state == ActorState::Standing && ticks > 2) break;
    }
    check(dist_xz(d->position, target) < 2,
          fmt("Ziel erreicht nach %.0f Takten (Abstand %.1f)", ticks, dist_xz(d->position, target)));
    check(off_floor == 0, fmt("%.0f Schritte neben dem Boden", off_floor));
    const float expect = best / 7.6f;
    check(ticks > expect * 0.8f && ticks < expect * 1.3f + 5,
          fmt("Dauer passt zur Gehgeschwindigkeit (erwartet %.0f)", expect));
    // Laufen ist schneller.
    GameSession r(data);
    r.start_in("gno/boilarea", -1, 2);
    r.submit(Command::move_to(target, true));
    int run_ticks = 0;
    for (; run_ticks < 2000; ++run_ticks) {
        r.tick();
        if (r.primary_actor()->state == ActorState::Standing && run_ticks > 2) break;
    }
    check(run_ticks < ticks, fmt("Laufen %.0f Takte statt %.0f", run_ticks, ticks));
    // Bewegen in Richtung (modernes Schema): gleitet auf dem Boden.
    GameSession m(data);
    m.start_in("gno/boilarea", -1, 2);
    const Vec3 p0 = m.primary_actor()->position;
    for (int i = 0; i < 40; ++i) {
        m.submit(Command::move_dir({1, 0, 0}, false));
        m.tick();
    }
    const Vec3 p1 = m.primary_actor()->position;
    check(dist_xz(p0, p1) > 20, fmt("MoveDir bewegt David um %.0f Einheiten", dist_xz(p0, p1)));
    check(m.room().mesh.floor_at(p1.x, p1.z, p1.y) >= 0, "MoveDir: David bleibt auf dem Boden");
}

namespace {

constexpr bool kWalk = false, kRun = true;  // Command::move_dir, move_to, use_exit

float degrees_off(const Actor& a, const Vec3& point) {
    const Vec3 d = point - a.position;
    return std::fabs(std::remainder(std::atan2(d.x, d.z) * 180.0f / 3.14159265f - a.yaw, 360.0f));
}

}  // namespace

// Command::Face (modern controls): the hero looks at the point, standing and walking, for as long as it is repeated.
SILVER_TEST_DATA(game_face_command) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    for (int i = 0; i < 5; ++i) s.tick();
    check(s.input_system() == 1, "the player is in control");
    const Actor& david = *s.primary_actor();
    const Vec3 from = david.position;
    for (const Vec3 to : {Vec3{0, 0, 500}, Vec3{500, 0, 0}, Vec3{-300, 0, -400}}) {
        s.submit(Command::face(from + to));
        s.tick();
        check(degrees_off(david, from + to) < 0.1f && dist_xz(david.position, from) < 0.01f &&
                  david.state == ActorState::Standing,
              fmt("standing: turned to %.0f, %.0f, still on the spot", to.x, to.z));
    }

    const Vec3 right = {1, 0, 0};
    const Vec3 up = from + Vec3{0, 0, 5000};
    bool kept = true;
    for (int i = 0; i < 20; ++i) {
        s.submit(Command::face(up));
        s.submit(Command::move_dir(right, kWalk));
        s.tick();
        kept = kept && degrees_off(david, up) < 0.1f;
    }
    check(kept && david.position.x - from.x > 100,
          fmt("walks %.0f to the right and keeps looking up", david.position.x - from.x));
    s.submit(Command::move_dir(right, kWalk));
    s.tick();
    check(degrees_off(david, david.position + right) < 0.1f, "without Face he looks where he walks");
}

// Backwards when the way is more than 90 degrees away from the facing.
SILVER_TEST_DATA(game_face_legs) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    for (int i = 0; i < 5; ++i) s.tick();
    const Actor& david = *s.primary_actor();
    const auto legs = [&](const Vec3& look, const Vec3& way, bool run) {
        s.submit(Command::face(david.position + look * 1000.0f));
        s.submit(Command::move_dir(way, run));
        s.tick();
        return david.anim;
    };
    const std::string back = "chars/anims/stepb.anm";
    const Vec3 right = {1, 0, 0}, left = {-1, 0, 0};
    check(legs(right, right, kWalk) == david.set->walk, "forwards: " + david.anim);
    check(legs({0.8f, 0, 0.6f}, right, kWalk) == david.set->walk, "37 degrees: " + david.anim);
    check(legs(right, left, kWalk) == back, "backwards: " + david.anim);
    check(legs({0.1f, 0, 1}, left, kRun) == back, "96 degrees, running: " + david.anim);
    check(legs({-0.1f, 0, 1}, left, kRun) == back, "84 degrees, no flicker: " + david.anim);
    check(legs({-0.5f, 0, 1}, left, kRun) == david.set->run, "63 degrees: " + david.anim);
    legs(right, left, kRun);
    const float frame = david.frame;
    legs(right, left, kRun);
    check(std::fabs(david.frame - frame - david.set->run_speed / 6.225f) < 0.1f,
          fmt("running backwards: %.2f pictures a tick, the feet keep up", david.frame - frame));
}

// On the way to a click he looks at the pointer, on the way through a door ahead.
SILVER_TEST_DATA(game_face_on_a_path) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    silver::test::wait_doors(s);
    const Actor& david = *s.primary_actor();
    const Vec3 look = david.position + Vec3{0, 0, 5000};
    s.submit(Command::move_to(david.position + Vec3{200, 0, 0}, kWalk));
    s.submit(Command::face(look));
    s.tick();
    check(!david.path.empty() && degrees_off(david, look) < 0.1f, "on a clicked way he looks at the point");
    const RoomExit* door = usable_exit(s);
    check(door != nullptr, "a door is open");
    if (!door) return;
    s.submit(Command::use_exit(door->exit, kWalk));
    s.submit(Command::face(look));
    s.tick();
    check(!david.path.empty() && degrees_off(david, david.path[david.path_index]) < 1,
          "on the way through a door he looks ahead");
}

// Scene and dialog of gno/boilintr: Face changes nothing at all.
SILVER_TEST_DATA(game_face_in_dialog) {
    const GameData data(game_dir);
    GameSession with(data), without(data);
    with.start_in("gno/boilintr");
    without.start_in("gno/boilintr");
    int scene = 0, dialog = 0;
    bool same = true;
    for (int i = 0; i < 400 && dialog < 100; ++i) {
        if (with.input_system() == 1) break;
        ++(with.dialog().active() ? dialog : scene);
        with.submit(Command::face(with.primary_actor()->position + Vec3{300, 0, i % 2 ? 300.0f : -300.0f}));
        with.tick();
        without.tick();
        same = same && with.state_hash() == without.state_hash();
    }
    check(scene > 50 && dialog >= 100, fmt("%.0f ticks of the scene, %.0f of the dialog", scene, dialog));
    check(same, "same state with and without Face");
}

// Karte 3365: Strecke je Spielsekunde (kTicksPerSecond Takte), unabhängig von der Bildrate des Fensters. Das Original
// tickt mit 30 Bildern je Sekunde (game_session.h, belegt an der Exe); Gehen legt 228 Einheiten je Sekunde zurück
// (walk.anm 228 in 30 Bildern), Laufen run.anm je Bild x 30. Gemessen als größte freie Strecke in vier Richtungen.
SILVER_TEST_DATA(game_speed_per_second) {
    GameData data(game_dir);
    const Vec3 dirs[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
    float walk = 0, run = 0;
    for (const Vec3& dir : dirs) {
        for (int mode = 0; mode < 2; ++mode) {
            GameSession s(data);
            s.start_in("gno/boilarea", -1, 2);
            const Vec3 p0 = s.primary_actor()->position;
            for (int i = 0; i < kTicksPerSecond; ++i) {
                s.submit(Command::move_dir(dir, mode == 1));
                s.tick();
            }
            const float d = dist_xz(p0, s.primary_actor()->position);
            (mode == 0 ? walk : run) = std::max(mode == 0 ? walk : run, d);
        }
    }
    check(walk > 200 && walk < 245, fmt("Gehen: %.0f Einheiten in einer Spielsekunde (erwartet 228)", walk));
    check(run > 480 && run < 700, fmt("Laufen: %.0f Einheiten in einer Spielsekunde (run.anm je Bild x 30)", run));
    check(run > 2 * walk, "Laufen mehr als doppelt so schnell wie Gehen");
}

// Ausgang führt in den Zielraum, Ankunft an Türsatz C.
SILVER_TEST_DATA(game_exit) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    wait_doors(s);
    const RoomExit* e = usable_exit(s);
    check(e != nullptr, "gno/boilarea hat einen offenen Ausgang");
    if (!e) return;
    const std::string target = e->target;
    const int arrival = e->target_exit;
    s.submit(Command::use_exit(e->exit, true));
    int ticks = 0;
    for (; ticks < 2000 && s.room().name != target; ++ticks) s.tick();
    check(s.room().name == target, "Raumwechsel nach " + target + fmt(" nach %.0f Takten", ticks));
    for (int i = 0; i < 400 && s.primary_actor()->state != ActorState::Standing; ++i) s.tick();
    Arrival arr;
    const bool has = find_arrival(s.room().walk, arrival, arr);
    check(has, "Zielraum hat den Ankunftsausgang");
    if (has) {
        Vec3 c;
        s.room().mesh.ground(arr.arrive, c);
        const float d = dist_xz(s.primary_actor()->position, c);
        check(d < 30, fmt("David steht an der Ankunft (Abstand %.1f)", d));
    }
    check(s.room_changes() == 2, "genau ein Raumwechsel nach dem Start");

    // Jeder Ausgang von gno/boilarea führt vom Startpunkt aus in sein Ziel.
    GameSession probe(data);
    probe.start_in("gno/boilarea", -1, 2);
    for (const RoomExit& ex : probe.room().exits) {
        GameSession t(data);
        t.start_in("gno/boilarea", -1, 2);
        const Vec3 from = t.primary_actor()->position;
        NavPath p = t.room().mesh.find_path(from, ex.walk_to);
        wait_doors(t);
        t.submit(Command::use_exit(ex.exit, false));
        int n = 0;
        for (; n < 1500 && t.room().name == "gno/boilarea"; ++n) t.tick();
        check(t.room().name == ex.target,
              "gno/boilarea Ausgang " + std::to_string(ex.exit) + " -> " + t.room().name +
                  fmt(" (Weg gefunden %.0f, Länge %.0f, Takte %.0f)", p.found, p.length, n));
    }
}

// 30 zufällig gewählte Räume je 100 Takte ohne Ausnahme.
SILVER_TEST_DATA(game_random_rooms) {
    GameData data(game_dir);
    const std::vector<std::string> rooms = list_rooms(data);
    GameSession s(data);
    uint32_t rnd = 0x1999u;
    int ok = 0, created = 0;
    uint64_t unhandled = 0;
    for (int i = 0; i < 30; ++i) {
        rnd = rnd * 1103515245u + 12345u;
        const std::string& name = rooms[(rnd >> 8) % rooms.size()];
        try {
            s.start_in(name);
            for (int t = 0; t < 100; ++t) s.tick();
            ++ok;
            created += int(s.actors().size()) - 1;
            for (const auto& kv : s.unhandled_counts()) unhandled += kv.second;
        } catch (const std::exception& e) {
            check(false, name + ": " + e.what());
        }
    }
    check(ok == 30, fmt("%.0f von 30 Räumen je 100 Takte ohne Ausnahme", ok));
    std::printf("     %d Figuren angelegt, %llu Aufrufe ohne eigene Umsetzung\n", created,
                (unsigned long long)unhandled);
}

// Tür-Szene in gno/boilarea (Skript 8): 138 löst sie aus, zwei Imps kommen herein, laufen als Gruppe zu einer Lage
// (98, 4, 99), dann hinaus (46), 45 wartet darauf, 69 gibt die Gruppe frei und die Eingabe geht wieder auf 1.
SILVER_TEST_DATA(game_group_walk) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea");
    int locked = -1, freed = -1;
    float imp_walk = 0;
    std::map<int32_t, Vec3> first_seen;
    for (int t = 0; t < 3000 && freed < 0; ++t) {
        s.tick();
        if (s.input_system() == 2 && locked < 0) locked = t;
        if (s.input_system() == 1 && locked >= 0) freed = t;
        for (const auto& kv : s.actors())
            if (lower_ascii(kv.second.id) == "nimp") {
                first_seen.emplace(kv.first, kv.second.position);
                imp_walk = std::max(imp_walk, dist_xz(kv.second.position, first_seen[kv.first]));
            }
    }
    check(locked >= 0 && freed > locked, fmt("Szene gesperrt ab Takt %.0f, frei ab Takt %.0f", locked, freed));
    check(first_seen.size() == 2 && imp_walk > 500,
          fmt("%.0f Imps, weitester Weg %.0f", double(first_seen.size()), imp_walk));
    s.tick();
    check(find_id(s, "nimp") == nullptr, "Imps wieder entfernt");
    auto calls = s.vm().stats().calls_per_function;
    check(calls[98] == 1 && calls[4] == 2 && calls[99] == 1 && calls[46] == 1 && calls[45] >= 1 && calls[69] == 1,
          fmt("98, 4, 99, 46 und 69 je Szene, 45 %.0f mal", double(calls[45])));
}

// Zwei Läufe mit derselben Befehlsfolge ergeben denselben Zustand.
SILVER_TEST_DATA(game_determinism) {
    GameData data(game_dir);
    auto run = [&](bool commands) {
        GameSession s(data);
        s.start_in("gno/boilarea", -1, 2);
        const Vec3 p = s.primary_actor()->position;
        for (int t = 0; t < 400; ++t) {
            if (commands && t == 5) s.submit(Command::move_to(p + Vec3{200, 0, 300}, false));
            if (commands && t == 80) s.submit(Command::move_to(p + Vec3{-150, 0, 100}, true));
            if (commands && t == 150) {
                const RoomExit* e = usable_exit(s);
                if (e) s.submit(Command::use_exit(e->exit, false));
            }
            s.tick();
        }
        return std::make_pair(s.state_hash(), s.room().name);
    };
    const auto a = run(true), b = run(true), c = run(false);
    check(a.first == b.first, "gleiche Befehle, gleicher Zustand (" + a.second + ")");
    check(a.first != c.first, "andere Befehle, anderer Zustand");
}

// Einstellung unlimited_party: ohne sie ist bei drei Helden Schluss, mit ihr kommen alle sechs mit und wechseln den
// Raum, auch durch einen Spielstand.
SILVER_TEST_DATA(game_party_unlimited) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    s.add_hero("hsekune");
    s.add_hero("hcagen");
    check(s.add_hero("hjug") == 0 && s.party().size() == 3, "Original: vierter Held bleibt draußen");
    Settings settings;
    settings.unlimited_party = true;
    s.set_party_limit(settings.party_limit());
    for (const char* id : {"hjug", "hchiaro", "hvivienne"}) check(s.add_hero(id) != 0, "ohne Grenze kommt er dazu");
    for (int i = 0; i < 100; ++i) s.tick();
    check(s.party().size() == 6, "sechs Helden");
    s.mutable_actor(s.party()[1].handle)->dead = true;
    GameApiImpl api(s);
    std::vector<int32_t> listed;
    for (int32_t h = api.get_david_char(); h; h = api.get_next_char_from_list()) listed.push_back(h);
    check(listed == std::vector<int32_t>{s.party()[0].handle, s.party()[2].handle, s.party()[3].handle},
          "Skripte sehen David und zwei lebende Gefährten (ihre Felder haben drei Plätze)");
    GameSession loaded(data);
    const std::vector<uint8_t> state = save_session(s);
    load_session(loaded, {state.data(), state.size()});
    check(loaded.party().size() == 6, "Spielstand mit sechs Helden lädt auch ohne die Einstellung");
    settings.original_mode = true;
    check(settings.party_limit() == 3, "Original-Modus: drei");
}

// Gruppe: Auswahl mit 1 bis 3, Tab, Gefährten folgen.
SILVER_TEST_DATA(game_party) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    s.add_hero("hbeth");
    s.add_hero("hcagen");
    check(s.party().size() == 3, "drei Helden");
    s.submit(Command::select_hero(1, false));
    s.tick();
    check(s.primary() == 1 && s.party()[1].selected && !s.party()[0].selected, "Taste 2 wählt Held 2 allein");
    s.submit(Command::select_hero(2, true));
    s.tick();
    check(s.party()[2].selected && s.primary() == 1, "Alt+3 nimmt Held 3 dazu");
    s.submit(Command::simple(Command::Kind::CycleHero));
    s.tick();
    check(s.primary() == 2, "Tab macht Held 3 zum primären");
    s.submit(Command::simple(Command::Kind::SelectAll));
    s.submit(Command::select_hero(0, false));
    s.tick();
    const Actor* lead = s.primary_actor();
    Vec3 distant;
    float best = 0;
    for (const NavFloor& f : s.room().mesh.floors()) {
        NavPath p = s.room().mesh.find_path(lead->position, f.centroid);
        if (p.found && p.length > best && p.length < 1500) best = p.length, distant = p.points.back();
    }
    s.submit(Command::move_to(distant, false));
    for (int i = 0; i < 600; ++i) s.tick();
    float worst = 0;
    for (const PartyMember& m : s.party()) worst = std::max(worst, dist_xz(s.actor(m.handle)->position, distant));
    check(worst < 400, fmt("Gefährten folgen (weitester %.0f vom Ziel)", worst));
}

// Klassisches Eingabeschema: Klick auf Boden, Doppelklick, Klick auf Ausgang.
SILVER_TEST_DATA(game_input) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    ClassicInput in;
    InputFrame f;
    // Ein Bodenpunkt im Bild ohne Ausgang darunter.
    int sx = -1, sy = -1;
    for (const NavFloor& fl : s.room().mesh.floors()) {
        float px = 0, py = 0, depth = 0;
        if (!s.room().projection.project(fl.centroid, px, py, depth)) continue;
        const int x = int(px) - s.scroll_x(), y = int(py) - s.scroll_y();
        if (x < 20 || y < 20 || x > 620 || y > 460 || exit_at(s, int(px), int(py)) >= 0) continue;
        sx = x, sy = y;
        break;
    }
    check(sx >= 0, "Bodenpunkt im Bild gefunden");
    f.ui.mouse_x = sx;
    f.ui.mouse_y = sy;
    f.ui.left_pressed = true;
    f.ui.time = 1.0;
    std::vector<Command> out;
    in.update(f, s, out);
    check(out.size() == 1 && out[0].kind == Command::Kind::MoveTo && !out[0].run, "Klick auf den Boden: gehen");
    out.clear();
    f.ui.time = 1.2;
    in.update(f, s, out);
    check(out.size() == 1 && out[0].kind == Command::Kind::MoveTo && out[0].run, "Doppelklick: laufen");
    out.clear();
    // Ausgang: Pixel in der Mitte der Türfläche.
    int hits = 0, tried = 0;
    for (const RoomExit& e : s.room().exits) {
        float ex = 0, ey = 0, ed = 0;
        if (!s.room().projection.project(e.center, ex, ey, ed)) continue;
        ++tried;
        if (exit_at(s, int(ex), int(ey)) == e.exit) ++hits;
    }
    check(tried > 0 && hits == tried, fmt("Ausgänge unter ihrer Mitte erkannt: %.0f von %.0f", hits, tried));
    f.ui.time = 5.0;
    f.ui.key_pressed['2'] = true;
    f.ui.key_pressed[ui::kKeyTab] = true;
    f.ui.left_pressed = false;
    in.update(f, s, out);
    check(out.size() == 2 && out[0].kind == Command::Kind::SelectHero && out[0].hero == 1 &&
              out[1].kind == Command::Kind::CycleHero,
          "Taste 2 und Tab");
}

// Türregel des Originals (engine/game/doors.cpp): im Kampf bleibt der Raum zu.
SILVER_TEST_DATA(game_doors_closed_in_fight) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    check(!usable_exit(s), "direkt nach dem Betreten führt kein Ausgang");
    wait_doors(s);
    const RoomExit* e = usable_exit(s);
    check(e != nullptr, "ohne Gegner führt nach 32 Takten ein Ausgang");
    if (!e) return;
    const int exit = e->exit;
    auto fight = [&](const char* text) {
        const int32_t foe = s.combat()->spawn_enemy(156, 0, s.primary_actor()->position, 0);
        check(foe && s.exit_blocked(exit), "ein neuer Gegner schließt den Raum sofort");
        wait_doors(s);
        check(s.exit_blocked(exit), "solange er lebt, bleibt der Ausgang zu");
        DamageInfo hit;
        hit.amount = 100000;
        s.combat()->take_damage(foe, hit);
        wait_doors(s);
        wait_doors(s);
        check(!s.exit_blocked(exit) == ((s.door_flags(exit) & GameVars::kDoorStayShut) == 0), text);
    };
    fight("nach seinem Tod führt der Ausgang wieder");
    s.vars().set_scene_field(s.room().name, GameVars::door_field(exit), GameVars::kDoorStayShut);
    fight("Merker 16: der Ausgang bleibt auch ohne Gegner zu");
}

// Ein Gegner, zu dem kein Weg führt, hält die Türen nicht zu (gno/gotolift: der Imp auf dem Sims).
SILVER_TEST_DATA(game_doors_unreachable_foe) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/gotolift");
    for (int i = 0; i < 400; ++i) s.tick();
    int unreachable = 0, reachable = 0;
    for (const Actor* a : s.foes()) ++(s.reachable_by_party(*a) ? reachable : unreachable);
    std::printf("     gotolift: %d Gegner erreichbar, %d nicht, Ausgang 0 Merker %d\n", reachable, unreachable,
                s.door_flags(0));
    check(unreachable >= 1, "der Imp auf dem Sims ist nicht erreichbar");
    check(reachable > 0 || (s.door_flags(0) & GameVars::kDoorOpen), "nur unerreichbare Gegner: Ausgang führt");
}

// The last foe dies while an unreachable one was counted before (card 4093, chains/room2 with seed 12): the exe then
// compares 0 foes with the old count forever and the room stays shut. Own rule: an empty list resets the count.
SILVER_TEST_DATA(game_doors_open_after_unreachable_foe_died) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("chains/hall", -1, 2);
    s.generators().clear();  // only the two foes below
    wait_doors(s);
    check((s.door_flags(0) & GameVars::kDoorOpen) != 0, "quiet room, exit 0 is open");
    const Vec3 at = s.primary_actor()->position;
    const int32_t foes[] = {s.combat()->spawn_enemy(156, 0, Vec3{-2585, 600, -2185}, 0),  // on the gallery
                            s.combat()->spawn_enemy(156, 0, at + Vec3{0, 0, 60}, 0)};
    for (const int32_t h : foes) {
        const int32_t args[] = {h, -1};
        int32_t res = 0;
        s.combat()->script_call(1, args, 2, res);  // stands still
    }
    for (int i = 0; i < 32 * 4; ++i) s.tick();  // two rounds of the check
    check(!s.reachable_by_party(*s.actor(foes[0])) && s.reachable_by_party(*s.actor(foes[1])),
          "one foe out of reach, one in reach");
    check(!(s.door_flags(0) & GameVars::kDoorOpen), "shut while the foe in reach lives");
    for (const int32_t h : foes) s.actor_mut(h)->dead = true;
    for (int i = 0; i < 100; ++i) s.tick();
    check(s.foes().empty() && (s.door_flags(0) & GameVars::kDoorOpen), "all foes dead: exit 0 opens");
}

// atro/atro8: das Tor wartet auf Merker 2 des Ausgangs 0, den die Engine erst nach der Königin der Toten setzt.
SILVER_TEST_DATA(game_doors_atro_queen) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("atro/atro8");
    for (int i = 0; i < 100; ++i) s.tick();
    const std::vector<const Actor*> foes = s.foes();
    check(foes.size() == 1 && !(s.door_flags(0) & GameVars::kDoorOpen), "mit der Königin führt Ausgang 0 nicht");
    if (foes.size() != 1) return;
    DamageInfo hit;
    hit.amount = 100000;
    s.combat()->take_damage(foes.front()->handle, hit);
    for (int i = 0; i < 900; ++i) s.tick();
    check((s.door_flags(0) & GameVars::kDoorOpen) != 0, "nach ihrem Tod setzt die Engine Merker 2");
    check(s.input_system() == 1, "die Torszene ist durchgelaufen, der Spieler ist am Zug");
}

// Karte 3561: der Zielring gilt nur für angeklickte Wege, nicht wenn ein Skript den Helden führt.
SILVER_TEST_DATA(game_walk_ordered) {
    const GameData data(game_dir);
    GameSession script(data);
    script.start_in("verdante/davhouse");  // das Vorspiel lässt David zum Großvater laufen
    bool walked = false, marked = false;
    for (int i = 0; i < 300; ++i) {
        script.tick();
        const Actor* h = script.primary_actor();
        if (!h || h->path.empty()) continue;
        walked = true;
        marked = marked || h->ordered;
    }
    check(walked && !marked, "Skript führt den Helden: kein Ring");

    GameSession s(data);
    s.start_in("haven/h_camptp");
    for (int i = 0; i < 60; ++i) s.tick();
    const Actor* h = s.primary_actor();
    check(h != nullptr, "h_camptp hat einen Helden");
    if (!h) return;
    const bool run = false;
    s.submit(Command::move_to(h->position, run));
    s.tick();
    check(s.primary_actor()->ordered, "Klick: Weg vom Spieler");
}

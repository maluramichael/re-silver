// Lua-Mods an einer echten Spielsitzung (engine/mods/session_mods.*): Ereignisse aus dem Zustand nach einem Takt,
// Zugriff auf Lebenspunkte und Gold über die Schnittstellen des Spiels, und der Beweis, dass eine Sitzung ohne
// wirkenden Mod dieselben Takte liefert wie ohne Mods. Braucht Spieldaten (SILVER_TEST_DATA).
#include <memory>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/combat.h"
#include "game/damage.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "gamedata/game_database.h"
#include "mods/session_mods.h"
#include "mods_fixture.h"

using namespace silver;
using namespace silver::game;
using namespace silver::mods;
using silver::test::check;
using silver::test::TempDir;
using silver::test::write_mod;
using silver::test::write_text;

namespace {

constexpr int32_t kGrunt = 156;  // chartemp.sct "fsgrunt"

// Sitzung mit Gegenstandssystem in gno/boilarea (Zustand 2: ohne die Tür-Szene des ersten Besuchs), David und zwei
// Takte.
struct Rig {
    explicit Rig(const GameData& data)
        : db(load_game_database(data)), items(db, load_items_data(data)), s(data, sinks_for(&items)) {
        items.new_game();
        s.start_in("gno/boilarea", -1, 2);
        for (int i = 0; i < 2; ++i) s.tick();
    }
    static GameSession::Sinks sinks_for(ItemSystem* items) {
        GameSession::Sinks k;
        k.items = items;
        return k;
    }
    const GameDatabase db;
    ItemSystem items;
    GameSession s;
};

std::shared_ptr<const ModSet> make_set(const TempDir& tmp, const std::string& lua) {
    write_mod(tmp.sub("mods"), "m", "[mod]\nname = M\nscript = main.lua\napi = 1\n", {{"main.lua", lua}});
    write_text(tmp.sub("mods/load_order.txt"), "m\n");
    return ModSet::load(tmp.sub("mods"), LoadMode::Normal);
}

void run(Rig& r, SessionMods& sm, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        r.s.tick();
        sm.after_tick();
    }
}

std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const std::string& l : lines) out += l + "|";
    return out;
}

}  // namespace

SILVER_TEST_DATA(mods_session_events_and_state) {
    const GameData data(game_dir);
    Rig r(data);
    const TempDir tmp("session");
    const auto set = make_set(tmp, R"(
engine.register_handler("on_game_start", function() engine.log("start " .. hero.count() .. " " .. game.room()) end)
engine.register_handler("on_room_enter", function(room) engine.log("room " .. room) end)
engine.register_handler("on_hero_hit", function(id, dmg) engine.log("hit " .. dmg) end)
engine.register_handler("on_enemy_killed", function(id) engine.log("killed " .. id); hero.heal(1, 5); game.add_gold(25) end)
engine.register_handler("on_tick", function(t) if t % 1000 == 0 then engine.log("tick") end end)
)");
    SessionMods sm(set, r.s, &r.items, 0x79);
    sm.start();
    check(joined(sm.scripts().output()) == "M: start 1 gno/boilarea|M: room gno/boilarea|",
          "Beginn: on_game_start, dann on_room_enter für den Startraum: " + joined(sm.scripts().output()));

    const Actor& david = *r.s.primary_actor();
    const int hp0 = david.hp, gold0 = r.items.state().gold;
    check(hp0 > 20, "David hat Lebenspunkte (" + std::to_string(hp0) + ")");
    apply_damage(r.s, david.handle, DamageInfo{0, 20, 0, DamageKind::Script});
    run(r, sm, 1);
    check(joined(sm.scripts().output()).find("M: hit 20|") != std::string::npos, "on_hero_hit mit dem Schaden");
    check(david.hp == hp0 - 20, "Schaden aus dem Spiel selbst");

    CombatSystem* cs = r.s.combat();
    const Vec3 at = david.position + Vec3{200, 0, 0};
    const int32_t grunt = cs->spawn_enemy(kGrunt, 0, at, 0);
    check(grunt != 0, "Gegner angelegt");
    apply_damage(r.s, grunt, DamageInfo{0, 9999, 0, DamageKind::Script});
    run(r, sm, 1);
    const std::string out = joined(sm.scripts().output());
    check(out.find("M: killed ") != std::string::npos, "on_enemy_killed nach dem Tod: " + out);
    check(david.hp == hp0 - 15, "der Mod heilt über apply_heal (+5): " + std::to_string(david.hp));
    check(r.items.state().gold == gold0 + 25, "der Mod gibt Gold über das Gegenstandssystem");

    r.s.debug_goto("verdante/davhouse");
    run(r, sm, 1);
    check(joined(sm.scripts().output()).find("M: room verdante/davhouse|") != std::string::npos,
          "on_room_enter beim Raumwechsel");
    const size_t lines = sm.scripts().output().size();
    sm.after_tick();
    check(sm.scripts().output().size() == lines, "zweimal im selben Takt: nichts doppelt");
}

SILVER_TEST_DATA(mods_session_hero_death_event) {
    const GameData data(game_dir);
    Rig r(data);
    const TempDir tmp("session_death");
    const auto set = make_set(tmp, R"(
engine.register_handler("on_hero_died", function(id) engine.log("died") end)
engine.register_handler("on_hero_hit", function(id, dmg) engine.log("hit") end)
)");
    SessionMods sm(set, r.s, &r.items, 0x79);
    sm.start();
    // Nur mit einem Gegner im Raum geht der Held zu Boden, sonst behält er 1 Lebenspunkt (Exe 0x4bb3a0).
    check(r.s.combat()->spawn_enemy(156, 0, r.s.primary_actor()->position, 0) != 0, "Gegner im Raum");
    apply_damage(r.s, r.s.primary_actor()->handle, DamageInfo{0, 100000, 0, DamageKind::Script});
    run(r, sm, 1);
    check(joined(sm.scripts().output()) == "M: hit|M: died|",
          "Treffer und Tod des Helden: " + joined(sm.scripts().output()));
}

// Ein Mod, der nichts ändert, verändert den Spielverlauf nicht: gleiche Takte, gleicher Zustand (state_hash) wie ohne
// Mods.
SILVER_TEST_DATA(mods_session_idle_mod_keeps_the_game_identical) {
    const GameData data(game_dir);
    const TempDir tmp("session_idle");
    const auto set = make_set(tmp, R"(
engine.register_handler("on_tick", function(t) local x = engine.random(1, 100) + hero.hp(1) + game.gold() end)
engine.register_handler("on_room_enter", function(r) ui.text(1, 1, r) end)
)");
    uint64_t hashes[2] = {};
    for (int with_mods = 0; with_mods < 2; ++with_mods) {
        Rig r(data);
        std::unique_ptr<SessionMods> sm;
        if (with_mods) {
            sm = std::make_unique<SessionMods>(set, r.s, &r.items, 0x79);
            sm->start();
        }
        for (int i = 0; i < 300; ++i) {
            r.s.tick();
            if (sm) sm->after_tick();
        }
        hashes[with_mods] = r.s.state_hash();
    }
    check(hashes[0] == hashes[1], "300 Takte mit lesendem Mod: derselbe Zustand wie ohne Mods");
}

SILVER_TEST_DATA(mods_overlay_changes_a_real_game_file) {
    const GameData data(game_dir);
    const TempDir tmp("overlay_real");
    const std::string rel = "levels/menu.raw";
    write_mod(tmp.sub("mods"), "pic", "[mod]\nname = Pic\n", {{"silver/" + rel, "mod-bytes"}});
    write_text(tmp.sub("mods/load_order.txt"), "pic\n");
    const std::string original = data.path(rel);
    GameData modded(game_dir);
    modded.set_overlay(ModSet::load(tmp.sub("mods"), LoadMode::Normal)->overlay());
    check(modded.path(rel) != original && silver::test::read_text(modded.path(rel)) == "mod-bytes",
          "eine Datei des echten Spiels wird vom Mod ersetzt");
    check(silver::test::read_text(original) != "mod-bytes", "die Datei im Spielordner blieb, wie sie war");
}

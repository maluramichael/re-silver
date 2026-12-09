// Lua-Mods (engine/mods/mod_scripts.*, mod_api.*, docs/modding.md) ohne Spieldaten: Ereignisse rufen Handler, Zustand
// lesen und ändern über ModState, Sandbox, Fehler eines Mods treffen nur diesen, Befehlsgrenze, feste Reihenfolge und
// Zufall, Tasten, Texte der Überlagerung. Die Anbindung an GameSession steht in test_mods_session.cpp.
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "check.h"
#include "mods/mod_api.h"
#include "mods/mod_scripts.h"
#include "mods/session_mods.h"
#include "mods_fixture.h"

using namespace silver;
using namespace silver::mods;
using silver::test::check;
using silver::test::TempDir;
using silver::test::write_mod;
using silver::test::write_text;

namespace {

// Ein Spielzustand aus Zahlen: so sieht der Test, was ein Mod gelesen und geändert hat.
class FakeState : public ModState {
public:
    struct Hero {
        std::string id;
        int hp, max;
    };
    int64_t tick() const override { return now; }
    std::string room() const override { return room_name; }
    int var(int n) const override { return vars.count(n) ? vars.at(n) : 0; }
    bool set_var(int n, int v) override { return n >= 0 && n < 102 && (vars[n] = v, true); }
    int party_size() const override { return int(heroes.size()); }
    std::string hero_id(int i) const override { return valid(i) ? heroes[size_t(i) - 1].id : std::string(); }
    int hero_hp(int i) const override { return valid(i) ? heroes[size_t(i) - 1].hp : -1; }
    int hero_max_hp(int i) const override { return valid(i) ? heroes[size_t(i) - 1].max : -1; }
    int heal_hero(int i, int amount) override {
        if (!valid(i)) return 0;
        Hero& h = heroes[size_t(i) - 1];
        const int before = h.hp;
        h.hp = std::min(h.max, h.hp + amount);
        return h.hp - before;
    }
    int hurt_hero(int i, int amount) override {
        if (!valid(i)) return 0;
        Hero& h = heroes[size_t(i) - 1];
        const int before = h.hp;
        h.hp = std::max(0, h.hp - amount);
        return before - h.hp;
    }
    int gold() const override { return purse; }
    int add_gold(int amount) override { return purse = std::max(0, purse + amount); }

    std::vector<Hero> heroes{{"hdavid", 10, 100}, {"hbeth", 50, 60}};
    std::map<int, int> vars;
    int64_t now = 7;
    std::string room_name = "gno/boilarea";
    int purse = 40;

private:
    bool valid(int i) const { return i >= 1 && size_t(i) <= heroes.size(); }
};

std::string ini(const std::string& name) {
    return "[mod]\nname = " + name + "\nscript = main.lua\napi = 1\n";
}

// Ein Wegwerf-Ordner mit Mods, jeder mit einer main.lua; load_order in der Reihenfolge der Aufrufe.
struct Mods {
    explicit Mods(const std::string& name) : tmp(name), dir(tmp.sub("mods")) {}
    void add(const std::string& folder, const std::string& lua) {
        write_mod(dir, folder, ini(folder), {{"main.lua", lua}});
        order += folder + "\n";
    }
    std::unique_ptr<ModScripts> start(FakeState& state, uint32_t seed = 1,
                                      std::vector<std::string> keys = {"F4"}) const {
        write_text(path_join(dir, "load_order.txt"), order);
        const std::shared_ptr<const ModSet> set = ModSet::load(dir, LoadMode::Normal);
        return std::make_unique<ModScripts>(*set, state, seed, std::move(keys));
    }
    TempDir tmp;
    std::string dir, order;
};

std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const std::string& l : lines) out += l + "|";
    return out;
}

}  // namespace

SILVER_TEST(mods_lua_events_call_handlers_and_change_state) {
    Mods m("lua_events");
    m.add("ev", R"(
engine.register_handler("on_game_start", function() engine.log("start") end)
engine.register_handler("on_room_enter", function(room) engine.log("room " .. room) end)
engine.register_handler("on_tick", function(t) if t == 5 then hero.heal(1, 7); game.add_gold(10); game.set_var(5, 99) end end)
engine.register_handler("on_enemy_killed", function(id) hero.heal(1, 3); engine.log("killed " .. id) end)
engine.register_handler("on_hero_hit", function(id, dmg) engine.log("hit " .. id .. " " .. dmg) end)
engine.register_handler("on_hero_died", function(id) engine.log("died " .. id) end)
engine.register_handler("on_key", function(k) engine.log("key " .. k) end)
)");
    FakeState st;
    const std::unique_ptr<ModScripts> ms = m.start(st);
    check(ms->running() == 1 && ms->stopped() == 0 && ms->messages().empty(), "ein Mod läuft");
    ms->game_start();
    ms->room_enter("gno/boilarea");
    ms->tick(4);
    check(st.heroes[0].hp == 10 && st.purse == 40, "on_tick bei Takt 4 ändert nichts");
    ms->tick(5);
    check(st.heroes[0].hp == 17 && st.purse == 50 && st.var(5) == 99,
          "on_tick: Heldenwert, Gold, Spielvariable geändert");
    ms->enemy_killed("fsgrunt");
    check(st.heroes[0].hp == 20, "on_enemy_killed ändert die Lebenspunkte");
    ms->hero_hit("hdavid", 4);
    ms->hero_died("hbeth");
    ms->key("F4");
    check(joined(ms->output()) ==
              "ev: start|ev: room gno/boilarea|ev: killed fsgrunt|ev: hit hdavid 4|ev: died hbeth|ev: key F4|",
          "alle Ereignisse mit ihren Argumenten: " + joined(ms->output()));
}

SILVER_TEST(mods_lua_state_api_values) {
    Mods m("lua_api");
    m.add("api", R"(
local out = {}
local function add(...) out[#out + 1] = tostring(select(1, ...)) end
add(game.tick()); add(game.room()); add(hero.count()); add(hero.id(2)); add(hero.id(3))
add(hero.hp(1)); add(hero.max_hp(2)); add(hero.hp(9)); add(hero.heal(9, 5)); add(hero.heal(1, 500)); add(hero.hurt(2, 20)); add(hero.hp(2))
add(game.var(3)); add(game.set_var(5, 7)); add(game.var(5)); add(game.set_var(0, 7)); add(game.set_var(500, 1)); add(game.gold()); add(game.add_gold(-100)); add(game.add_gold(5))
engine.log(table.concat(out, ","))
)");
    FakeState st;
    st.room_name = "verdante/davhouse";
    const std::unique_ptr<ModScripts> ms = m.start(st);
    check(ms->output().size() == 1 && ms->running() == 1,
          "das Skript lief ohne Fehler: " + joined(ms->output()) + joined(ms->messages()));
    check(
        !ms->output().empty() &&
            ms->output()[0] == "api: 7,verdante/davhouse,2,hbeth,nil,10,60,nil,0,90,20,30,0,true,7,false,false,40,0,5",
        "Werte der API: " + (ms->output().empty() ? std::string() : ms->output()[0]));
}

SILVER_TEST(mods_lua_sandbox) {
    Mods m("lua_sandbox");
    m.add("box", R"(
local names = {"io", "os", "require", "dofile", "loadfile", "debug", "package"}
local present = {}
for _, n in ipairs(names) do if _G[n] ~= nil then present[#present + 1] = n end end
engine.log("present " .. table.concat(present, ","))
engine.log("random " .. tostring(math.random) .. " " .. tostring(math.randomseed) .. " dump " .. tostring(string.dump))
engine.log("api " .. tostring(engine.api))
engine.log("bytecode " .. tostring(load("\27Lua\x54\0\25\147\r\n\26\n")) .. " " .. tostring(load("\27Lua", "c", "b")))
engine.log("gc " .. tostring((pcall(setmetatable, {}, {__gc = function() end}))))
engine.log("open " .. tostring(pcall(function() return io.open("x.txt", "w") end)))
engine.log("rand " .. tostring(engine.random(1, 1)))
)");
    FakeState st;
    const std::unique_ptr<ModScripts> ms = m.start(st);
    check(ms->running() == 1, "das Skript lief durch: " + joined(ms->messages()));
    check(ms->output().size() == 7, "sieben Zeilen: " + joined(ms->output()));
    if (ms->output().size() < 7) return;
    check(ms->output()[0] == "box: present ",
          "kein io, os, require, dofile, loadfile, debug, package: " + ms->output()[0]);
    check(ms->output()[1] == "box: random nil nil dump nil",
          "math.random, randomseed und string.dump fehlen: " + ms->output()[1]);
    check(ms->output()[2] == "box: api 1", "engine.api ist die Version der Schnittstelle");
    check(ms->output()[3] == "box: bytecode nil nil", "load nimmt keinen Bytecode, auch nicht mit Modus b");
    check(ms->output()[4] == "box: gc false", "__gc wird abgelehnt");
    check(ms->output()[5] == "box: open false", "Dateien öffnen geht nicht");
    check(ms->output()[6] == "box: rand 1", "engine.random liefert den Zufall der Engine");
}

SILVER_TEST(mods_lua_fault_of_one_mod_stops_only_that_mod) {
    Mods m("lua_faults");
    m.add("boom", "engine.register_handler('on_tick', function(t) error('boom ' .. t) end)");
    m.add("loop", "engine.register_handler('on_tick', function(t) while true do end end)");
    m.add("good", "engine.register_handler('on_tick', function(t) engine.log('tick ' .. t) end)");
    m.add("syntax", "this is not lua");
    FakeState st;
    const std::unique_ptr<ModScripts> ms = m.start(st);
    check(ms->running() == 3 && ms->stopped() == 1, "ein Syntaxfehler im Skript stoppt nur diesen Mod");
    for (int t = 1; t <= 3; ++t) ms->tick(t);
    check(ms->running() == 1 && ms->stopped() == 3,
          "Fehler und Befehlsgrenze stoppen ihre Mods, der gute läuft weiter");
    check(joined(ms->output()) == "good: tick 1|good: tick 2|good: tick 3|",
          "der gute Mod bekam jeden Takt: " + joined(ms->output()));
    const std::string all = joined(ms->messages());
    check(all.find("boom stopped") != std::string::npos && all.find("loop stopped") != std::string::npos &&
              all.find("instruction limit") != std::string::npos && all.find("syntax stopped") != std::string::npos,
          "jede Meldung nennt den Mod: " + all);
    check(ms->messages().size() == 3, "jeder gestoppte Mod wird genau einmal gemeldet: " + all);
}

SILVER_TEST(mods_lua_misuse_stops_the_mod) {
    Mods m("lua_misuse");
    m.add("typo", "engine.register_handler('on_frame', function() end)");  // gibt es nicht: Tippfehler fallen auf
    m.add("args", "engine.register_handler('on_tick', function() ui.text('a') end)");
    m.add("kind", "engine.register_handler('on_tick', function() hero.heal('x', 1) end)");
    m.add("fine", "engine.register_handler('on_tick', function() engine.log('ok') end)");
    FakeState st;
    const std::unique_ptr<ModScripts> ms = m.start(st);
    ms->tick(1);
    check(ms->running() == 1 && ms->stopped() == 3, "unbekanntes Ereignis, falsche Argumente: nur diese Mods stehen");
    check(joined(ms->output()) == "fine: ok|", "der Rest läuft: " + joined(ms->output()));
}

SILVER_TEST(mods_lua_event_order_and_randomness_are_deterministic) {
    const std::string script =
        "engine.register_handler('on_tick', function(t) engine.log(t .. ' ' .. engine.random(1, 1000000)) end)";
    auto run = [&](uint32_t seed, const std::string& name) {
        Mods m(name);
        m.add("upper", script);  // erste Zeile der load_order: gewinnt bei den Dateien
        m.add("lower", script);  // letzte Zeile: läuft bei Ereignissen zuerst
        FakeState st;
        const std::unique_ptr<ModScripts> ms = m.start(st, seed);
        for (int t = 1; t <= 3; ++t) ms->tick(t);
        return ms->output();
    };
    const std::vector<std::string> a = run(1, "lua_det_a"), b = run(1, "lua_det_b"), c = run(2, "lua_det_c");
    check(a.size() == 6 && a == b, "gleiche Mods, gleicher Startwert: gleiche Ausgabe und Zahlen");
    check(a != c, "anderer Startwert: andere Zahlen");
    check(a[0].rfind("lower: ", 0) == 0 && a[1].rfind("upper: ", 0) == 0,
          "der unterste Mod der Liste läuft zuerst, der oberste zuletzt: " + a[0] + " / " + a[1]);
    check(a[0].substr(a[0].rfind(' ')) != a[1].substr(a[1].rfind(' ')), "jeder Mod hat seine eigene Zufallsfolge");
}

SILVER_TEST(mods_lua_text_overlay) {
    Mods m("lua_text");
    m.add("txt", R"(
engine.register_handler("on_tick", function(t)
  ui.text(10, 20, "Gr\xC3\xB6\xC3\x9Fe")
  ui.text(-5, 7, "euro \xE2\x82\xAC")
  if t == 2 then for i = 1, 50 do ui.text(i, i, "x") end ui.text(0, 0, string.rep("y", 500)) end
end)
)");
    FakeState st;
    const std::unique_ptr<ModScripts> ms = m.start(st);
    ms->begin_step();
    ms->tick(1);
    check(ms->texts().size() == 2 && ms->texts()[0].x == 10 && ms->texts()[0].y == 20 &&
              ms->texts()[0].text ==
                  "Gr\xF6\xDF"
                  "e",
          "UTF-8 wird zur Schrift des Spiels (Windows-1252)");
    check(ms->texts()[1].x == -5 && ms->texts()[1].text == "euro ?", "was die Schrift nicht kennt, wird '?'");
    ms->begin_step();
    check(ms->texts().empty(), "begin_step lässt die Texte des letzten Schritts verfallen");
    ms->tick(2);
    check(ms->texts().size() == kMaxTexts, "höchstens so viele Texte je Schritt");
    check(utf8_to_font_text("\xC3\xA4\xE2\x82\xAC\xFF") == "\xE4??",
          "Umwandlung: ä bleibt, Euro und kaputte Bytes werden '?'");
}

SILVER_TEST(mods_lua_keys_only_the_free_ones) {
    Mods m("lua_keys");
    m.add("key", "engine.register_handler('on_key', function(k) engine.log(k) end)");
    FakeState st;
    const std::unique_ptr<ModScripts> ms = m.start(st, 1, {"F4", "Insert"});
    ms->key("F4");
    ms->key("F10");
    ms->key("Enter");
    ms->key("Insert");
    check(joined(ms->output()) == "key: F4|key: Insert|",
          "nur die freigegebenen Tasten gehen an Mods: " + joined(ms->output()));
    const std::vector<int> codes = mod_key_codes(0x79);
    check(std::find(codes.begin(), codes.end(), 0x79) == codes.end() &&
              std::find(codes.begin(), codes.end(), 0x73) != codes.end(),
          "die Taste des internen Menüs gehört nie den Mods, F4 schon");
    check(mod_key_codes(0x73).size() == mod_key_codes(0x79).size(), "immer genau eine Taste weniger als wählbar sind");
}

SILVER_TEST(mods_lua_script_problems_do_not_crash) {
    const TempDir tmp("lua_problems");
    const std::string dir = tmp.sub("mods");
    write_mod(dir, "noapi", "[mod]\nname = NoApi\nscript = main.lua\n", {{"main.lua", "engine.log('no')"}});
    write_mod(dir, "gone", "[mod]\nname = Gone\nscript = main.lua\napi = 1\n");
    write_mod(dir, "data", "[mod]\nname = Data\n");
    write_mod(dir, "bom", "[mod]\nname = Bom\nscript = main.lua\napi = 1\n",
              {{"main.lua",
                "\xEF\xBB\xBF"
                "engine.log('bom ok')"}});
    write_text(path_join(dir, "load_order.txt"), "noapi\ngone\ndata\nbom\n");
    FakeState st;
    const std::shared_ptr<const ModSet> set = ModSet::load(dir, LoadMode::Normal);
    const ModScripts ms(*set, st, 1, {});
    check(ms.running() == 1 && ms.stopped() == 2, "ohne api und ohne Datei: gemeldet und nicht geladen");
    check(joined(ms.output()) == "Bom: bom ok|",
          "ein BOM am Anfang der Datei stört nicht, reine Datenmods haben kein Skript");
}

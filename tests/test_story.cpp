// Handlung (docs/module-handlung.md) ohne Fenster: Erreichbarkeit aller Räume über Ausgänge, Skript-Raumwechsel und
// Raumvarianten mit dem Raumlader des Kerns; je Gebiet ein Probe-Übergang aus einem Raum im passenden Zustand;
// Vorspiel; Varianten laden; Klickflächen; Filme und Spielende; Weltkarte; Spielstand mit Variante, Zuständen und
// Raumgedächtnis; Ablauf mit Filmen aus Skripten.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <queue>
#include <set>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/script.h"
#include "check.h"
#include "game/char_script.h"
#include "game/combat.h"
#include "core/file.h"
#include "game/animation_set.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "gamedata/game_database.h"
#include "game/savegame.h"
#include "game/shell_flow.h"
#include "game/story.h"
#include "script/game_vars.h"
#include "script/vm.h"
#include "world/exits.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

std::string num(long long n) { return std::to_string(n); }
std::string zone_of(const std::string& room) { return room.substr(0, room.find('/')); }

uint32_t global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b)
        if (global_var_name(b) && std::string(global_var_name(b)) == name) return b;
    return 0;
}

// Spielt Takte wie ein geduldiger Spieler: Filme laufen sofort durch (auto_movies), Zeilen ohne Sprache werden nach
// 2 s weitergeklickt, Fragen mit Ja beantwortet, Gefährtenwahl bestätigt, Händler geschlossen. Optional: alle 100
// Takte die Klickflächen des Raums anklicken, Gegner entfernen (Kampf gewonnen), Helden heilen (Proben, die Raumwechsel
// prüfen und nicht den Kampf: seit dem Kampf-Baustein greifen Gegner unterwegs an), eigener Eingriff je Takt.
struct Driver {
    GameSession& s;
    std::vector<std::string> movies;
    std::vector<std::string> rooms;
    uint32_t serial = 0;
    int same = 0;
    bool auto_movies = true;
    bool zones = false;
    bool kill = false;
    bool heal = false;
    bool fight = false;  // wie ein Spieler zuschlagen: nächster handelnder Gegner, solange der Spieler führt (273 = 1)
    std::function<void(Driver&)> each;
    int n = 0;

    explicit Driver(GameSession& g) : s(g) { rooms.push_back(g.room().name); }

    int32_t data(uint32_t w) const { return w < s.vm().data_words() ? s.vm().data_var(w) : 0; }

    void step() {
        if (auto_movies && !s.story().movie().empty()) {
            movies.push_back(s.story().movie());
            s.finish_movie();
        }
        const DialogRunner& d = s.dialog();
        if (d.serial() != serial) serial = d.serial(), same = 0;
        else ++same;
        switch (d.phase()) {
        case DialogPhase::Line:
            if (same > 40) s.submit(Command::simple(Command::Kind::DialogNext)), same = 0;
            break;
        case DialogPhase::Question:
            if (same > 5) s.submit(Command::dialog_answer(true)), same = 0;
            break;
        case DialogPhase::ChooseHeroes:
            if (same > 5) s.submit(Command::dialog_heroes(d.hero_candidates())), same = 0;
            break;
        case DialogPhase::Trade:
            if (same > 5) s.submit(Command::simple(Command::Kind::DialogClose)), same = 0;
            break;
        default: break;
        }
        ++n;
        if (zones && n % 100 == 50 && !d.active())
            for (const RoomZone& z : s.room().zones) s.story().click_zone(z.type);
        if (kill && n > 100)
            for (const auto& kv : s.actors())
                if (kv.second.enemy) s.actor_mut(kv.first)->gone = true;
        if (heal && s.combat())
            for (const PartyMember& m : s.party())
                if (const Actor* a = s.actor(m.handle))
                    if (!a->dead && a->hp < a->hp_max) s.combat()->heal(m.handle, a->hp_max);
        if (fight && s.combat() && s.input_system() == 1 && !d.blocks_input() && n % 4 == 0)
            if (const Actor* h = s.primary_actor())
                if (const int32_t foe = s.combat()->nearest_hostile(h->handle, 100000, 0, true))
                    s.submit(Command::act(Command::Action::Slash, foe));
        if (each) each(*this);
        s.tick();
        if (s.has_room() && s.room().name != rooms.back()) rooms.push_back(s.room().name);
    }
    // Bis pred wahr ist oder max Takte vorbei sind; true, wenn pred eintrat.
    bool run(int max, const std::function<bool()>& pred) {
        for (int i = 0; i < max; ++i) {
            if (pred()) return true;
            if (s.story().ended()) return pred();
            if (!auto_movies && !s.story().movie().empty()) return pred();
            step();
        }
        return pred();
    }
    std::string path() const {
        std::string p;
        for (const std::string& r : rooms) p += (p.empty() ? "" : " > ") + r;
        return p;
    }
};

// Durchläuft alle Anweisungen eines Skripts: Aufrufe (Funktion, Argumente als Zeichenkette oder leer) und Vergleiche
// einer globalen Spielvariable mit einer Zahl.
struct ScriptWalk {
    const ScriptFile* f = nullptr;
    std::function<void(uint32_t fn, const std::vector<std::string>& str_args)> on_call;
    uint32_t compare_global = 0;
    std::set<int32_t> compared;

    std::string text(const ScriptExpr& e) const {
        if (e.items.size() != 1 || e.items[0].kind != ScriptItemKind::Operand) return std::string();
        const ScriptOperand& o = e.items[0].operand;
        if (o.kind != ScriptOperandKind::AddrOf) return std::string();
        return f->data_string(o.value);
    }
    void expr(const ScriptExpr& e) {
        for (size_t i = 0; i < e.items.size(); ++i) {
            const ScriptExprItem& it = e.items[i];
            if (i + 2 < e.items.size() && it.kind == ScriptItemKind::Operand &&
                it.operand.kind == ScriptOperandKind::GameVar && it.operand.value == 2 && it.operand.b == compare_global &&
                e.items[i + 1].kind == ScriptItemKind::Compare && e.items[i + 2].kind == ScriptItemKind::Int)
                compared.insert(e.items[i + 2].value);
            if (it.kind == ScriptItemKind::Operand) operand(it.operand);
            for (const ScriptExpr& r : it.rhs) expr(r);
        }
    }
    void operand(const ScriptOperand& o) {
        if (o.kind == ScriptOperandKind::Call && on_call) {
            std::vector<std::string> args;
            for (const ScriptExpr& a : o.args) args.push_back(text(a));
            on_call(o.value, args);
        }
        for (const ScriptExpr& a : o.args) expr(a);
    }
    void stmts(const std::vector<ScriptStmt>& body) {
        for (const ScriptStmt& st : body) {
            if (st.kind == ScriptStmtKind::Call || st.kind == ScriptStmtKind::Assign) operand(st.target);
            if (!st.expr.items.empty()) expr(st.expr);
            stmts(st.body);
        }
    }
    void run(const ScriptFile& file) {
        f = &file;
        for (const Script& sc : file.scripts)
            if (sc.parent < 0) stmts(sc.body);
    }
};

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// Skript eines Raums (leer, wenn es keins gibt).
bool room_script(const GameData& data, const std::string& room, std::vector<uint8_t>& bytes, ScriptFile& out) {
    const std::string name = room.substr(room.find('/') + 1);
    const std::string p = data.path("levels/" + room + "/" + name + ".sct");
    if (!file_exists(p)) return false;
    bytes = read_file(p);
    out = parse_script({bytes.data(), bytes.size()});
    return true;
}

// Varianten n > 0 eines Raums aus den Dateinamen rep<n>.pak.
std::vector<int> variants_of(const GameData& data, const std::string& room) {
    std::vector<int> out;
    for (const std::string& p : data.room_paks(room)) {
        const std::string l = lower(p);
        const size_t a = l.rfind("rep");
        if (a == std::string::npos || l.size() < 4 || l.compare(l.size() - 4, 4, ".pak") != 0) continue;
        const int n = std::atoi(l.c_str() + a + 3);
        if (n > 0) out.push_back(n);
    }
    return out;
}

}  // namespace

// Neues Spiel: Vorspiel in verdante/dockside Zustand 1 ohne David, dann 230 nach davhouse act1, wo David entsteht.
SILVER_TEST_DATA(story_prologue) {
    GameData data(game_dir);
    GameSession s(data);
    s.new_game();
    check(s.room().name == "verdante/dockside" && s.party().empty(), "neues Spiel: Vorspiel in verdante/dockside, noch ohne David");
    Driver d(s);
    const bool home = d.run(4000, [&] { return s.room().name == GameSession::kHomeRoom; });
    check(home, "Vorspiel endet per 230 in verdante/davhouse (" + d.path() + ", Takt " + num(s.ticks()) + ")");
    const Actor* david = s.primary_actor();
    check(david && lower_ascii(david->id) == "hdavid" && david->handle_id == 65536 && s.party().size() == 1,
          "davhouse act1 legt David an, er ist primärer Held");
    check(s.vars().scene_field("verdante/davhouse", GameVars::kRoomState) == 1 && s.exit_blocked(0) && s.exit_blocked(1),
          "davhouse Zustand 1 (act1), Ausgänge 0 und 1 gesperrt");
    check(s.vars().scene_field("verdante/dockside", GameVars::kRoomState) == 2 &&
              s.vars().scene_field("verdante/dockside", 4) == 1,
          "dockside on_exit: Zustand 2 und Variante rep1 für den nächsten Besuch");
    check(s.story().entry_door() == -1, "Ankunft per 230 ohne Tür (get_entry_door -1)");
    int enemies = 0;
    for (const auto& kv : s.actors()) enemies += kv.second.enemy ? 1 : 0;
    check(enemies >= 1, "Übungskampf beginnt: Großvater angelegt");
    check(s.vm().stats().aborted == 0, "kein Skriptabbruch");
}

// Raumvarianten: rep<n>.pak wird beim Betreten nach Raumfeld +4 geladen.
SILVER_TEST_DATA(story_variants) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    size_t rooms = 0, ok = 0;
    for (const std::string& r : list_rooms(data)) {
        for (int n : variants_of(data, r)) {
            ++rooms;
            std::unique_ptr<Room> room = load_room(data, levels, r, n);
            const std::string want = "rep" + num(n) + ".pak";
            const std::string got = lower(room->pak_path);
            if (room->variant == n && got.size() >= want.size() && got.compare(got.size() - want.size(), want.size(), want) == 0)
                ++ok;
        }
    }
    check(rooms >= 26 && ok == rooms, "alle " + num(rooms) + " Varianten laden ihr rep<n>.pak (" + num(ok) + ")");
    // rain/cld_rd_3: nur rep1 hat einen Ausgang nach rain/fld_kngt (Weg nach chains).
    auto has_exit = [&](int variant, const std::string& target) {
        std::unique_ptr<Room> room = load_room(data, levels, "rain/cld_rd_3", variant);
        for (const RoomExit& e : room->exits)
            if (e.target == target) return true;
        return false;
    };
    check(!has_exit(0, "rain/fld_kngt") && has_exit(1, "rain/fld_kngt"),
          "rain/cld_rd_3: Ausgang nach rain/fld_kngt nur in rep1.pak");
    // Im Spiel: 280 bzw. das Raumfeld wirkt beim nächsten Betreten.
    GameSession s(data);
    s.start_in("rain/rain_loc");
    s.vars().set_scene_field("rain/cld_rd_3", 4, 1);
    s.debug_goto("rain/cld_rd_3");
    bool exit_ok = false;
    for (const RoomExit& e : s.room().exits) exit_ok = exit_ok || e.target == "rain/fld_kngt";
    check(s.room().variant == 1 && exit_ok, "Raum mit Raumfeld +4 = 1 betreten: rep1.pak mit Ausgang nach fld_kngt");
}

// Klickflächen: jeder Raum, dessen Skript global_zone_type mit n vergleicht, hat eine Fläche mit Low-Byte 4 und Art n.
SILVER_TEST_DATA(story_zones) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    const uint32_t gzt = global_index("global_zone_type");
    size_t rooms = 0, ok = 0;
    std::string list;
    for (const std::string& r : list_rooms(data)) {
        std::vector<uint8_t> bytes;
        ScriptFile f;
        if (!room_script(data, r, bytes, f)) continue;
        ScriptWalk w;
        w.compare_global = gzt;
        w.run(f);
        if (w.compared.empty()) continue;
        ++rooms;
        std::unique_ptr<Room> room = load_room(data, levels, r);
        std::set<int32_t> have;
        for (const RoomZone& z : room->zones) have.insert(z.type);
        bool all = true;
        for (int32_t v : w.compared) all = all && have.count(v);
        if (all) ++ok;
        list += " " + r;
    }
    std::printf("     Räume mit global_zone_type:%s\n", list.c_str());
    check(rooms >= 9 && ok == rooms, "Klickflächen: " + num(ok) + " von " + num(rooms) +
                                         " Räumen mit global_zone_type-Vergleich haben eine Fläche (Low-Byte 4) dieser Art");
    std::unique_ptr<Room> boil = load_room(data, levels, "gno/boilarea");
    check(boil->zones.empty(), "gno/boilarea (fragt global_zone_type nicht ab) hat keine Klickfläche");
}

// Erreichbarkeit mit dem Raumlader des Kerns: Ausgänge aller Varianten, Skript-Raumwechsel 230 und 193. Start ist das
// Vorspiel (verdante/dockside).
SILVER_TEST_DATA(story_reach) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    std::map<std::string, std::set<std::string>> edges;
    size_t script_edges = 0, variant_edges = 0;
    const std::vector<std::string> rooms = list_rooms(data);
    for (const std::string& r : rooms) {
        std::vector<int> vs = variants_of(data, r);
        vs.insert(vs.begin(), 0);
        std::set<std::string> main_targets;
        for (int v : vs) {
            std::unique_ptr<Room> room = load_room(data, levels, r, v);
            for (const RoomExit& e : room->exits) {
                if (e.target.empty()) continue;
                if (v == 0) main_targets.insert(e.target);
                else if (!main_targets.count(e.target)) ++variant_edges;
                edges[r].insert(e.target);
            }
            if (v != 0 || !room->has_script) continue;
            ScriptWalk w;
            w.on_call = [&](uint32_t fn, const std::vector<std::string>& a) {
                int zi = fn == 230 ? 0 : fn == 193 ? 1 : -1;
                if (zi < 0 || a.size() < size_t(zi + 2) || a[zi].empty() || a[zi + 1].empty()) return;
                edges[r].insert(lower(a[zi]) + "/" + lower(a[zi + 1]));
                ++script_edges;
            };
            w.run(room->script);
        }
    }
    std::set<std::string> seen{GameSession::kNewGameRoom};
    std::queue<std::string> todo;
    todo.push(GameSession::kNewGameRoom);
    while (!todo.empty()) {
        const std::string r = todo.front();
        todo.pop();
        for (const std::string& t : edges[r])
            if (seen.insert(t).second) todo.push(t);
    }
    std::string missing;
    size_t lost = 0, in_table = 0;
    for (const std::string& r : rooms) {
        int zi = 0, ri = 0;
        if (!levels.find(r, zi, ri)) continue;
        ++in_table;
        if (!seen.count(r)) ++lost, missing += " " + r;
    }
    std::printf("     %zu Skript-Raumwechsel (230, 193), %zu Ausgänge nur in Varianten; unerreichbar:%s\n", script_edges,
                variant_edges, missing.c_str());
    check(lost == 2 && missing == " lmetalon/boarbod2 rain/cloud_rd",
          "Erreichbarkeit vom Vorspiel: " + num(in_table - lost) + " von " + num(in_table) +
              " Räumen aus levels.sct, unerreichbar nur" + missing);
}

// Je Gebiet ein Übergang: Raum im passenden Zustand, Skript läuft (Spieler wie Driver), Raumwechsel ins Zielgebiet.
// Wo der einzige Weg hinein ein Ausgang ist (atro, chains, gno, monarea), geht die Gruppe durch ihn.
SILVER_TEST_DATA(story_probes) {
    GameData data(game_dir);
    struct Probe {
        const char* zone;
        const char* room;
        int state;
        int ticks;
        const char* how;
        std::function<void(Driver&)> setup;
    };
    // Lage aus dem Datenabschnitt von atro/atro4 (scroll_position laut silver-sct): Teleport nach Deadgate, sobald ein
    // Held höchstens 200 entfernt steht (func_ab = 171).
    const Vec3 atro_tele{-2816, 2860, -2652};
    auto use_exit_to = [](const char* zone) {
        return [zone](Driver& d) {
            for (const RoomExit& e : d.s.room().exits)
                if (zone_of(e.target) == zone) {
                    d.s.submit(Command::use_exit(e.exit, true));
                    return;
                }
        };
    };
    const Probe probes[] = {
        {"verdante", "monarea/gallery2", 1, 200, "230", nullptr},
        {"haven", "gno/teleroom", 2, 3000, "Klickfläche 18, Film BOAT2, 230", [](Driver& d) { d.zones = true; }},
        {"rain", "haven/h_camptp", 2, 3000, "230 nach S_DUKREB", nullptr},
        {"lmetalon", "haven/h_camptp", 9, 3000, "230 nach ACT_9 (8 Kugeln)", nullptr},
        {"palace", "rain/wizard", 2, 3000, "Klickfläche 18, Floß, 230", [](Driver& d) { d.zones = true; }},
        {"spires", "palace/s_throne", 1, 3000, "230", nullptr},
        {"deadgate", "atro/atro4", 2, 3000, "Held am Teleporter, 230",
         [&](Driver& d) {
             d.each = [&](Driver& dd) {
                 if (dd.n == 30) dd.s.submit(Command::move_to(atro_tele, true));
             };
         }},
        {"outro", "palace/nether", 1, 4000, "Kampf gewonnen (Werkzeug), 230",
         [](Driver& d) {
             // Probe für den Raumwechsel, nicht für den Kampf (den spielt story_final_battles): bei Datenwort 0 = 10
             // weiter bei 11, Gegner entfernt.
             d.kill = true;
             d.each = [](Driver& dd) {
                 if (dd.data(0) == 10 && dd.n > 50) dd.s.debug_set_script_var(0, 11);
             };
         }},
        {"winter", "haven/h_sentl", 1, 2000, "Ausgang", nullptr},
        {"gno", "haven/h_to_gno", 1, 2000, "Ausgang", nullptr},
        {"atro", "deadgate/boneyard", 1, 2000, "Ausgang", nullptr},
        {"chains", "rain/jack3", 1, 2000, "Ausgang", nullptr},
        {"monarea", "verdante/monkcave", 1, 2000, "Ausgang", nullptr},
    };
    std::set<std::string> reached;
    for (const Probe& p : probes) {
        GameSession s(data);
        s.start_in(p.room, -1, p.state);
        Driver d(s);
        if (p.setup) p.setup(d);
        if (std::string(p.how) == "Ausgang") {
            d.heal = true;
            auto go = use_exit_to(p.zone);
            d.each = [go](Driver& dd) {
                if (dd.n % 200 == 20 && !dd.s.dialog().active()) go(dd);
            };
        }
        const bool ok = d.run(p.ticks, [&] { return zone_of(s.room().name) == p.zone && d.rooms.size() > 1; });
        std::string mv;
        for (const std::string& m : d.movies) mv += " " + m;
        if (ok) reached.insert(p.zone);
        if (!ok && s.primary_actor()) {
            const Actor& h = *s.primary_actor();
            std::printf("     Held: HP %d, tot %d, im Kampf %d, Ausgang %d, Weg %zu\n", int(h.hp), int(h.dead), int(h.engaged),
                        h.pending_exit, h.path.size());
        }
        check(ok, std::string(p.zone) + ": " + p.room + " Zustand " + num(p.state) + " (" + p.how + "): " + d.path() +
                      " nach " + num(s.ticks()) + " Takten" + (mv.empty() ? "" : ", Filme:" + mv));
        if (std::string(p.zone) == "haven")
            check(d.movies.size() == 1 && d.movies[0] == "intro/boat2.smk", "gno/teleroom spielt BOAT2 vor dem Wechsel");
    }
    check(reached.size() == 13, "alle 13 Gebiete über einen Probe-Übergang erreicht (" + num(reached.size()) + ")");
}

// 193 send_char_to_scene: in chains/cells geht David mit char_exit_door (44) durch Ausgang 2 und wird zugleich nach
// winter/palace33 geschickt. Der Weg dorthin im Skript braucht den ganzen Kerker (Dialoge, Herzog); hier der
// Mechanismus des Kerns: unterwegs zum Ausgang umgelenkt, sonst sofort.
SILVER_TEST_DATA(story_send_char) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("chains/cells", -1, 1);
    for (int i = 0; i < 5; ++i) s.tick();
    const RoomExit* e = nullptr;
    for (const RoomExit& x : s.room().exits)
        if (!x.target.empty() && !e) e = &x;
    check(e != nullptr, "chains/cells hat einen Ausgang");
    if (!e) return;
    const std::string exit_target = e->target;
    s.submit(Command::use_exit(e->exit, true));
    s.tick();
    s.story().send_char(s.primary_actor()->handle, "winter/palace33", 65539);
    Driver d(s);
    d.heal = true;
    // Ein Treffer (Trefferanimation, combat.cpp play_combat_anim) löscht das Ausgangsziel, die Umlenkung bleibt
    // vorgemerkt: wie ein Spieler den Ausgang erneut anklicken.
    const int exit_no = e->exit;
    d.each = [exit_no](Driver& dd) {
        const Actor* h = dd.s.primary_actor();
        if (dd.n % 50 == 0 && h && !h->dead && h->pending_exit < 0) dd.s.submit(Command::use_exit(exit_no, true));
    };
    const bool ok = d.run(1500, [&] { return s.room().name != "chains/cells"; });
    if (!ok && s.primary_actor())
        std::printf("     Held: HP %d, tot %d, im Kampf %d, Ausgang %d\n", int(s.primary_actor()->hp),
                    int(s.primary_actor()->dead), int(s.primary_actor()->engaged), s.primary_actor()->pending_exit);
    check(ok && s.room().name == "winter/palace33" && s.story().entry_door() == -1,
          "Held auf dem Weg zum Ausgang (nach " + exit_target + ") kommt in winter/palace33 an (" + d.path() + ")");
    GameSession t(data);
    t.start_in("chains/cells", -1, 1);
    t.story().send_char(t.primary_actor()->handle, "winter/palace33", 65539);
    t.tick();
    check(t.room().name == "winter/palace33", "ohne Ausgang: Wechsel am Ende des Takts");
}

// Filme aus Skripten und Spielende: outro/e_onship spielt OUT2.AVI, die Logik steht, dann OUTCOMP.AVI und end_game.
SILVER_TEST_DATA(story_movies_end) {
    GameData data(game_dir);
    struct Sink : MovieSink {
        std::vector<std::string> movies;
        int ended = 0;
        void play_movie(const std::string& rel) override { movies.push_back(rel); }
        void game_completed() override { ++ended; }
    } sink;
    GameSession::Sinks sinks;
    sinks.movie = &sink;
    GameSession s(data, sinks);
    s.start_in("outro/e_onship", -1, 1);
    s.add_hero("hsekune");  // Gruppe wie im Spiel: VAR_1 und VAR_2 des Raumskripts sind die Gefährten, nicht David
    s.add_hero("hjug");
    s.debug_goto("outro/e_onship", 1);  // Raum neu betreten: SCRIPT_7 liest die Gruppe beim Laden
    Driver d(s);
    d.auto_movies = false;
    d.run(600, [&] { return !s.story().movie().empty(); });
    check(s.story().movie() == "intro/out2.avi" && sink.movies.size() == 1, "e_onship: Film intro/out2.avi über MovieSink");
    const uint32_t active = global_index("MovieActive");
    const int64_t t0 = s.ticks();
    const uint64_t h0 = s.state_hash();
    for (int i = 0; i < 20; ++i) s.tick();
    check(s.ticks() == t0 && s.state_hash() == h0 && s.vars().global(active) == 1,
          "während des Films kein Takt, MovieActive = 1");
    s.finish_movie();
    check(s.vars().global(active) == 0, "Film zu Ende: MovieActive = 0");
    // Die Figuren erreichen ihre Plätze über Befehlslisten (277, game/char_script.h): kein Werkzeug nötig (Karte 3292).
    d.auto_movies = true;
    d.run(3000, [&] { return s.story().ended(); });
    int halted = 0;
    for (const PartyMember& m : s.party()) halted += s.charscripts().halted(m.handle) ? 1 : 0;
    check(halted == 3, "alle drei Listen erreichen ihr Ende (Opcode 8, Handschlag über VAR_5 bis VAR_9)");
    check(d.movies.size() == 1 && d.movies[0] == "intro/outcomp.avi", "danach Film intro/outcomp.avi");
    check(s.story().ended() && sink.ended == 1, "end_game (38) meldet das Ende über MovieSink");
    const int64_t t1 = s.ticks();
    for (int i = 0; i < 10; ++i) s.tick();
    check(s.ticks() == t1, "nach dem Ende steht die Logik");
    check(!can_save(s), "nach dem Ende kein Speichern");
}

// Weltkarte: 29 Orte aus map.sct, Ankunftsausgang je Ort mit Türsatz; Reise nur mit Karte zu besuchten Orten.
SILVER_TEST_DATA(story_map) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    const std::vector<MapPlace> places = load_map_places(data);
    size_t ok = 0;
    for (const MapPlace& m : places) {
        std::unique_ptr<Room> r = load_room(data, levels, m.room);
        Arrival a;
        if (r->exit(m.entry) && find_arrival(r->walk, m.entry, a)) ++ok;
    }
    check(places.size() == 29 && ok == 29, "Karte: 29 Orte, Wort 2 ist bei allen ein Ausgang mit Türsatz (" + num(ok) + ")");
    int turt = -1, camp = -1;
    for (size_t i = 0; i < places.size(); ++i) {
        if (places[i].room == "winter/turt") turt = int(i);
        if (places[i].room == "haven/h_campbt") camp = int(i);
    }
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);  // Zustand 2: ohne die Tür-Szene des ersten Besuchs (game_group_walk)
    for (int i = 0; i < 5; ++i) s.tick();
    check(!s.travel(turt), "ohne Karte keine Reise");
    s.story().give_map();
    check(!s.travel(turt), "Reise zu einem unbesuchten Ort abgelehnt");
    s.debug_goto("winter/turt");
    s.debug_goto("gno/boilarea");
    for (int i = 0; i < 5; ++i) s.tick();
    std::vector<bool> v = s.story().visited_places();
    check(v.size() == 29 && v[size_t(turt)] && !v[size_t(camp)], "besuchte Orte: winter/turt ja, haven/h_campbt nein");
    const bool travelled = s.travel(turt);
    check(travelled && s.room().name == "winter/turt" && s.story().entry_door() == -1,
          "Reise nach winter/turt: Raumwechsel sofort, get_entry_door -1");
    Arrival a;
    const Actor* p = s.primary_actor();
    const bool at_door = p && find_arrival(s.room().walk, places[size_t(turt)].entry, a) &&
                         std::fabs(p->position.x - a.start.x) + std::fabs(p->position.z - a.start.z) < 100 && !p->path.empty();
    check(at_door, "Ankunft am Ausgang " + num(places[size_t(turt)].entry) + " aus map.sct (Türsatz B, geht nach C)");
}

// Spielstand: Variante, Raumzustände, Raumgedächtnis, Karte und Handlung kommen exakt zurück.
SILVER_TEST_DATA(story_savegame) {
    GameData data(game_dir);
    auto setup = [](GameSession& s) {
        s.start_in("rain/rain_loc");
        s.vars().set_scene_field("rain/cld_rd_3", 4, 1);
        s.vars().set_scene_field("haven/h_camptp", GameVars::kRoomState, 5);
        s.story().give_map();
        s.story().keep_char("hsekune");  // 51 (Version 9)
        s.debug_goto("rain/cld_rd_3", 2);
    };
    GameSession a(data);
    setup(a);
    Driver da(a);
    da.run(60, [] { return false; });
    while (!can_save(a)) a.tick();
    const std::vector<uint8_t> st = save_session(a);
    GameSession b(data);
    b.start_in("gno/boilarea");
    load_session(b, {st.data(), st.size()});
    check(b.room().name == "rain/cld_rd_3" && b.room().variant == 1, "geladen: rain/cld_rd_3 in Variante rep1");
    check(b.state_hash() == a.state_hash() && save_session(b) == st, "Zustand gleich, Byte für Byte");
    check(b.vars().scene_field("haven/h_camptp", GameVars::kRoomState) == 5 && b.story().map_available() &&
              b.story().visited("rain/rain_loc") && b.story().entry_door() == a.story().entry_door(),
          "Raumzustand, Karte, besuchte Räume, Eingangstür");
    Driver db(b);
    da.run(300, [] { return false; });
    db.run(300, [] { return false; });
    check(a.state_hash() == b.state_hash() && a.room().name == b.room().name,
          "300 Takte weiter: beide gleich (" + a.room().name + ")");
    check(b.story().take_kept_chars() == std::vector<std::string>{"hsekune"}, "gemerkter Gefährte mitgeladen");
}

// Ablauf ohne Fenster: Film aus einem Skript führt zurück ins Spiel, end_game zum Abspann und ins Hauptmenü.
SILVER_TEST(story_shell) {
    using Kind = ShellFlow::Request::Kind;
    ShellFlow f;
    f.start(false);
    f.movie_finished();
    f.new_game();
    f.take_requests();
    f.play_game_movie("intro/boat2.smk");
    std::vector<ShellFlow::Request> r = f.take_requests();
    check(f.state() == ShellFlow::State::Movie && r.size() == 1 && r[0].kind == Kind::PlayMovie &&
              r[0].movie == "intro/boat2.smk",
          "Skriptfilm: Zustand Film, Auftrag PlayMovie");
    f.escape();
    r = f.take_requests();
    check(f.state() == ShellFlow::State::Playing && f.in_game() && r.size() == 1 && r[0].kind == Kind::GameMovieDone,
          "Film übersprungen: zurück ins Spiel, Auftrag GameMovieDone");
    f.game_completed();
    r = f.take_requests();
    check(f.state() == ShellFlow::State::Movie && f.movie() == ShellFlow::kEndMovie && r.size() == 2 &&
              r[0].kind == Kind::EndGame,
          "end_game: Spiel beendet, Abspann");
    f.movie_finished();
    check(f.state() == ShellFlow::State::MainMenu && f.take_requests().empty(), "nach dem Abspann Hauptmenü");
}

// Die Endkämpfe laufen allein über die Raumskripte (Karte 3293): Thronsaal mit Williams Tod, Silber und Kugel, Nemesis,
// Apocalypse in palace/nether und das Finale bis zum Abspann. David startet allein und schlägt zu, solange der Spieler
// führt; sonst greift der Test nicht ein (kein Töten, kein Heilen, keine Skriptvariable).
SILVER_TEST_DATA(story_final_battles) {
    GameData data(game_dir);
    const GameDatabase db = load_game_database(data);
    ItemSystem items(db, load_items_data(data));
    GameSession::Sinks sinks;
    sinks.items = &items;
    GameSession s(data, sinks);
    s.start_in("palace/s_throne", -1, 3);
    Driver d(s);
    d.fight = true;
    int apocalypse_hp = -1;
    d.each = [&](Driver& dd) {
        for (const auto& kv : dd.s.actors())
            if (kv.second.id == "fapocalyp" && dd.s.input_system() == 1) apocalypse_hp = kv.second.hp;
    };
    d.run(30000, [&] { return s.story().ended(); });
    check(s.story().ended(), "Abspann erreicht, zuletzt " + s.room().name + " nach " + num(d.n) + " Takten");
    const std::string way = d.path();
    check(way.find("palace/s_throne > palace/nether > outro/e_throne") == 0 && way.find("outro/e_onship") != std::string::npos,
          "Weg: " + way);
    check(apocalypse_hp >= 0, "Apocalypse gekämpft, während der Spieler führt");
}

// Zweiter Endgegner mit eigenem Auftritt: spires/window wartet nach fn_2 auf das Eingabesystem 1, das die KI von
// dragade setzt.
SILVER_TEST_DATA(story_boss_dragade) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("spires/window", -1, 1);
    Driver d(s);
    d.run(6000, [&] { return d.data(101) == 7; });
    check(d.data(101) == 7 && s.input_system() == 1,
          "spires/window: Auftritt vorbei, Schritt " + num(d.data(101)) + ", Eingabe " + num(s.input_system()));
}

// Gemerkte Gefährten (51) gehören zum laufenden Spiel: ein neues Spiel kennt sie nicht mehr.
SILVER_TEST_DATA(story_new_game_forgets_kept) {
    const GameData data(game_dir);
    GameSession s(data);
    s.new_game();
    s.story().keep_char("hsekune");
    s.new_game();
    check(s.story().take_kept_chars().empty(), "neues Spiel ohne gemerkte Gefährten");
}

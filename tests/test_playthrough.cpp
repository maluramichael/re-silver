// Durchspiel-Lauf (Karte 3297, docs/durchspielen.md): vom neuen Spiel an in Spielreihenfolge, nur mit Handlungen,
// die auch ein Spieler hat (laufen, Ausgang, ansprechen, Klickfläche, Gegenstände, kämpfen, Dialog, Weltkarte). Kein
// debug_goto, keine Skriptvariable. Die Route steht in tests/playthrough/<abschnitt>.route (eine Handlung je Zeile,
// Befehle in command()), die Dialoge blättert der Autopilot der Engine. Nach jedem Abschnitt ein Spielstand nach
// .local/playthrough/<abschnitt>.sav, der gleich wieder geladen wird. Gekennzeichnete Hilfe nur, wo die Route
// "heal on" sagt: Heilen, wenn ein Held unter ein Drittel fällt und nichts mehr zu essen hat (gezählt und ausgegeben).
//
//   silver_test.exe <spiel> playthrough
//   SILVER_PLAY_FROM=<abschnitt>   mit dem Spielstand des Abschnitts davor weitermachen
//   SILVER_PLAY_TO=<abschnitt>     danach aufhören
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <windows.h>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "core/log.h"
#include "game/animation_set.h"
#include "game/autopilot.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "game/savegame.h"
#include "game/shell_flow.h"
#include "game/story.h"
#include "gamedata/game_database.h"
#include "script/vm.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

// Abschnitte in Spielreihenfolge (Dateien in tests/playthrough/).
const char* const kSections[] = {
    "01_verdante",    "02_dorf",         "03_haven",      "04_gno",          "05_bibliothek",  "06_keller",
    "07_sternwarte",  "08_rain",         "09_karte",      "10_winter",       "11_othias",      "12_spruch",
    "13_faehre",      "14_spires",       "15_sumpf",      "16_palast",       "17_kloster",     "18_muehle",
    "19_kanal",       "20_tempel",       "21_rattengott", "22_ventil",       "23_chains",      "24_deadgate",
    "25_grabung",     "26_atro",         "27_metalon",    "28_koenigshaupt", "29_schwarzturm", "30_blutfall",
    "31_schwarzjohn", "32_silberpalast", "33_thronsaal",  "34_finale"};

std::string num(long long n) {
    return std::to_string(n);
}

// Der Spielablauf hinter end_game wie in app/game_shell: Abspannfilm, dann Hauptmenü.
struct Credits : MovieSink {
    ShellFlow flow;
    int completed = 0;
    Credits() { flow.new_game(); }
    void game_completed() override {
        ++completed;
        flow.game_completed();
    }
};

struct Player {
    const GameData& data;
    const GameDatabase db;
    ItemSystem items;
    Credits credits;
    GameSession::Sinks sinks;
    std::unique_ptr<GameSession> session;
    GameSession& s;
    Autopilot ap;
    std::string error;                 // warum die letzte Handlung nicht ging
    std::string out_dir;               // Spielstände der Abschnitte
    bool help = false;                 // "heal on": unter einem Drittel heilen, wenn nichts zu essen da ist
    std::map<std::string, int> heals;  // Hilfe: Heilen je Raum
    std::vector<std::string> kills;    // Hilfe: entfernte Figuren
    std::string lesson;                // Übung aus einer Systemzeile ("lunge")
    std::string last_room;
    std::map<uint32_t, uint64_t> unhandled_at_entry;

    explicit Player(const GameData& d)
        : data(d),
          db(load_game_database(d)),
          items(db, load_items_data(d)),
          session(new GameSession(d, make_sinks())),
          s(*session) {}

    GameSession::Sinks make_sinks() {
        sinks.items = &items;
        sinks.movie = &credits;
        return sinks;
    }

    void new_game() {
        items.new_game();
        s.new_game();
    }

    // ---- Ein Takt wie am Rechner: Dialoge weiterklicken, Übungen ausführen, im Notfall essen oder heilen ----
    void tick() {
        const DialogRunner& d = s.dialog();
        if (d.active() && lower_ascii(d.script().event) == "system") {
            lesson = lower_ascii(d.script().trigger);
            if (lesson.compare(0, 2, "l_") == 0) lesson = lesson.substr(2);
        } else if (d.active()) {
            lesson.clear();
        }
        ap.step(s);
        if (!lesson.empty() && !d.active() && s.input_system() == 1 && ap.n % 45 == 0) {
            static const std::map<std::string, Command::Action> kLessons = {
                {"attack", Command::Action::Slash},       {"lunge", Command::Action::Lunge},
                {"swipe_r", Command::Action::SwipeRight}, {"swiper", Command::Action::SwipeRight},
                {"swipe_l", Command::Action::SwipeLeft},  {"swipel", Command::Action::SwipeLeft},
                {"turn", Command::Action::Backslash},     {"dodge", Command::Action::Dodge}};
            const auto it = kLessons.find(lesson);
            if (it != kLessons.end()) s.submit(Command::act(it->second));
        }
        // Schild eine Weile halten, dann loslassen (davhouse wartet auf beides).
        if (lesson == "shield" && !d.active() && s.input_system() == 1 && ap.n % 90 < 30)
            s.submit(Command::act(Command::Action::Shield));
        survive();
        s.tick();
        if (s.has_room() && s.room().name != last_room) {
            last_room = s.room().name;
            unhandled_at_entry = s.unhandled_counts();
            std::printf("     > %s (Variante %d, Zustand %d, Takt %lld)\n", last_room.c_str(), s.room().variant,
                        int(state_of(last_room)), (long long)s.ticks());
        }
    }

    void survive() {
        if (!s.combat()) return;
        for (const PartyMember& m : s.party()) {
            const Actor* a = s.actor(m.handle);
            if (!a || a->dead || a->hp * 3 >= a->hp_max) continue;
            if (ap.n % 30 != 0 || eat(*a) || !help) continue;
            s.combat()->heal(m.handle, a->hp_max);
            ++heals[s.room().name];
        }
    }

    bool eat(const Actor& a) {
        for (const ItemInstance* it : items.hero_items(ItemSystem::hero_key(a))) {
            const ItemInfo* i = items.info(it->type);
            if (i && i->kind == ItemKind::Food && items.use(s, a.handle, it->uid)) return true;
        }
        return false;
    }

    bool dead() const {
        const Actor* p = s.primary_actor();
        return p && p->dead;
    }

    // Takte, bis pred wahr ist. false: Zeit um, Held tot oder Spiel zu Ende.
    bool until(const std::function<bool()>& pred, int max) {
        for (int i = 0; i < max; ++i) {
            if (pred()) return true;
            if (s.story().ended()) return pred();
            if (dead()) {
                error = "Held tot";
                return false;
            }
            tick();
        }
        if (pred()) return true;
        error = "nach " + num(max) + " Takten nicht eingetreten";
        return false;
    }

    bool free_now() const { return s.input_system() == 1 && !s.dialog().active() && s.story().movie().empty(); }
    // Der Spieler führt wieder (kurz ruhig, damit Skripte nicht gerade den nächsten Schritt beginnen).
    bool until_free(int max = 20000) {
        int calm = 0;
        return until([&] { return (calm = free_now() ? calm + 1 : 0) > 60; }, max);
    }

    int32_t state_of(const std::string& room) const { return s.vars().scene_field(room, GameVars::kRoomState); }

    // ---- Figuren, Ausgänge ----
    const Actor* find_actor(const std::string& id) const {
        const std::string want = lower_ascii(id);
        const Actor* best = nullptr;
        const Actor* p = s.primary_actor();
        float best_d = 1e30f;
        for (const auto& kv : s.actors()) {
            const Actor& a = kv.second;
            if (a.gone || a.dead || lower_ascii(a.id).compare(0, want.size(), want) != 0) continue;
            const float dx = p ? a.position.x - p->position.x : 0, dz = p ? a.position.z - p->position.z : 0;
            if (dx * dx + dz * dz < best_d) best = &a, best_d = dx * dx + dz * dz;
        }
        return best;
    }

    // Ausgänge aller Räume (je Variante einmal geladen), für den Weg über mehrere Räume.
    std::map<std::pair<std::string, int>, std::vector<std::pair<int, std::string>>> exit_cache;
    const std::vector<std::pair<int, std::string>>& exits_of(const std::string& room) {
        const int variant = s.vars().scene_field(room, 4);
        auto key = std::make_pair(room, variant);
        auto it = exit_cache.find(key);
        if (it != exit_cache.end()) return it->second;
        std::vector<std::pair<int, std::string>>& out = exit_cache[key];
        try {
            const std::unique_ptr<Room> r = load_room(data, s.levels(), room, variant);
            for (const RoomExit& e : r->exits)
                if (!e.target.empty()) out.push_back({e.exit, e.target});
        } catch (const std::exception& e) {  // Ausgänge der Originaldaten zeigen auch auf fehlende Räume
            std::printf("     Wegsuche: %s Variante %d fehlt (%s)\n", room.c_str(), variant, e.what());
        }
        return out;
    }

    // Erster Ausgang auf dem kürzesten Weg zum Zielraum, -1 ohne Weg.
    int first_step(const std::string& target, const std::set<std::pair<std::string, int>>& closed) {
        std::map<std::string, int> first;
        std::vector<std::string> queue{s.room().name};
        first[s.room().name] = -1;
        for (size_t i = 0; i < queue.size(); ++i) {
            const std::string r = queue[i];
            std::vector<std::pair<int, std::string>> exits;
            if (r == s.room().name) {
                for (const RoomExit& e : s.room().exits)
                    if (!e.target.empty()) exits.push_back({e.exit, e.target});
            } else {
                exits = exits_of(r);
            }
            std::set<int> numbers;
            for (const auto& e : exits) {
                // Zwei Türflächen mit derselben Nummer (rain/river): der Ausgang führt zur ersten.
                if (!numbers.insert(e.first).second) continue;
                if (closed.count({r, e.first}) || first.count(e.second)) continue;
                first[e.second] = i == 0 ? e.first : first[r];
                if (e.second == target) return first[e.second];
                queue.push_back(e.second);
            }
        }
        return -1;
    }

    // Solange ein Gegner zu erreichen ist, ist der Raum zu: wie ein Spieler hingehen und ihn schlagen.
    void attack_blocker() {
        const Actor* p = s.primary_actor();
        if (!p || !free_now() || s.ticks() % 8 != 0) return;
        const Actor* best = nullptr;
        float best_d = 1e30f;
        for (const Actor* a : s.foes()) {
            const Vec3 v = a->position - p->position;
            const float d = v.x * v.x + v.y * v.y + v.z * v.z;
            if (d < best_d && s.reachable_by_party(*a)) best = a, best_d = d;
        }
        if (best) s.submit(Command::act(Command::Action::Slash, best->handle));
    }

    // Durch Ausgang `exit` des laufenden Raums; true, sobald ein anderer Raum betreten ist.
    bool leave(int exit, int max = 12000) {
        const std::string from = s.room().name;
        const RoomExit* e = s.room().exit(exit);
        if (!e) return fail("kein Ausgang " + num(exit));
        const std::string locked = "Ausgang " + num(exit) + " nach " + e->target + " verschlossen (Schlüssel " +
                                   num(items.lock_of(s, exit) ? items.lock_of(s, exit)->item : -1) + ")";
        int calm = 0;
        bool no_key = false;
        const bool bot = ap.fight;
        const bool ok = until(
            [&] {
                if (s.room().name != from) return true;
                // Der Kampf-Bot schlägt auch auf Unerreichbare: solange der Raum zu ist, wählt der Fahrer das Ziel.
                const bool shut = s.exit_blocked(exit) && !(s.door_flags(exit) & GameVars::kDoorOpen);
                ap.fight = bot && !shut;
                if (shut) attack_blocker();
                const Actor* h = s.primary_actor();
                calm = free_now() ? calm + 1 : 0;
                // Verschlossen (erst ohne Gegner): der erste Klick schließt auf, der nächste führt durch.
                const bool lock = items.exit_locked(s, exit) && (s.door_flags(exit) & GameVars::kDoorOpen);
                if (lock) {
                    const DoorKey* k = items.lock_of(s, exit);
                    if (!k || !(k->flag & 1) || !party_item(k->item, nullptr)) return no_key = true;
                }
                if (h && calm > 5 && h->pending_exit != exit && (lock || !s.exit_blocked(exit))) {
                    s.submit(Command::use_exit(exit, true));
                    calm = 0;
                }
                return false;
            },
            max);
        ap.fight = bot;
        if (no_key) return fail(locked);
        if (!ok && s.exit_blocked(exit)) {
            std::string why = "Ausgang " + num(exit) + " gesperrt (Merker " + num(s.door_flags(exit)) + "), Gegner:";
            for (const Actor* a : s.foes())
                why += " " + a->id + " bei " + num(int(a->position.x)) + "/" + num(int(a->position.z)) +
                       (s.reachable_by_party(*a) ? " erreichbar" : " unerreichbar");
            return fail(why);
        }
        return ok;
    }

    // Zum Zielraum laufen, Ausgang für Ausgang.
    bool go(const std::string& target) {
        std::set<std::pair<std::string, int>> closed;
        for (int hop = 0; hop < 80; ++hop) {
            if (s.room().name == target) return true;
            if (!until_free()) return false;
            if (s.room().name == target) return true;
            const int exit = first_step(target, closed);
            if (exit < 0) return fail("kein Weg von " + s.room().name + " nach " + target);
            const std::string from = s.room().name;
            if (!leave(exit)) {
                if (dead()) return false;
                std::printf("     Ausgang %d in %s geht nicht: %s\n", exit, from.c_str(), error.c_str());
                closed.insert({from, exit});
            }
        }
        return fail("nach 80 Räumen nicht in " + target);
    }

    // ---- Gegenstände ----
    const ItemInstance* party_item(int type, int32_t* hero) const {
        for (const PartyMember& m : s.party()) {
            const Actor* a = s.actor(m.handle);
            if (!a) continue;
            for (const ItemInstance* it : items.hero_items(ItemSystem::hero_key(*a)))
                if (it->type == type) {
                    if (hero) *hero = m.handle;
                    return it;
                }
        }
        return nullptr;
    }
    bool equip(int type) {
        int32_t hero = 0;
        const ItemInstance* it = party_item(type, &hero);
        if (!it) return fail("Gegenstand " + num(type) + " nicht im Rucksack");
        if (!it->equipped && !items.use(s, hero, it->uid)) return fail("Gegenstand " + num(type) + " nicht ausrüstbar");
        return true;
    }
    bool use(int type) {
        int32_t hero = 0;
        const ItemInstance* it = party_item(type, &hero);
        if (!it) return fail("Gegenstand " + num(type) + " nicht im Rucksack");
        return items.use(s, hero, it->uid) || fail("Gegenstand " + num(type) + " nicht benutzbar");
    }
    // Aufheben wie mit dem Handzeiger: hinlaufen, ItemSystem hebt am Ziel auf. type -1 = alles.
    bool take(int type) {
        int taken = 0;
        std::set<int32_t> failed;
        for (;;) {
            if (!until_free()) return false;
            const Actor* p = s.primary_actor();
            const ItemInstance* next = nullptr;
            for (const ItemInstance* it : items.ground_items(s.room().name))
                if ((type < 0 || it->type == type) && !failed.count(it->uid)) next = it;
            if (!next || !p) break;
            const int32_t uid = next->uid;
            items.request_pickup(s, p->handle, uid);
            s.submit(Command::move_to(next->pos, true));
            const bool ok = until(
                [&] {
                    const ItemInstance* it = items.state().find(uid);
                    return !it || it->place != ItemPlace::Ground;
                },
                1500);  // die Kugel des Eises schwebt erst nach dem Klick herab
            if (dead()) return false;
            if (ok)
                ++taken;
            else
                failed.insert(uid), std::printf("     Gegenstand %d nicht erreichbar\n", items.state().find(uid)->type);
        }
        return type < 0 || taken > 0 || fail("Gegenstand " + num(type) + " liegt hier nicht");
    }
    // Truhen öffnen und den Inhalt aufheben.
    bool loot() {
        std::vector<int32_t> chests;
        for (const auto& kv : s.actors())
            if (!kv.second.hero && kv.second.prefix('b') && items.chest_closed(s, kv.first)) chests.push_back(kv.first);
        for (int32_t c : chests) {
            if (!until_free()) return false;
            const Actor* p = s.primary_actor();
            if (!p || !s.actor(c)) continue;
            if (!items.request_loot(s, p->handle, c)) {
                std::printf("     Truhe verschlossen (Schlüssel %d)\n", items.chest_key(s, c));
                continue;
            }
            s.submit(Command::move_to(s.actor(c)->position, true));
            if (!until([&] { return !items.chest_closed(s, c); }, 900)) std::printf("     Truhe nicht erreichbar\n");
            for (int i = 0; i < 200; ++i) tick();
        }
        return take(-1);
    }

    bool talk(const std::string& id) {
        if (!until_free()) return false;
        const Actor* a = find_actor(id);
        if (!a) return fail("keine Figur " + id);
        const int32_t h = a->handle;
        if (!s.can_talk(h)) return fail(id + " ist nicht ansprechbar");
        for (int attempt = 0; attempt < 3; ++attempt) {
            s.submit(Command::talk(h));
            if (until([&] { return s.dialog().active(); }, 900)) return until_free();
            if (dead()) return false;
        }
        return fail("kein Dialog mit " + id);
    }

    bool hostile_left() const {
        const Actor* p = s.primary_actor();
        return p && s.combat() && s.combat()->nearest_hostile(p->handle, 100000, 0, true) != 0;
    }
    bool fight(int max = 20000) {
        ap.fight = true;
        int calm = 0;
        const bool ok = until([&] { return (calm = hostile_left() || !free_now() ? 0 : calm + 1) > 90; }, max);
        ap.fight = false;
        return ok;
    }

    // Glockenseil (rain/towngate): warten, bis die Glocke zurückgeschwungen ist, was man sieht, und nach <delay> Takten
    // wieder ziehen (Klickfläche 18).
    bool ring(int delay) {
        auto frame = [&] {
            for (const RoomAnim* r : s.room_anims_in_draw_order())
                if (lower_ascii(r->name) == "bellring" && r->frames > 0 && !r->paused)
                    return int(double(s.ticks() - r->start_tick) * 1000.0 / kTicksPerSecond / r->frame_ms) % r->frames;
            return -1;
        };
        int last = frame();
        if (!until(
                [&] {
                    const int now = frame();
                    const bool back = now < last;
                    last = now;
                    return back;
                },
                600))
            return fail("die Glocke schwingt nicht");
        for (int i = 0; i < delay; ++i) tick();
        if (!click_zone(18)) return false;
        tick();
        return true;
    }

    // Klickfläche wie ein Spieler (app/game_story.cpp): kein Dialog sperrt die Eingabe, die Fläche gibt es im Raum und
    // ein Klick auf ihre Mitte trifft sie, innerhalb des Bildausschnitts von 640x480. Liegt sie außerhalb, läuft der
    // Held erst hin, bis die Kamera sie zeigt.
    bool click_zone(int type) {
        if (s.dialog().blocks_input()) return fail("Klickfläche " + num(type) + ": Dialog sperrt die Eingabe");
        for (const RoomZone& z : s.room().zones) {
            float x = 0, y = 0, d = 0;
            if (z.type != type || !s.room().projection.project(z.center, x, y, d)) continue;
            auto on_screen = [&] {
                const int sx = int(x) - s.scroll_x(), sy = int(y) - s.scroll_y();
                return sx >= 0 && sy >= 0 && sx < 640 && sy < 480;
            };
            if (!on_screen()) {
                s.submit(Command::move_to(z.center, true));
                tick();
                until([&] { return on_screen() || !s.primary_actor() || !s.primary_actor()->moving(); }, 3000);
            }
            if (!on_screen() || zone_at(s, int(x), int(y)) != type) continue;
            s.story().click_zone(type);
            return true;
        }
        return fail("Klickfläche " + num(type) + " ist in " + s.room().name + " nicht anklickbar");
    }

    bool travel(const std::string& room) {
        if (!until_free()) return false;
        const std::vector<MapPlace>& places = s.story().map_places();
        for (size_t i = 0; i < places.size(); ++i)
            if (places[i].room == room) return s.travel(int(i)) || fail("Reise nach " + room + " abgelehnt");
        return fail("kein Kartenort " + room);
    }

    bool fail(const std::string& why) {
        error = why;
        return false;
    }

    // ---- Eine Zeile der Route ----
    bool command(const std::string& line) {
        std::istringstream in(line);
        std::string verb, a, b, c;
        in >> verb >> a >> b >> c;
        const int n = std::atoi(a.c_str());
        auto max_or = [](const std::string& v, int d) { return v.empty() ? d : std::atoi(v.c_str()); };
        if (verb == "new") return new_game(), true;
        if (verb == "load") return load(out_dir + "/" + a + ".sav");  // Zweig: beim Spielstand eines Abschnitts weiter
        if (verb == "free") return until_free(max_or(a, 20000));
        if (verb == "wait") {
            for (int i = 0; i < n; ++i) tick();
            return true;
        }
        if (verb == "room") return until([&] { return s.room().name == a; }, max_or(b, 20000));
        if (verb == "state") return until([&] { return state_of(a) == std::atoi(b.c_str()); }, max_or(c, 20000));
        if (verb == "go") return go(a);
        if (verb == "exit") {
            if (!until_free()) return false;
            for (const RoomExit& e : s.room().exits)
                if (e.target == a) return leave(e.exit);
            return a.find('/') == std::string::npos ? leave(n) : fail("kein Ausgang nach " + a);
        }
        if (verb == "door") {  // einmal auf den Ausgang klicken, ohne Raumwechsel zu verlangen
            if (!until_free()) return false;
            until([&] { return (s.door_flags(n) & GameVars::kDoorOpen) != 0; }, 100);
            s.submit(Command::use_exit(n, true));
            tick();
            return true;
        }
        if (verb == "walk") {
            if (!until_free()) return false;
            const Vec3 to{float(std::atof(a.c_str())), float(std::atof(b.c_str())), float(std::atof(c.c_str()))};
            s.submit(Command::move_to(to, true));
            tick();
            return until([&] { return !s.primary_actor() || !s.primary_actor()->moving() || !free_now(); }, 3000);
        }
        if (verb == "zone") return click_zone(n);
        if (verb == "talk") return talk(a);
        if (verb == "answer") return ap.yes = a != "no", true;
        if (verb == "heal") return help = a == "on", true;  // Hilfe, nur wo der Kampf-Bot verliert
        if (verb == "take") return take(a == "all" ? -1 : n);
        if (verb == "loot") return loot();
        if (verb == "equip") return equip(n);
        if (verb == "use") return use(n);
        if (verb == "buy") {
            const int32_t trader = items.trader_near(s, 100000);
            const Actor* p = s.primary_actor();
            return (trader && p && items.buy(s, trader, n, ItemSystem::hero_key(*p))) ||
                   fail("Kauf " + a + " ging nicht");
        }
        if (verb == "fight") return fight(max_or(a, 20000));
        if (verb == "ring") return ring(n);
        if (verb == "attack") {  // Klick mit Strg auf eine Figur, bis sie tot oder weg ist
            const Actor* t = find_actor(a);
            if (!t) return fail("keine Figur " + a);
            const int32_t h = t->handle;
            return until(
                [&] {
                    const Actor* x = s.actor(h);
                    if (!x || x->dead) return true;
                    if (free_now() && ap.n % 4 == 0) s.submit(Command::act(Command::Action::Slash, h));
                    return false;
                },
                max_or(b, 6000));
        }
        if (verb == "cast") {  // Kugel <a>: Fernzauber auf die Figuren <b>, bis eine Weile keine mehr da ist
            s.submit(Command::select_orb(n));
            int calm = 0;
            return until(
                [&] {
                    const Actor* x = find_actor(b);
                    calm = x ? 0 : calm + 1;
                    if (x && free_now() && ap.n % 30 == 0) s.submit(Command::cast(false, x->handle));
                    return calm > 600;
                },
                max_or(c, 20000));
        }
        if (verb == "shoot") {  // Strg plus Klick auf eine Zielfläche: Fernzauber der Kugel <a> auf die Fläche <b>
            if (!until_free()) return false;
            for (const RoomZone& z : s.room().zones)
                if (z.type == std::atoi(b.c_str())) {
                    s.submit(Command::select_orb(n));
                    tick();
                    s.submit(Command::cast(false, 0, z.center));
                    for (int i = 0; i < 90; ++i) tick();
                    return true;
                }
            return fail("keine Fläche " + b);
        }
        if (verb == "bot") return ap.fight = a == "on", true;  // kämpft nebenbei, solange spätere Befehle warten
        if (verb == "travel") return travel(a);
        if (verb == "have") return party_item(n, nullptr) != nullptr || fail("Gegenstand " + a + " fehlt");
        if (verb == "at") return s.room().name == a || fail("nicht in " + a + ", sondern in " + s.room().name);
        if (verb == "ended") return until([&] { return s.story().ended(); }, max_or(a, 40000));
        if (verb == "look") return look(), true;
        if (verb == "words") {  // Datenwörter des Raumskripts lesen (nur zum Suchen eines Hängers)
            for (int w = n; w <= std::atoi(b.c_str()) && uint32_t(w) < s.vm().data_words(); ++w)
                std::printf(" %d=%d", w, int(s.vm().data_var(uint32_t(w))));
            std::printf("\n");
            return true;
        }
        if (verb == "exits") {  // Ausgänge eines beliebigen Raums (zum Planen der Route)
            std::printf("     %s:", a.c_str());
            for (const auto& e : exits_of(a)) std::printf(" %d=%s", e.first, e.second.c_str());
            std::printf("\n");
            return true;
        }
        return fail("unbekannter Befehl " + verb);
    }

    // ---- Zustand ausgeben (bei einem Hänger und für "look") ----
    void look() const {
        const DialogRunner& d = s.dialog();
        std::printf("     --- %s Variante %d Zustand %d, Takt %lld, Eingabe %d, Dialog %s %s:%s, Film %s\n",
                    s.room().name.c_str(), s.room().variant, int(state_of(s.room().name)), (long long)s.ticks(),
                    int(s.input_system()), phase_name(d.phase()), d.active() ? d.script().event.c_str() : "",
                    d.active() ? d.script().trigger.c_str() : "", s.story().movie().c_str());
        for (const auto& kv : s.actors()) {
            const Actor& a = kv.second;
            const std::string walking =  // Ziel hilft, wenn eine Figur am falschen Ort stehen bleibt
                a.path.empty()
                    ? ""
                    : " läuft nach " + num((long long)a.path.back().x) + " " + num((long long)a.path.back().z);
            std::printf("       %s %s%s%s bei %.0f %.0f %.0f, HP %d/%d%s%s%s\n", a.hero ? "Held" : "Figur",
                        a.id.c_str(), a.enemy ? " (Gegner)" : "", s.hidden(kv.first) ? " (unsichtbar)" : "",
                        a.position.x, a.position.y, a.position.z, int(a.hp), int(a.hp_max), a.dead ? " tot" : "",
                        walking.c_str(), !a.hero && s.can_talk(kv.first) ? " ansprechbar" : "");
            const Fighter* f = s.combat() ? s.combat()->fighter(kv.first) : nullptr;
            if (f && a.hero)
                std::printf("         Waffe %d, Schild %d, Fernwaffe %d, Kampfphase %d\n", f->weapon, f->shield,
                            f->ranged, int(f->phase));
            else if (f && a.enemy && !a.dead)
                std::printf("         Phase %d, KI %d, bemerkt %d, Ziel %d, Zwang %d, angehalten %d\n", int(f->phase),
                            int(f->ai), int(f->alarmed), f->target != 0, f->forced != 0, int(f->halted));
        }
        for (const RoomExit& e : s.room().exits)
            std::printf("       Ausgang %d nach %s%s bei %.0f %.0f %.0f\n", e.exit, e.target.c_str(),
                        items.exit_locked(s, e.exit) ? " (Schloss)"
                        : s.exit_blocked(e.exit)     ? " (gesperrt)"
                                                     : "",
                        e.walk_to.x, e.walk_to.y, e.walk_to.z);
        for (const RoomAnim& r : s.room_anims())
            std::printf("       Animation %s: %d Bilder je %.1f ms%s%s\n", r.name.c_str(), r.frames, r.frame_ms,
                        r.loop ? ", Schleife" : "", r.paused ? ", wartet" : "");
        for (const RoomZone& z : s.room().zones)
            std::printf("       Klickfläche %d bei %.0f %.0f %.0f\n", z.type, z.center.x, z.center.y, z.center.z);
        for (const ItemInstance* it : items.ground_items(s.room().name))
            std::printf("       am Boden: %d %s\n", it->type,
                        items.info(it->type) ? items.info(it->type)->model_name.c_str() : "?");
        std::printf("       Gold %d, Rucksack:", items.state().gold);
        for (const ItemInstance* it : items.party_items(s))
            std::printf(" %d%s%s", it->type, it->equipped ? "*" : "",
                        it->count > 1 ? ("x" + num(it->count)).c_str() : "");
        std::printf("\n       Weltkarte:");
        for (const MapPlace& m : s.story().map_places()) std::printf(" %s", m.room.c_str());
        std::printf("\n       Skriptfunktionen ohne Umsetzung seit Betreten:");
        for (const auto& kv : s.unhandled_counts()) {
            const auto before = unhandled_at_entry.find(kv.first);
            const uint64_t was = before == unhandled_at_entry.end() ? 0 : before->second;
            if (kv.second > was) std::printf(" %u(x%llu)", kv.first, (unsigned long long)(kv.second - was));
        }
        std::printf("\n       letzte Dialogzeilen:");
        const std::vector<std::string>& h = d.history();
        for (size_t i = h.size() > 12 ? h.size() - 12 : 0; i < h.size(); ++i) std::printf(" | %s", h[i].c_str());
        std::printf("\n");
    }

    // Speichern, sobald es geht, und gleich wieder laden (der Spielstand muss zum Weiterspielen taugen).
    bool save(const std::string& path) {
        if (!until([&] { return can_save(s) && free_now(); }, 6000)) return fail("Speichern nicht möglich");
        write_save_file(path, capture_save(s, "Durchspielen"));
        return load(path);
    }
    bool load(const std::string& path) {
        if (!file_exists(path)) return fail("Spielstand " + path + " fehlt");
        const SaveGame g = read_save_file(path);
        load_session(s, {g.session.data(), g.session.size()});
        last_room = s.room().name;
        return true;
    }
};

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}

}  // namespace

SILVER_TEST_DATA(playthrough) {
    const std::string repo = SILVER_SOURCE_DIR;
    const std::string out = repo + "/.local/playthrough";
    CreateDirectoryA((repo + "/.local").c_str(), nullptr);
    CreateDirectoryA(out.c_str(), nullptr);
    log_open(out + "/playthrough.log");

    const GameData data(game_dir);
    Player p(data);
    p.out_dir = out;
    const std::string from = env("SILVER_PLAY_FROM"), to = env("SILVER_PLAY_TO");
    bool started = from.empty();
    std::string previous;
    for (const char* section : kSections) {
        if (!started && from == section) {
            started = true;
            // NOLINTNEXTLINE(performance-inefficient-string-concatenation): ein Pfad je Lauf
            if (!previous.empty() && !p.load(out + "/" + previous + ".sav")) return check(false, p.error);
        }
        previous = section;
        if (!started) continue;
        std::printf("   == Abschnitt %s\n", section);
        const std::vector<uint8_t> bytes = read_file(repo + "/tests/playthrough/" + section + ".route");
        std::istringstream route(std::string(bytes.begin(), bytes.end()));
        std::string line;
        int number = 0;
        bool ok = true;
        while (ok && std::getline(route, line)) {
            ++number;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            p.error.clear();
            ok = p.command(line);
            if (!ok) {
                p.look();
                check(false, std::string(section) + ".route Zeile " + num(number) + " (" + line + "): " + p.error);
            }
        }
        if (ok && !p.s.story().ended()) {
            ok = p.save(out + "/" + section + ".sav");
            if (!ok) p.look();
        }
        check(ok, std::string(section) + ": durchgespielt bis " + p.s.room().name + ", Takt " + num(p.s.ticks()) +
                      (ok ? "" : " (" + p.error + ")"));
        if (!ok || to == section) break;
    }
    // Ohne SILVER_PLAY_TO geht der Lauf bis end_game (38) und von dort durch den Abspann ins Hauptmenü.
    if (to.empty()) {
        ShellFlow& flow = p.credits.flow;
        check(p.s.story().ended() && p.credits.completed == 1, "Spielende erreicht, Takt " + num(p.s.ticks()));
        check(flow.state() == ShellFlow::State::Movie && flow.movie() == ShellFlow::kEndMovie, "Abspann läuft");
        flow.movie_finished();
        check(flow.state() == ShellFlow::State::MainMenu && !flow.in_game(), "nach dem Abspann im Hauptmenü");
    }
    for (const auto& kv : p.heals) std::printf("     Hilfe: %d-mal geheilt in %s\n", kv.second, kv.first.c_str());
    // Die Hilfen dürfen nicht still wachsen: genau die eine Heilung in gno/screen4 (docs/durchspielen.md).
    int healed = 0;
    for (const auto& kv : p.heals) healed += kv.second;
    check(healed <= 1, "höchstens eine Heilung als Hilfe, hier " + num(healed));
    std::printf("     Skriptfunktionen ohne Umsetzung:");
    for (const auto& kv : p.s.unhandled_counts()) std::printf(" %u(x%llu)", kv.first, (unsigned long long)kv.second);
    std::printf("\n");
    check(p.s.vm().stats().aborted == 0, "kein Skriptabbruch im letzten Raum");
    log_open(out + "/playthrough-end.log");  // Protokoll schließen, spätere Fälle schreiben nicht hinein
}

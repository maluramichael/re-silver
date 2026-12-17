#include "game/playthrough.h"

#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "assets/game_data.h"
#include "core/file.h"
#include "game/animation_set.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "game/savegame.h"
#include "game/story.h"
#include "script/vm.h"

namespace silver::game {

namespace {

// Life of an imp; ticks without effect on the target, then any foe in reach is struck first (card #5611).
constexpr int kWeak = 5, kStalled = 600;

std::string num(long long n) {
    return std::to_string(n);
}

// Zeile einer Route ohne Zeilenende; false für Leerzeilen und Kommentare.
bool route_command(std::string& line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    return !line.empty() && line[0] != '#';
}

}  // namespace

const std::vector<std::string>& playthrough_sections() {
    static const std::vector<std::string> sections = {
        "01_verdante",    "02_dorf",         "03_haven",      "04_gno",          "05_bibliothek",  "06_keller",
        "07_sternwarte",  "08_rain",         "09_karte",      "10_winter",       "11_othias",      "12_spruch",
        "13_faehre",      "14_spires",       "15_sumpf",      "16_palast",       "17_kloster",     "18_muehle",
        "19_kanal",       "20_tempel",       "21_rattengott", "22_ventil",       "23_chains",      "24_deadgate",
        "25_grabung",     "26_atro",         "27_metalon",    "28_koenigshaupt", "29_schwarzturm", "30_blutfall",
        "31_schwarzjohn", "32_silberpalast", "33_thronsaal",  "34_finale"};
    return sections;
}

int route_steps(const std::string& text) {
    std::istringstream route(text);
    std::string line;
    int n = 0;
    while (std::getline(route, line))
        if (route_command(line)) ++n;
    return n;
}

Playthrough::Playthrough(const GameData& data, GameSession& session, ItemSystem& items)
    : data_(data), s(session), items_(items) {}

bool Playthrough::run(const std::string& section, const std::string& text) {
    section_ = section;
    failure_.clear();
    std::istringstream route(text);
    std::string line;
    int number = 0;
    while (std::getline(route, line)) {
        ++number;
        if (!route_command(line)) continue;
        ++step_;
        line_ = line;
        error_.clear();
        if (!command(line)) {
            look();
            failure_ = section + ".route Zeile " + num(number) + " (" + line + "): " + error_;
            return false;
        }
    }
    if (s.story().ended() || save(section)) return true;
    look();
    return false;
}

int Playthrough::helps() const {
    int n = 0;
    for (const auto& kv : heals_) n += kv.second;
    return n;
}

std::vector<std::string> Playthrough::status(int total) const {
    return {"Schritt " + num(step_) + "/" + num(total) + "  " + section_ + ": " + line_, "Hilfen: " + num(helps())};
}

std::string Playthrough::finished() const {
    return "fertig, Hilfen: " + num(helps());
}

void Playthrough::say(const char* fmt, ...) const {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    pending_ += buf;
    for (size_t end = pending_.find('\n'); end != std::string::npos; end = pending_.find('\n')) {
        const std::string line = pending_.substr(0, end);
        pending_.erase(0, end + 1);
        if (print)
            print(line);
        else
            std::printf("%s\n", line.c_str());
    }
}

bool Playthrough::fail(const std::string& why) {
    error_ = why;
    return false;
}

// ---- Ein Takt wie am Rechner: Dialoge weiterklicken, Übungen ausführen, im Notfall essen oder heilen ----
void Playthrough::tick() {
    const DialogRunner& d = s.dialog();
    if (d.hint()) {
        lesson_ = lower_ascii(d.script().trigger);
        if (lesson_.compare(0, 2, "l_") == 0) lesson_ = lesson_.substr(2);
    } else if (d.active()) {
        lesson_.clear();
    }
    ap_.step(s);
    if (!lesson_.empty() && !d.blocks_input() && s.input_system() == 1 && ap_.n % 45 == 0) {
        static const std::map<std::string, Command::Action> kLessons = {
            {"attack", Command::Action::Slash},       {"lunge", Command::Action::Lunge},
            {"swipe_r", Command::Action::SwipeRight}, {"swiper", Command::Action::SwipeRight},
            {"swipe_l", Command::Action::SwipeLeft},  {"swipel", Command::Action::SwipeLeft},
            {"turn", Command::Action::Backslash},     {"dodge", Command::Action::Dodge}};
        const auto it = kLessons.find(lesson_);
        if (it != kLessons.end()) s.submit(Command::act(it->second));
    }
    // Schild eine Weile halten, dann loslassen (davhouse wartet auf beides).
    if (lesson_ == "shield" && !d.blocks_input() && s.input_system() == 1 && ap_.n % 90 < 30)
        s.submit(Command::act(Command::Action::Shield));
    survive();
    s.tick();
    if (s.has_room() && s.room().name != last_room_) {
        last_room_ = s.room().name;
        unhandled_at_entry_ = s.unhandled_counts();
        const Actor* hero = s.primary_actor();
        say("     > %s (Variante %d, Zustand %d, Takt %lld, David %d/%d)\n", last_room_.c_str(), s.room().variant,
            int(state_of(last_room_)), (long long)s.ticks(), hero ? int(hero->hp) : 0, hero ? int(hero->hp_max) : 0);
    }
    if (on_tick) on_tick();
}

void Playthrough::survive() {
    if (!s.combat()) return;
    std::vector<int32_t> mine;
    for (const PartyMember& m : s.party()) mine.push_back(m.handle);
    // Der Großvater kämpft mit, steht aber nicht in der Gruppe, und fällt er, ist das Spiel aus (Exe 0x47F6A6).
    if (const Actor* g = help_ ? find_actor("hgrandad.") : nullptr) mine.push_back(g->handle);
    for (const int32_t who : mine) {
        const Actor* a = s.actor(who);
        if (!a || a->dead || a->hp * 3 >= a->hp_max) continue;
        // Ohne Hilfe alle 30 Takte essen. Mit Hilfe jeden Takt: drei Wachen schlagen den Großvater in 4 Takten nieder.
        if ((!help_ && ap_.n % 30 != 0) || eat(*a) || !help_) continue;
        s.combat()->heal(who, a->hp_max);
        ++heals_[s.room().name];
    }
}

bool Playthrough::eat(const Actor& a) {
    for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(a))) {
        const ItemInfo* i = items_.info(it->type);
        if (i && i->kind == ItemKind::Food && items_.use(s, a.handle, it->uid)) return true;
    }
    return false;
}

// Das Essen, das die Leiste von `a` füllt, ohne mehr als die Hälfte zu verschwenden: das größte, das ganz hineinpasst.
const ItemInstance* Playthrough::best_food(const Actor& a) const {
    const int missing = a.hp_max - a.hp;
    const ItemInstance* best = nullptr;
    int best_heal = 0;
    for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(a))) {
        const ItemInfo* i = items_.info(it->type);
        const int heal = i && i->kind == ItemKind::Food ? i->value_a : 0;
        if (heal <= 0 || heal / 2 > missing) continue;
        if (!best || (heal <= missing && (best_heal > missing || heal > best_heal))) best = it, best_heal = heal;
    }
    return best;
}

// Wie ein Spieler vor einem schweren Kampf: essen, was die Leiste füllt. Das Essen ist Davids eigenes (gefunden oder
// gekauft), nichts wird geschenkt.
bool Playthrough::eat_up() {
    for (const PartyMember& m : s.party())
        for (int round = 0; round < 30; ++round) {
            const Actor* a = s.actor(m.handle);
            const ItemInstance* food = a && !a->dead ? best_food(*a) : nullptr;
            if (!food || !items_.use(s, a->handle, food->uid)) break;
            if (!until_free()) return false;
        }
    return true;
}

bool Playthrough::dead() const {
    const Actor* p = s.primary_actor();
    return p && (p->dead || (s.combat() && s.combat()->party_dead()));
}

// Takte, bis pred wahr ist. false: Zeit um, Held tot oder Spiel zu Ende.
bool Playthrough::until(const std::function<bool()>& pred, int max) {
    for (int i = 0; i < max; ++i) {
        if (pred()) return true;
        if (s.story().ended()) return pred();
        if (dead()) {
            error_ = "Held tot";
            return false;
        }
        tick();
    }
    if (pred()) return true;
    error_ = "nach " + num(max) + " Takten nicht eingetreten";
    return false;
}

bool Playthrough::free_now() const {
    return s.input_system() == 1 && !s.dialog().active() && s.story().movie().empty();
}

// Der Spieler führt wieder (kurz ruhig, damit Skripte nicht gerade den nächsten Schritt beginnen).
bool Playthrough::until_free(int max) {
    int calm = 0;
    return until([&] { return (calm = free_now() ? calm + 1 : 0) > 60; }, max);
}

int32_t Playthrough::state_of(const std::string& room) const {
    return s.vars().scene_field(room, GameVars::kRoomState);
}

// ---- Figuren, Ausgänge ----
const Actor* Playthrough::find_actor(const std::string& id) const {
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
const std::vector<std::pair<int, std::string>>& Playthrough::exits_of(const std::string& room) {
    const int variant = s.vars().scene_field(room, 4);
    auto key = std::make_pair(room, variant);
    auto it = exit_cache_.find(key);
    if (it != exit_cache_.end()) return it->second;
    std::vector<std::pair<int, std::string>>& out = exit_cache_[key];
    try {
        const std::unique_ptr<Room> r = load_room(data_, s.levels(), room, variant);
        for (const RoomExit& e : r->exits)
            if (!e.target.empty()) out.push_back({e.exit, e.target});
    } catch (const std::exception& e) {  // Ausgänge der Originaldaten zeigen auch auf fehlende Räume
        say("     Wegsuche: %s Variante %d fehlt (%s)\n", room.c_str(), variant, e.what());
    }
    return out;
}

// Erster Ausgang auf dem kürzesten Weg zum Zielraum, -1 ohne Weg.
int Playthrough::first_step(const std::string& target, const std::set<std::pair<std::string, int>>& closed) {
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
void Playthrough::attack_blocker() {
    const Actor* p = s.primary_actor();
    if (!p || !free_now() || ap_.dodge_swing(s) || s.ticks() % 8 != 0) return;
    // Ein neuer Angriffsklick setzt den Weg neu (walk_to springt auf dessen ersten Punkt zurück): wer unterwegs ist,
    // wird nicht alle 8 Takte erneut losgeschickt, sonst kommt er nie an.
    if (p->moving()) return;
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
bool Playthrough::leave(int exit, int max) {
    const std::string from = s.room().name;
    const RoomExit* e = s.room().exit(exit);
    if (!e) return fail("kein Ausgang " + num(exit));
    const std::string locked = "Ausgang " + num(exit) + " nach " + e->target + " verschlossen (Schlüssel " +
                               num(items_.lock_of(s, exit) ? items_.lock_of(s, exit)->item : -1) + ")";
    int calm = 0;
    bool no_key = false;
    const bool bot = ap_.fight;
    const bool ok = until(
        [&] {
            if (s.room().name != from) return true;
            // Der Kampf-Bot schlägt auch auf Unerreichbare: solange der Raum zu ist, wählt der Fahrer das Ziel.
            const bool shut = s.exit_blocked(exit) && !(s.door_flags(exit) & GameVars::kDoorOpen);
            ap_.fight = bot && !shut;
            if (shut) attack_blocker();
            const Actor* h = s.primary_actor();
            calm = free_now() ? calm + 1 : 0;
            // Verschlossen (erst ohne Gegner): der erste Klick führt ans Schloss, der nächste durch die Tür.
            const bool lock = items_.exit_locked(s, exit) && (s.door_flags(exit) & GameVars::kDoorOpen);
            if (lock) {
                const DoorKey* k = items_.lock_of(s, exit);
                if (!k || !(k->flag & 1) || !party_item(k->item, nullptr)) return no_key = true;
            }
            const bool unlocking = h && h->pending_unlock == exit && h->moving();
            if (h && calm > 5 && h->pending_exit != exit && !unlocking && (lock || !s.exit_blocked(exit))) {
                s.submit(Command::use_exit(exit, true));
                calm = 0;
            }
            return false;
        },
        max);
    ap_.fight = bot;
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
bool Playthrough::go(const std::string& target) {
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
            say("     Ausgang %d in %s geht nicht: %s\n", exit, from.c_str(), error_.c_str());
            closed.insert({from, exit});
        }
    }
    return fail("nach 80 Räumen nicht in " + target);
}

// ---- Gegenstände ----
const ItemInstance* Playthrough::party_item(int type, int32_t* hero) const {
    for (const PartyMember& m : s.party()) {
        const Actor* a = s.actor(m.handle);
        if (!a) continue;
        for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(*a)))
            if (it->type == type) {
                if (hero) *hero = m.handle;
                return it;
            }
    }
    return nullptr;
}

bool Playthrough::equip(int type) {
    int32_t hero = 0;
    const ItemInstance* it = party_item(type, &hero);
    if (!it) return fail("Gegenstand " + num(type) + " nicht im Rucksack");
    if (!it->equipped && !items_.use(s, hero, it->uid)) return fail("Gegenstand " + num(type) + " nicht ausrüstbar");
    return true;
}

bool Playthrough::use(int type) {
    int32_t hero = 0;
    const ItemInstance* it = party_item(type, &hero);
    if (!it) return fail("Gegenstand " + num(type) + " nicht im Rucksack");
    return items_.use(s, hero, it->uid) || fail("Gegenstand " + num(type) + " nicht benutzbar");
}

// Aufheben wie mit dem Handzeiger: hinlaufen, ItemSystem hebt am Ziel auf. type -1 = alles.
bool Playthrough::take(int type) {
    int taken = 0;
    std::set<int32_t> failed, again;
    for (;;) {
        if (!until_free()) return false;
        const Actor* p = s.primary_actor();
        const ItemInstance* next = nullptr;
        for (const ItemInstance* it : items_.ground_items(s.room().name))
            if ((type < 0 || it->type == type) && !failed.count(it->uid)) next = it;
        if (!next || !p) break;
        const int32_t uid = next->uid;
        items_.request_pickup(s, p->handle, uid);
        s.submit(Command::move_to(next->pos, true));
        const bool ok = until(
            [&] {
                const ItemInstance* it = items_.state().find(uid);
                return !it || it->place != ItemPlace::Ground;
            },
            1500);  // die Kugel des Eises schwebt erst nach dem Klick herab
        if (dead()) return false;
        // Ein verlangter Gegenstand bekommt einen zweiten Klick: in spires/window beginnt unterwegs eine Szene und hält
        // den Helden an (Startwert 41, Karte 4089).
        if (ok)
            ++taken;
        else if (type < 0 || !again.insert(uid).second)
            failed.insert(uid), say("     Gegenstand %d nicht erreichbar\n", items_.state().find(uid)->type);
    }
    return type < 0 || taken > 0 || fail("Gegenstand " + num(type) + " liegt hier nicht");
}

// Truhen öffnen und den Inhalt aufheben.
bool Playthrough::loot() {
    std::vector<int32_t> chests;
    for (const auto& kv : s.actors())
        if (!kv.second.hero && kv.second.prefix('b') && items_.chest_closed(s, kv.first)) chests.push_back(kv.first);
    for (const int32_t c : chests) {
        if (!until_free()) return false;
        if (!s.primary_actor() || !s.actor(c)) continue;
        if (!open_chest(c)) return false;
        for (int i = 0; i < 200; ++i) tick();
    }
    return take(-1);
}

// Eine Truhe öffnen. Ein Treffer unterwegs bricht Gehbefehl und Öffnen ab: wie ein Spieler noch einmal anklicken.
// false nur, wenn der Held stirbt.
bool Playthrough::open_chest(int32_t chest) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (attempt && !until_free()) return false;
        const Actor* p = s.primary_actor();
        if (!p || !s.actor(chest)) return true;
        if (!items_.request_loot(s, p->handle, chest)) {
            say("     Truhe verschlossen (Schlüssel %d)\n", items_.chest_key(s, chest));
            return true;
        }
        s.submit(Command::move_to(s.actor(chest)->position, true));
        if (until([&] { return !items_.chest_closed(s, chest); }, 900)) return true;
        if (dead()) return false;
    }
    say("     Truhe nicht erreichbar\n");
    return true;
}

bool Playthrough::talk(const std::string& id) {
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

// Ein Gegner mit höchstens max_hp Lebenspunkten (ein Imp) in Schlagweite unterbricht mit jedem Treffer den Hieb auf das
// eigentliche Ziel: wie ein Spieler schlägt der Held ihn zuerst, sonst das Ziel.
int32_t Playthrough::harasser(int32_t target, int max_hp) const {
    const Actor* p = s.primary_actor();
    if (!p) return target;
    int32_t best = target;
    float best_d = 200 * 200;
    for (const Actor* a : s.foes()) {
        const float dx = a->position.x - p->position.x, dz = a->position.z - p->position.z, d = dx * dx + dz * dz;
        if (a->handle != target && a->hp_max <= max_hp && d < best_d) best = a->handle, best_d = d;
    }
    return best;
}

bool Playthrough::hostile_left() const {
    const Actor* p = s.primary_actor();
    return p && s.combat() && s.combat()->nearest_hostile(p->handle, 100000, 0, true) != 0;
}

bool Playthrough::fight(int max) {
    ap_.fight = true;
    int calm = 0;
    const bool ok = until([&] { return (calm = hostile_left() || !free_now() ? 0 : calm + 1) > 90; }, max);
    ap_.fight = false;
    return ok;
}

// Glockenseil (rain/towngate): warten, bis die Glocke zurückgeschwungen ist, was man sieht, und nach <delay> Takten
// wieder ziehen (Klickfläche 18).
bool Playthrough::ring(int delay) {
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

// Klickfläche wie ein Spieler (app/game_story.cpp): kein Dialog sperrt die Eingabe, die Fläche gibt es im Raum und ein
// Klick auf ihre Mitte trifft sie, innerhalb des Bildausschnitts von 640x480. Liegt sie außerhalb, läuft der Held erst
// hin, bis die Kamera sie zeigt.
bool Playthrough::click_zone(int type) {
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

bool Playthrough::travel(const std::string& room) {
    if (!until_free()) return false;
    const std::vector<MapPlace>& places = s.story().map_places();
    for (size_t i = 0; i < places.size(); ++i)
        if (places[i].room == room) return s.travel(int(i)) || fail("Reise nach " + room + " abgelehnt");
    return fail("kein Kartenort " + room);
}

// ---- Eine Zeile der Route ----
bool Playthrough::command(const std::string& line) {
    std::istringstream in(line);
    std::string verb, a, b, c;
    in >> verb >> a >> b >> c;
    const int n = std::atoi(a.c_str());
    auto max_or = [](const std::string& v, int d) { return v.empty() ? d : std::atoi(v.c_str()); };
    if (verb == "new") return items_.new_game(), s.new_game(), true;
    if (verb == "load") return load(a);  // Zweig: beim Spielstand eines Abschnitts weiter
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
        return until(  // an einem Schloss: warten, bis der Held dort aufgeschlossen hat
            [&] {
                const Actor* h = s.primary_actor();
                return !h || h->pending_unlock < 0 || !h->moving();
            },
            900);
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
    if (verb == "answer") return ap_.yes = a != "no", true;
    if (verb == "heal") return help_ = a == "on", true;  // Hilfe, nur wo der Kampf-Bot verliert
    if (verb == "take") return take(a == "all" ? -1 : n);
    if (verb == "loot") return loot();
    if (verb == "equip") return equip(n);
    if (verb == "use") return use(n);
    if (verb == "eat") return eat_up();  // essen, bis die Leiste voll ist (vor einem schweren Kampf)
    if (verb == "buy") {
        const int32_t trader = items_.trader_near(s, 100000);
        const Actor* p = s.primary_actor();
        return (trader && p && items_.buy(s, trader, n, ItemSystem::hero_key(*p))) || fail("Kauf " + a + " ging nicht");
    }
    if (verb == "fight") return fight(max_or(a, 20000));
    if (verb == "ring") return ring(n);
    if (verb == "attack") {  // Klick mit Strg auf eine Figur, bis sie tot oder weg ist
        const Actor* t = find_actor(a);
        if (!t) return fail("keine Figur " + a);
        const int32_t h = t->handle;
        int64_t hp = t->hp, since = s.ticks();  // since: the target last lost life
        return until(
            [&] {
                const Actor* x = s.actor(h);
                if (!x || x->dead) return true;
                if (x->hp < hp) since = s.ticks(), hp = x->hp;
                const int32_t goal = harasser(h, s.ticks() - since < kStalled ? kWeak : INT_MAX);
                if (free_now() && !ap_.dodge_swing(s, goal) && ap_.n % 4 == 0)
                    s.submit(Command::act(Command::Action::Slash, goal));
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
                if (x && free_now() && ap_.n % 30 == 0) s.submit(Command::cast(false, x->handle));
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
    if (verb == "bot") return ap_.fight = a == "on", true;  // kämpft nebenbei, solange spätere Befehle warten
    if (verb == "travel") return travel(a);
    if (verb == "have") return party_item(n, nullptr) != nullptr || fail("Gegenstand " + a + " fehlt");
    if (verb == "at") return s.room().name == a || fail("nicht in " + a + ", sondern in " + s.room().name);
    if (verb == "ended") return until([&] { return s.story().ended(); }, max_or(a, 40000));
    if (verb == "look") return look(), true;
    if (verb == "words") {  // Datenwörter des Raumskripts lesen (nur zum Suchen eines Hängers)
        for (int w = n; w <= std::atoi(b.c_str()) && uint32_t(w) < s.vm().data_words(); ++w)
            say(" %d=%d", w, int(s.vm().data_var(uint32_t(w))));
        say("\n");
        return true;
    }
    if (verb == "exits") {  // Ausgänge eines beliebigen Raums (zum Planen der Route)
        say("     %s:", a.c_str());
        for (const auto& e : exits_of(a)) say(" %d=%s", e.first, e.second.c_str());
        say("\n");
        return true;
    }
    return fail("unbekannter Befehl " + verb);
}

// ---- Zustand ausgeben (bei einem Hänger und für "look") ----
void Playthrough::look() const {
    const DialogRunner& d = s.dialog();
    say("     --- %s Variante %d Zustand %d, Takt %lld, Eingabe %d, Dialog %s %s:%s, Film %s\n", s.room().name.c_str(),
        s.room().variant, int(state_of(s.room().name)), (long long)s.ticks(), int(s.input_system()),
        phase_name(d.phase()), d.active() ? d.script().event.c_str() : "", d.active() ? d.script().trigger.c_str() : "",
        s.story().movie().c_str());
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        const std::string walking =  // Ziel hilft, wenn eine Figur am falschen Ort stehen bleibt
            a.path.empty() ? ""
                           : " läuft nach " + num((long long)a.path.back().x) + " " + num((long long)a.path.back().z);
        say("       %s %s%s%s bei %.0f %.0f %.0f, HP %d/%d%s%s%s\n", a.hero ? "Held" : "Figur", a.id.c_str(),
            a.enemy ? " (Gegner)" : "", s.hidden(kv.first) ? " (unsichtbar)" : "", a.position.x, a.position.y,
            a.position.z, int(a.hp), int(a.hp_max), a.dead ? " tot" : "", walking.c_str(),
            !a.hero && s.can_talk(kv.first) ? " ansprechbar" : "");
        const Fighter* f = s.combat() ? s.combat()->fighter(kv.first) : nullptr;
        if (f && a.hero)
            say("         Waffe %d, Schild %d, Fernwaffe %d, Kampfphase %d\n", f->weapon, f->shield, f->ranged,
                int(f->phase));
        else if (f && a.enemy && !a.dead)
            say("         Phase %d, KI %d, bemerkt %d, Ziel %d, Zwang %d, angehalten %d\n", int(f->phase), int(f->ai),
                int(f->alarmed), f->target != 0, f->forced != 0, int(f->halted));
    }
    for (const RoomExit& e : s.room().exits)
        say("       Ausgang %d nach %s%s bei %.0f %.0f %.0f\n", e.exit, e.target.c_str(),
            items_.exit_locked(s, e.exit) ? " (Schloss)"
            : s.exit_blocked(e.exit)      ? " (gesperrt)"
                                          : "",
            e.walk_to.x, e.walk_to.y, e.walk_to.z);
    for (const RoomAnim& r : s.room_anims())
        say("       Animation %s: %d Bilder je %.1f ms%s%s\n", r.name.c_str(), r.frames, r.frame_ms,
            r.loop ? ", Schleife" : "", r.paused ? ", wartet" : "");
    for (const RoomZone& z : s.room().zones)
        say("       Klickfläche %d bei %.0f %.0f %.0f\n", z.type, z.center.x, z.center.y, z.center.z);
    for (const ItemInstance* it : items_.ground_items(s.room().name))
        say("       am Boden: %d %s\n", it->type,
            items_.info(it->type) ? items_.info(it->type)->model_name.c_str() : "?");
    say("       Gold %d, Rucksack:", items_.state().gold);
    for (const ItemInstance* it : items_.party_items(s))
        say(" %d%s%s", it->type, it->equipped ? "*" : "", it->count > 1 ? ("x" + num(it->count)).c_str() : "");
    say("\n       Weltkarte:");
    for (const MapPlace& m : s.story().map_places()) say(" %s", m.room.c_str());
    say("\n       Skriptfunktionen ohne Umsetzung seit Betreten:");
    for (const auto& kv : s.unhandled_counts()) {
        const auto before = unhandled_at_entry_.find(kv.first);
        const uint64_t was = before == unhandled_at_entry_.end() ? 0 : before->second;
        if (kv.second > was) say(" %u(x%llu)", kv.first, (unsigned long long)(kv.second - was));
    }
    say("\n       letzte Dialogzeilen:");
    const std::vector<std::string>& h = d.history();
    for (size_t i = h.size() > 12 ? h.size() - 12 : 0; i < h.size(); ++i) say(" | %s", h[i].c_str());
    say("\n");
}

// Speichern, sobald es geht, und gleich wieder laden (der Spielstand muss zum Weiterspielen taugen).
bool Playthrough::save(const std::string& section) {
    if (!until([&] { return can_save(s) && free_now(); }, 6000)) return fail("Speichern nicht möglich");
    SaveGame g = capture_save(s, "Durchspielen");
    const std::string driver = driver_state();
    if (save_dir.empty()) {
        memory_[section] = std::move(g.session);
        driver_memory_[section] = driver;
    } else {
        write_save_file(save_dir + "/" + section + ".sav", g);
        write_file(save_dir + "/" + section + ".driver", std::vector<uint8_t>(driver.begin(), driver.end()));
    }
    return load(section);
}

// Neben dem Spielstand, was der Fahrer selbst mitführt: Zähler des Autopiloten, geübter Handgriff, Hilfe. Ohne das
// verliefe ein Lauf ab dem Stand anders als der volle (Karte 3983, tests/test_playthrough.cpp).
std::string Playthrough::driver_state() const {
    return ap_.state() + "\n" + lesson_ + "\n" + (help_ ? "1" : "0") + "\n";
}

void Playthrough::restore_driver(const std::string& text) {
    std::istringstream in(text);
    std::string line, help;
    std::getline(in, line);
    ap_.restore(line);
    std::getline(in, lesson_);
    std::getline(in, help);
    help_ = help == "1";
}

bool Playthrough::load(const std::string& section) {
    std::vector<uint8_t> state;
    std::string driver;
    if (save_dir.empty()) {
        const auto it = memory_.find(section);
        if (it == memory_.end()) return fail("Spielstand " + section + " fehlt");
        state = it->second;
        driver = driver_memory_[section];
    } else {
        const std::string path = save_dir + "/" + section + ".sav";
        if (!file_exists(path)) return fail("Spielstand " + path + " fehlt");
        state = read_save_file(path).session;
        const std::string side = save_dir + "/" + section + ".driver";
        if (file_exists(side)) {
            const std::vector<uint8_t> bytes = read_file(side);
            driver.assign(bytes.begin(), bytes.end());
        }
    }
    if (before_load) before_load();
    load_session(s, {state.data(), state.size()});
    if (!driver.empty()) restore_driver(driver);
    last_room_ = s.room().name;
    return true;
}

}  // namespace silver::game

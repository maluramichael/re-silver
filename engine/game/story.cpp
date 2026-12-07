// Handlung (docs/module-handlung.md): Raumwechsel aus Skripten (230, 193), Eingangstür (111), Türmerker (113),
// Weltkarte (11, map.sct), Filme (203, 204) und Spielende (38). Die Skriptfunktionen selbst stehen in
// game/story_api.cpp; hier der Zustand und der Raumwechsel.
#include "game/story.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/game_data.h"
#include "assets/script.h"
#include "core/file.h"
#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "script/game_vars.h"

namespace silver::game {
namespace {

uint32_t global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// Schreiben und Lesen einfacher Werte (little-endian wie x86), wie in game/magic_state.cpp.
class Out {
public:
    explicit Out(std::vector<uint8_t>& b) : b_(b) {}
    void i32(int32_t v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        b_.insert(b_.end(), p, p + sizeof(v));
    }
    void u8(uint8_t v) { b_.push_back(v); }
    void str(const std::string& s) {
        i32(int32_t(s.size()));
        b_.insert(b_.end(), s.begin(), s.end());
    }
    void scene(const SceneChange& c) {
        str(c.room);
        u8(c.has_pos ? 1 : 0);
        i32(int32_t(c.pos.x)), i32(int32_t(c.pos.y)), i32(int32_t(c.pos.z));
        i32(c.arrival), i32(c.entry_door);
        u8(c.set_state ? 1 : 0);
        i32(c.state);
        str(c.why);
    }

private:
    std::vector<uint8_t>& b_;
};

class In {
public:
    explicit In(ByteView v) : r_(v) {}
    int32_t i32() { return r_.i32(); }
    uint8_t u8() { return r_.u8(); }
    std::string str() {
        const uint32_t n = r_.u32();
        if (n > r_.remaining()) throw std::runtime_error("Handlung im Spielstand: Zeichenkette abgeschnitten");
        return r_.chars(n);
    }
    size_t count(size_t min_bytes) {
        const uint32_t n = r_.u32();
        if (n > r_.remaining() / min_bytes) throw std::runtime_error("Handlung im Spielstand: Anzahl unplausibel");
        return n;
    }
    SceneChange scene() {
        SceneChange c;
        c.room = str();
        c.has_pos = u8() != 0;
        c.pos.x = float(i32()), c.pos.y = float(i32()), c.pos.z = float(i32());
        c.arrival = i32(), c.entry_door = i32();
        c.set_state = u8() != 0;
        c.state = i32();
        c.why = str();
        return c;
    }
    size_t remaining() const { return r_.remaining(); }

private:
    ByteReader r_;
};

void fnv(uint64_t& h, int64_t v) {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
    for (size_t i = 0; i < sizeof(v); ++i) {
        h ^= b[i];
        h *= 1099511628211ull;
    }
}

void fnv(uint64_t& h, const std::string& s) {
    for (unsigned char c : s) fnv(h, c);
    fnv(h, int64_t(s.size()));
}

}  // namespace

std::vector<MapPlace> load_map_places(const GameData& data) {
    std::vector<uint8_t> bytes = read_file(data.path("levels/map.sct"));
    const ScriptFile f = parse_script({bytes.data(), bytes.size()});
    std::vector<MapPlace> out;
    for (uint32_t w = 0; w + 9 <= f.data_words(); w += 9) {
        if (f.data_word(w) == -1) break;
        MapPlace p;
        p.room = lower(f.data_string(uint32_t(f.data_word(w)))) + "/" + lower(f.data_string(uint32_t(f.data_word(w + 1))));
        p.entry = f.data_word(w + 2);
        p.name_key = f.data_string(uint32_t(f.data_word(w + 3)));
        p.x = f.data_word(w + 5);
        p.y = f.data_word(w + 6);
        out.push_back(p);
    }
    return out;
}

namespace {
struct P2 {
    float x, y;
};
bool inside(const std::vector<P2>& p, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    return in;
}
float edge_dist(const std::vector<P2>& p, float x, float y) {
    float best = 1e30f;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        const float dx = p[i].x - p[j].x, dy = p[i].y - p[j].y, len = dx * dx + dy * dy;
        float t = len > 0 ? ((x - p[j].x) * dx + (y - p[j].y) * dy) / len : 0;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        const float ex = p[j].x + t * dx - x, ey = p[j].y + t * dy - y;
        const float d = std::sqrt(ex * ex + ey * ey);
        if (d < best) best = d;
    }
    return best;
}
}  // namespace

int zone_at(const GameSession& s, int bg_x, int bg_y) {
    if (!s.has_room()) return -1;
    const Room& r = s.room();
    int best = -1;
    float best_depth = 1e30f;
    for (const RoomZone& z : r.zones) {
        std::vector<P2> poly;
        bool ok = z.polygon.size() >= 3;
        for (const Vec3& v : z.polygon) {
            float px = 0, py = 0, d = 0;
            if (!r.projection.project(v, px, py, d)) ok = false;
            poly.push_back({px, py});
        }
        if (!ok) continue;
        const float fx = float(bg_x) + 0.5f, fy = float(bg_y) + 0.5f;
        if (!inside(poly, fx, fy) && edge_dist(poly, fx, fy) > 4.0f) continue;
        float cx = 0, cy = 0, depth = 0;
        r.projection.project(z.center, cx, cy, depth);
        if (depth < best_depth) best_depth = depth, best = z.type;
    }
    return best;
}

Story::Story(GameSession& s) : s_(s) {}

void Story::reset() {
    entry_door_ = -1;
    visited_.clear();
    map_ = false;
    map_request_ = false;
    save_request_ = false;
    movie_.clear();
    ended_ = false;
    door_flags_.clear();
    away_.clear();
    redirect_actor_ = 0;
    redirect_ = SceneChange();
    has_change_ = false;
    change_ = SceneChange();
}

void Story::entered(const std::string& room, int entry_door) {
    entry_door_ = entry_door;
    visited_.insert(room);
}

bool Story::exit_redirected(int32_t actor) {
    if (!redirect_actor_ || redirect_actor_ != actor) return false;
    redirect_actor_ = 0;
    change_scene(redirect_);
    return true;
}

SceneChange Story::take_change() {
    has_change_ = false;
    SceneChange c = change_;
    change_ = SceneChange();
    return c;
}

void Story::perform(const SceneChange& c) {
    SceneChange l = c;
    l.room = lower(c.room);
    s_.pending_room_.clear();
    s_.enter_room(l.room, l.arrival, true, &l);
}

// 230 change_scene(gebiet, raum, &lage, zielzustand), belegt (docs/funktionen.tsv): ausgeführt am Ende des Takts.
// Mehrere im selben Takt: der erste gilt (wie bei Ausgängen).
void Story::change_scene(const SceneChange& c) {
    if (has_change_) {
        log_line("Takt %lld: Raumwechsel nach %s übergangen, %s steht schon an", (long long)s_.ticks(), c.room.c_str(),
                 change_.room.c_str());
        return;
    }
    change_ = c;
    has_change_ = true;
    log_line("Takt %lld: Raumwechsel nach %s angestoßen (%s), Zustand %s%d", (long long)s_.ticks(), c.room.c_str(),
             c.why.c_str(), c.set_state ? "" : "bleibt ", c.set_state ? c.state : 0);
}

// 193 send_char_to_scene(figur, gebiet, raum, n), vermutet: chains/cells schickt David mit char_exit_door(DAVID, 2)
// durch einen Ausgang und sofort danach nach winter/palace33 (n = 65539 = 0x10003). Ein Held, der gerade zu einem
// Ausgang geht, wechselt nach dem Ausgang in diesen Raum; sonst sofort (am Ende des Takts). n ist offen: das untere
// Wort (3) ist weder in palace33 noch in boilarea ein Ausgang (beide haben 0 bis 2, Test story_explore); Ankunft
// deshalb ohne Tür an der Ankunft des ersten Ausgangs (palace33 Skript 8 stellt David selbst auf). Figuren außer
// den Helden verlassen den Raum nur (gno/screen6 schickt den Herzog nach boilarea; Figuren leben in der Engine je
// Raumbesuch, der Zielraum legt sie selbst an).
void Story::send_char(int32_t actor, const std::string& room, int32_t arrival) {
    Actor* a = s_.find(actor);
    if (!a) return;
    if (!a->hero) {
        if (a->pending_exit < 0) a->gone = true;
        log_line("Takt %lld: %s nach %s geschickt (Figur verlässt den Raum)", (long long)s_.ticks(), a->id.c_str(),
                 room.c_str());
        return;
    }
    SceneChange c;
    c.room = room;
    c.arrival = -1;
    c.entry_door = -1;
    c.why = "193 send_char_to_scene (n " + std::to_string(arrival) + ")";
    if (a->pending_exit >= 0) {
        redirect_actor_ = actor;
        redirect_ = c;
    } else {
        change_scene(c);
    }
}

void Story::click_zone(int type) {
    s_.vars_.set_global(global_index("global_zone_type"), type);
    log_line("Takt %lld: Klickfläche %d (global_zone_type)", (long long)s_.ticks(), type);
}

// 113 schreibt die Türmerker eines anderen Raums (belegt, 0x500390): dasselbe Raumfeld, das die Skripte über
// scene_info_p lesen.
void Story::set_door_flags(const std::string& room, int exit, int32_t flags) {
    door_flags_[std::make_pair(room, exit)] = flags;
    if (exit >= 0 && exit < 8) s_.vars_.set_scene_field(room, GameVars::door_field(exit), flags);
}

int32_t Story::door_flags(const std::string& room, int exit) const {
    auto it = door_flags_.find(std::make_pair(room, exit));
    return it == door_flags_.end() ? 0 : it->second;
}

// 203/204: die Spielvariable MovieActive ist 1, solange der Film läuft (outro/e_cori_1, e_room_2, e_throne warten
// auf !MovieActive). Die Logik steht währenddessen (Story::waiting).
void Story::play_movie(const std::string& rel) {
    movie_ = rel;
    s_.vars_.set_global(global_index("MovieActive"), 1);
    log_line("Takt %lld: Film %s (Logik wartet)", (long long)s_.ticks(), rel.c_str());
    s_.sinks_.movie->play_movie(rel);
}

void Story::finish_movie() {
    if (movie_.empty()) return;
    log_line("Takt %lld: Film %s zu Ende", (long long)s_.ticks(), movie_.c_str());
    movie_.clear();
    s_.vars_.set_global(global_index("MovieActive"), 0);
}

void Story::end_game() {
    if (ended_) return;
    ended_ = true;
    log_line("Takt %lld: Spielende (end_game) in %s", (long long)s_.ticks(),
             s_.has_room() ? s_.room().name.c_str() : "-");
    s_.sinks_.movie->game_completed();
}

void Story::show_map() {
    map_ = true;
    map_request_ = true;
    log_line("Takt %lld: Weltkarte frei (show_map)", (long long)s_.ticks());
}

bool Story::take_map_request() {
    const bool r = map_request_;
    map_request_ = false;
    return r;
}

const std::vector<MapPlace>& Story::map_places() const {
    if (!places_loaded_) {
        places_loaded_ = true;
        try {
            places_ = load_map_places(s_.data());
        } catch (const std::exception& e) {
            log_line("levels/map.sct: %s", e.what());
        }
    }
    return places_;
}

std::vector<bool> Story::visited_places() const {
    std::vector<bool> v;
    for (const MapPlace& p : map_places()) v.push_back(visited(p.room));
    return v;
}

// Reise mit der Karte: Ankunft am Ausgang aus Wort 2 von map.sct (die Gruppe läuft von Türsatz B nach C herein),
// get_entry_door liefert -1 (Ankunft ohne Tür; vermutet, rain/cld_rd_3 loggt bei -1 "map entry from wizard").
bool Story::travel(int place) {
    const std::vector<MapPlace>& places = map_places();
    const char* why = nullptr;
    if (!map_) why = "keine Karte";
    else if (place < 0 || size_t(place) >= places.size()) why = "kein Ort";
    else if (!visited(places[size_t(place)].room)) why = "Ort nicht besucht";
    else if (waiting() || has_change_ || !s_.pending_room_.empty()) why = "Raumwechsel oder Film steht an";
    else if (s_.dialog().active()) why = "Dialog läuft";
    else if (s_.input_system() == 2) why = "Zwischensequenz (Eingabesystem 2)";
    if (why) {
        log_line("Takt %lld: Reise zu Ort %d abgelehnt: %s", (long long)s_.ticks(), place, why);
        return false;
    }
    const MapPlace& p = places[size_t(place)];
    SceneChange c;
    c.room = p.room;
    c.arrival = p.entry;
    c.entry_door = -1;
    c.why = "Weltkarte " + p.name_key;
    perform(c);
    return true;
}

std::vector<std::string> Story::take_kept_chars() {
    std::vector<std::string> out;
    for (const Away& a : away_)
        if (!a.camp) out.push_back(a.id);
    leave_camp(0);
    return out;
}

void Story::leave_camp(int32_t camp) {
    away_.erase(std::remove_if(away_.begin(), away_.end(), [camp](const Away& a) { return a.camp == camp; }), away_.end());
}

bool Story::in_camp(int32_t camp) const {
    return std::any_of(away_.begin(), away_.end(), [camp](const Away& a) { return a.camp == camp; });
}

void Story::write_state(std::vector<uint8_t>& out) const {
    Out o(out);
    o.i32(entry_door_);
    o.i32(int32_t(visited_.size()));
    for (const std::string& r : visited_) o.str(r);
    o.u8(map_ ? 1 : 0);
    o.u8(ended_ ? 1 : 0);
    o.i32(int32_t(door_flags_.size()));
    for (const auto& kv : door_flags_) o.str(kv.first.first), o.i32(kv.first.second), o.i32(kv.second);
    o.i32(redirect_actor_);
    o.scene(redirect_);
    o.i32(int32_t(away_.size()));  // Version 9
    for (const Away& a : away_) o.str(a.id);
    for (const Away& a : away_) o.i32(a.camp);  // Version 10
}

void Story::read_state(ByteView in, bool apply) {
    In r(in);
    const int32_t entry = r.i32();
    std::set<std::string> visited;
    for (size_t n = r.count(4); n > 0; --n) visited.insert(r.str());
    const bool map = r.u8() != 0;
    const bool ended = r.u8() != 0;
    std::map<std::pair<std::string, int>, int32_t> flags;
    for (size_t n = r.count(12); n > 0; --n) {
        std::string room = r.str();
        const int exit = r.i32();
        flags[std::make_pair(room, exit)] = r.i32();
    }
    const int32_t redirect_actor = r.i32();
    SceneChange redirect = r.scene();
    std::vector<Away> away;
    if (r.remaining() != 0)  // ab Version 9
        for (size_t n = r.count(4); n > 0; --n) away.push_back({r.str(), 0});
    if (r.remaining() != 0)  // ab Version 10
        for (Away& a : away) a.camp = r.i32();
    if (r.remaining() != 0) throw std::runtime_error("Handlung im Spielstand: Daten hinter dem Zustand");
    if (!apply) return;
    reset();
    entry_door_ = entry;
    visited_ = std::move(visited);
    map_ = map;
    ended_ = ended;
    door_flags_ = std::move(flags);
    redirect_actor_ = redirect_actor;
    redirect_ = redirect;
    away_ = std::move(away);
}

uint64_t Story::hash() const {
    uint64_t h = 1469598103934665603ull;
    fnv(h, entry_door_);
    for (const std::string& r : visited_) fnv(h, r);
    fnv(h, map_ ? 1 : 0);
    fnv(h, movie_);
    fnv(h, ended_ ? 1 : 0);
    for (const auto& kv : door_flags_) fnv(h, kv.first.first), fnv(h, kv.first.second), fnv(h, kv.second);
    fnv(h, redirect_actor_);
    for (const Away& a : away_) fnv(h, a.id), fnv(h, a.camp);
    fnv(h, has_change_ ? 1 : 0);
    if (has_change_) fnv(h, change_.room);
    return h;
}

}  // namespace silver::game

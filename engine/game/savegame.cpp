#include "game/savegame.h"

#include "game/char_history.h"
#include "game/char_script.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/generators.h"
#include "game/magic.h"
#include "game/story.h"
#include "game/werewolf.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <stdexcept>

#include "assets/game_data.h"
#include "core/file.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "script/vm.h"

namespace silver::game {

namespace {

// ---------------------------------------------------------------------------------------------------------
// Schreiben und Lesen einfacher Werte (little-endian wie x86).

class Writer {
public:
    std::vector<uint8_t> bytes;

    template <typename T>
    void raw(const T& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    void u8(uint8_t v) { raw(v); }
    void b(bool v) { raw(uint8_t(v ? 1 : 0)); }
    void u16(uint16_t v) { raw(v); }
    void i32(int32_t v) { raw(v); }
    void u32(uint32_t v) { raw(v); }
    void i64(int64_t v) { raw(v); }
    void f32(float v) { raw(v); }  // Bitmuster, damit das Laden exakt ist
    void f64(double v) { raw(v); }
    void vec(const Vec3& v) { f32(v.x), f32(v.y), f32(v.z); }
    void str(const std::string& s) {
        u32(uint32_t(s.size()));
        bytes.insert(bytes.end(), s.begin(), s.end());
    }
    void count(size_t n) { u32(uint32_t(n)); }
};

class Reader {
public:
    explicit Reader(ByteView v) : r_(v) {}

    uint8_t u8() { return r_.u8(); }
    bool b() { return r_.u8() != 0; }
    uint16_t u16() { return r_.u16(); }
    int32_t i32() { return r_.i32(); }
    uint32_t u32() { return r_.u32(); }
    int64_t i64() { return r_.read<int64_t>(); }
    float f32() { return r_.read<float>(); }
    double f64() { return r_.read<double>(); }
    Vec3 vec() {
        Vec3 v;
        v.x = f32(), v.y = f32(), v.z = f32();
        return v;
    }
    std::string str() {
        const uint32_t n = u32();
        if (n > r_.remaining()) throw std::runtime_error("Spielstand: Zeichenkette abgeschnitten");
        return r_.chars(n);
    }
    // Anzahl mit Plausibilitätsprüfung (jedes Element braucht mindestens `min_bytes`).
    size_t count(size_t min_bytes = 1) {
        const uint32_t n = u32();
        if (min_bytes && n > r_.remaining() / min_bytes) throw std::runtime_error("Spielstand: Anzahl unplausibel");
        return n;
    }
    size_t remaining() const { return r_.remaining(); }
    ByteView take(size_t n) {
        if (n > r_.remaining()) throw std::runtime_error("Spielstand: Abschnitt abgeschnitten");
        const size_t at = r_.pos();
        r_.skip(n);
        return view_.sub(at, n);
    }
    void set_view(ByteView v) { view_ = v; }

private:
    ByteReader r_;
    ByteView view_;
};

Reader make_reader(ByteView v) {
    Reader r(v);
    r.set_view(v);
    return r;
}

uint32_t tag(const char (&t)[5]) {
    return uint32_t(uint8_t(t[0])) | uint32_t(uint8_t(t[1])) << 8 | uint32_t(uint8_t(t[2])) << 16 |
           uint32_t(uint8_t(t[3])) << 24;
}

}  // namespace

// Zugriff auf die inneren Teile von GameSession und GameApiImpl (dort als friend eingetragen).
class SaveAccess {
public:
    static std::vector<uint8_t> save(const GameSession& s);
    static void load(GameSession& s, ByteView state);
    static bool can_save(const GameSession& s) {
        // Nicht mitten in einem Dialog: dessen Ablauf (Zeile, Sprache) ist kein Teil des Spielstands; das Original
        // speichert beim Chronisten nach dem Gespräch (Handbuch S. 4).
        // Nicht während eines Films aus einem Skript, nach dem Spielende oder mit anstehendem Raumwechsel (230, 193).
        return s.room_ && s.pending_room_.empty() && !(s.vm_ && s.vm_->waiting()) && !s.dialog_->active() &&
               !s.story_->waiting() && !s.story_->has_change() && !(s.combat() && s.combat()->intro_running());
    }
};

std::vector<uint8_t> SaveAccess::save(const GameSession& s) {
    if (!s.room_) throw std::runtime_error("Spielstand: kein Raum geladen");
    if (s.vm_ && s.vm_->waiting())
        throw std::runtime_error("Spielstand: Raumskript wartet mitten in einem Lauf (im nächsten Takt speichern)");
    if (s.dialog_->active()) throw std::runtime_error("Spielstand: mitten in einem Dialog (danach speichern)");
    if (s.story_->waiting() || s.story_->has_change())
        throw std::runtime_error("Spielstand: Film, Spielende oder Raumwechsel steht an");
    Writer w;
    w.u32(kSessionStateVersion);
    w.str(s.room_->name);
    w.i32(
        s.room_
            ->variant);  // Version 6: das geladene Archiv (das Raumfeld +4 kann sich seit dem Betreten geändert haben)
    w.i64(s.tick_);
    w.i32(s.scroll_x_), w.i32(s.scroll_y_);
    w.b(s.force_scroll_);
    w.i32(s.force_x_), w.i32(s.force_y_);
    w.i32(s.input_system_);
    w.i32(s.room_changes_);
    w.str(s.music_);
    w.i32(s.next_handle_), w.i32(s.next_handle_id_);
    w.i32(s.primary_), w.i32(s.david_);

    w.count(s.party_.size());
    for (const PartyMember& m : s.party_) w.i32(m.handle), w.b(m.selected);

    w.count(s.actors_.size());
    for (const auto& kv : s.actors_) {
        const Actor& a = kv.second;
        w.i32(a.handle), w.i32(a.handle_id);
        w.str(a.id);
        w.b(a.hero), w.b(a.enemy), w.b(a.gone);
        w.str(a.stand_anim), w.u32(a.stand_frames);
        w.str(a.anim), w.u32(a.anim_frames);
        w.f32(a.frame);
        w.b(a.one_shot);
        w.vec(a.position);
        w.f32(a.yaw);
        w.count(a.path.size());
        for (const Vec3& p : a.path) w.vec(p);
        w.u32(uint32_t(a.path_index));
        w.b(a.fly), w.b(a.running);
        w.u8(uint8_t(a.state));
        w.i32(a.pending_exit), w.i32(a.follow);
        w.count(a.waypoints.size());
        for (int p : a.waypoints) w.i32(p);
        w.u32(uint32_t(a.waypoint_index));
        w.vec(a.move_dir), w.b(a.move_dir_active);
        w.i32(a.hp), w.i32(a.hp_max), w.i32(a.mp), w.i32(a.mp_max);
        w.f32(a.time_scale);  // Version 4
        // Version 5: Kampffelder der Figur (Schild, Todesbild halten, tot, Gegner im Kampf).
        w.i32(a.shield), w.i32(a.shield_max);
        w.b(a.hold), w.b(a.dead);
        w.i32(a.engaged);
        w.i32(a.pending_unlock);  // Version 22
    }

    w.count(s.room_anims_.size());
    for (const RoomAnim& r : s.room_anims_) {
        w.i32(r.handle), w.str(r.name), w.str(r.path);
        w.i32(r.x), w.i32(r.y), w.b(r.loop);
        w.i64(r.start_tick), w.i32(r.frames), w.f64(r.frame_ms);
        w.i32(r.flag_ptr), w.b(r.paused);  // Version 6
        w.i64(r.drawn_tick);               // Version 14
    }
    w.count(s.waypoints_.size());
    for (const Vec3& p : s.waypoints_) w.vec(p);
    w.count(s.room_memory_.size());
    for (const auto& kv : s.room_memory_)
        w.str(kv.first.first), w.i32(kv.first.second), w.i32(kv.second[0]), w.i32(kv.second[1]), w.i32(kv.second[2]);
    w.count(s.loop_sounds_.size());
    for (const auto& kv : s.loop_sounds_)
        w.i32(kv.first), w.i32(kv.second.set), w.i32(kv.second.number), w.b(kv.second.has_pos), w.vec(kv.second.pos);

    // Spielvariablen: global, Objektfelder, Raumzustände aller Räume, Gebietsfelder.
    w.u32(GameVars::kGlobalCount);
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) w.i32(s.vars_.global(b));
    w.count(s.vars_.object_fields().size());
    for (const auto& kv : s.vars_.object_fields())
        w.i32(std::get<0>(kv.first)), w.u32(std::get<1>(kv.first)), w.u32(std::get<2>(kv.first)), w.i32(kv.second);
    w.count(s.vars_.scene_fields().size());
    for (const auto& kv : s.vars_.scene_fields()) w.str(kv.first.first), w.u32(kv.first.second), w.i32(kv.second);
    w.count(s.vars_.level_fields().size());
    for (const auto& kv : s.vars_.level_fields()) w.str(kv.first.first), w.u32(kv.first.second), w.i32(kv.second);

    // Datenvariablen des Raumskripts: gelten je Raumbesuch (docs/module-vm.md, vermutet), deshalb nur der laufende
    // Raum. Die Skripte halten darin Zustand während des Besuchs (Merker, Zähler, Figurkennungen).
    const bool vm_loaded = s.vm_ && s.vm_->loaded();
    w.b(vm_loaded);
    const uint32_t words = vm_loaded ? s.vm_->data_words() : 0;
    w.u32(words);
    for (uint32_t i = 0; i < words; ++i) w.i32(s.vm_->data_var(i));

    // Skriptschnittstelle: geladene Animationsnamen, Zähler der Kennungen, Zustand der NullApi (Zufall, Zeitgeber).
    const GameApiImpl& api = *s.api_;
    w.count(api.anims_.size());
    for (const std::string& n : api.anims_) w.str(n);
    w.i32(api.next_sound_), w.i32(api.next_room_anim_);
    const NullApi::State ns = api.state();
    w.count(ns.handles_by_id.size());
    for (const auto& kv : ns.handles_by_id) w.i32(kv.first), w.i32(kv.second);
    w.i32(ns.next_handle), w.u32(ns.random), w.i32(ns.timer_start);

    // Version 2: Dialogzustand, den die Raumskripte setzen und abfragen (264, 268, 110/269, 74, 109).
    const DialogRunner& d = *s.dialog_;
    w.count(d.topics_.size());
    for (const auto& kv : d.topics_) w.str(kv.first), w.i32(kv.second);
    w.count(d.char_triggers_.size());
    for (const auto& kv : d.char_triggers_) w.i32(kv.first), w.str(kv.second);
    w.str(d.room_trigger_);
    w.i32(d.break_), w.i32(d.answer_), w.i32(d.saved_input_);
    w.u32(d.serial_), w.i32(d.next_speech_);

    // Version 3: Gegenstände (Rucksäcke, Ausrüstung, Boden, Gold, Munition, Schlösser) über die Senke.
    std::vector<uint8_t> items;
    const bool has_items = s.sinks_.items && s.sinks_.items->save_state(items);
    w.b(has_items);
    w.count(items.size());
    w.bytes.insert(w.bytes.end(), items.begin(), items.end());

    // Version 4: Magie (Kugeln, Stufen, Effekte, Geschosse, laufende Zauber, Verlangsamung, Zufall).
    std::vector<uint8_t> magic;
    s.magic_->write_state(magic);
    w.count(magic.size());
    w.bytes.insert(w.bytes.end(), magic.begin(), magic.end());

    // Version 5: Kampf (Kämpfer je Figur mit Seite, KI, Ausrüstung, laufendem Angriff, Zeitpunkten; Zufall;
    // Gruppe tot). Leer, wenn die Session einen fremden CombatSink hat.
    std::vector<uint8_t> combat;
    if (s.combat_) s.combat_->write_state(combat);
    w.count(combat.size());
    w.bytes.insert(w.bytes.end(), combat.begin(), combat.end());
    // Version 6: Handlung (Eingangstür, besuchte Räume, Karte, Türmerker, 193 unterwegs).
    std::vector<uint8_t> story;
    s.story_->write_state(story);
    w.count(story.size());
    w.bytes.insert(w.bytes.end(), story.begin(), story.end());
    // Version 7: Befehlslisten der Figuren (263, 277).
    const std::vector<CharScripts::Entry> lists = s.charscripts_->snapshot();
    w.count(lists.size());
    for (const CharScripts::Entry& e : lists) {  // Version 15: Zustände wie in der Exe, samt Gespräch
        w.i32(e.actor), w.i32(e.head), w.i32(e.base), w.i32(e.pc), w.i32(e.state), w.i32(e.count);
        w.i32(e.index), w.i32(e.rounds), w.i32(e.partner);
        w.f32(e.goal.x), w.f32(e.goal.y), w.f32(e.goal.z);
        w.b(e.bad);
    }
    // Version 8: Gegnergeneratoren (164, 165).
    std::vector<uint8_t> gens;
    s.generators_->write_state(gens);
    w.count(gens.size());
    w.bytes.insert(w.bytes.end(), gens.begin(), gens.end());
    // Version 11: Truhen in verlassenen Räumen (game/char_history.h).
    w.count(s.history_->rooms_.size());
    for (const auto& kv : s.history_->rooms_) {
        w.str(kv.first);
        w.count(kv.second.size());
        for (const CharHistory::Entry& e : kv.second)
            w.i32(e.handle), w.i32(e.handle_id), w.str(e.id), w.vec(e.position), w.f32(e.yaw), w.b(e.hero);
    }
    // Version 12: Werte der Gefährten, die die Gruppe verlassen haben.
    w.count(s.history_->heroes_.size());
    for (const auto& kv : s.history_->heroes_) {
        const CharHistory::Hero& h = kv.second;
        w.i32(kv.first), w.i32(h.handle), w.i32(h.hp_max), w.i32(h.mp), w.i32(h.mp_max), w.i32(h.orb);
    }
    w.i32(s.force_speed_), w.i32(s.force_follow_);  // Version 13: Kamerafahrt
    w.i64(s.local_timer_);                          // Version 17: Zeitgeber 213
    w.count(s.teleports_.size());                   // Version 18: Teleportfelder (153)
    for (const HeroTeleport& t : s.teleports_) {
        w.vec(t.pad), w.f32(t.radius), w.u32(t.next);
        w.count(t.targets.size());
        for (const Vec3& p : t.targets) w.vec(p);
    }
    w.i32(s.doors_.frames), w.i32(s.doors_.index), w.i32(s.doors_.unreachable), w.b(s.doors_.open);  // Version 19
    return w.bytes;
}

void SaveAccess::load(GameSession& s, ByteView state) {
    Reader r = make_reader(state);
    const uint32_t version = r.u32();
    if (version == 0 || version > kSessionStateVersion)
        throw std::runtime_error("Spielstand: Zustand in Version " + std::to_string(version) + ", erwartet bis " +
                                 std::to_string(kSessionStateVersion));
    // Erst alles lesen, dann ersetzen.
    const std::string room = r.str();
    const int variant = version >= 6 ? r.i32() : 0;  // vor Version 6 lud der Kern immer <raum>.pak
    const int64_t tick = r.i64();
    const int scroll_x = r.i32(), scroll_y = r.i32();
    const bool force_scroll = r.b();
    const int force_x = r.i32(), force_y = r.i32();
    const int32_t input_system = r.i32();
    const int room_changes = r.i32();
    const std::string music = r.str();
    const int32_t next_handle = r.i32(), next_handle_id = r.i32();
    const int primary = r.i32();
    const int32_t david = r.i32();

    std::vector<PartyMember> party(r.count(5));
    for (PartyMember& m : party) m.handle = r.i32(), m.selected = r.b();
    // Both count up in a game; from there on the numbers made of them would not fit into 32 bits.
    constexpr int32_t kMaxCounter = 1 << 24;
    if (next_handle < 0 || next_handle > kMaxCounter || next_handle_id < 0 || next_handle_id > kMaxCounter)
        throw std::runtime_error("Spielstand: Nummer der nächsten Figur unplausibel");

    std::map<int32_t, Actor> actors;
    for (size_t n = r.count(40); n > 0; --n) {
        Actor a;
        a.handle = r.i32(), a.handle_id = r.i32();
        a.id = r.str();
        a.hero = r.b(), a.enemy = r.b(), a.gone = r.b();
        a.stand_anim = r.str(), a.stand_frames = r.u32();
        a.anim = r.str(), a.anim_frames = r.u32();
        a.frame = r.f32();
        a.one_shot = r.b();
        a.position = r.vec();
        a.yaw = r.f32();
        a.path.resize(r.count(12));
        for (Vec3& p : a.path) p = r.vec();
        a.path_index = r.u32();
        a.fly = r.b(), a.running = r.b();
        a.state = ActorState(r.u8());
        a.pending_exit = r.i32(), a.follow = r.i32();
        a.waypoints.resize(r.count(4));
        for (int& p : a.waypoints) p = r.i32();
        a.waypoint_index = r.u32();
        a.move_dir = r.vec(), a.move_dir_active = r.b();
        a.hp = r.i32(), a.hp_max = r.i32(), a.mp = r.i32(), a.mp_max = r.i32();
        if (version >= 4) a.time_scale = r.f32();
        if (version >= 5) {
            a.shield = r.i32(), a.shield_max = r.i32();
            a.hold = r.b(), a.dead = r.b();
            a.engaged = r.i32();
        }
        if (version >= 22) a.pending_unlock = r.i32();
        if (actors.count(a.handle)) throw std::runtime_error("Spielstand: Figur doppelt");
        actors[a.handle] = a;
    }

    std::vector<RoomAnim> anims(r.count(20));
    for (RoomAnim& a : anims) {
        a.handle = r.i32(), a.name = r.str(), a.path = r.str();
        a.x = r.i32(), a.y = r.i32(), a.loop = r.b();
        a.start_tick = r.i64(), a.frames = r.i32(), a.frame_ms = r.f64();
        if (version >= 6) a.flag_ptr = r.i32(), a.paused = r.b();
        if (version >= 14) a.drawn_tick = r.i64();  // älter: 0, also Reihenfolge der Liste wie bisher
        // Vor 21 stand bei einer wartenden Animation der Takt des Anlegens: sie wartete immer auf dem ersten Bild.
        if (version < 21 && a.paused) a.start_tick = tick;
    }
    std::vector<Vec3> waypoints(r.count(12));
    for (Vec3& p : waypoints) p = r.vec();
    std::map<std::pair<std::string, int32_t>, std::array<int32_t, 3>> memory;
    for (size_t n = r.count(20); n > 0; --n) {
        std::string k = r.str();
        const int32_t id = r.i32();
        std::array<int32_t, 3>& m = memory[std::make_pair(k, id)];
        if (version >= 6) {
            for (int32_t& v : m) v = r.i32();
        } else {
            // bis Version 5 als Lage (float) gespeichert, die Werte sind ganzzahlig
            const Vec3 p = r.vec();
            m = {int32_t(std::lround(p.x)), int32_t(std::lround(p.y)), int32_t(std::lround(p.z))};
        }
    }
    std::map<int32_t, GameSession::LoopSound> loops;
    for (size_t n = r.count(25); n > 0; --n) {
        const int32_t h = r.i32();
        GameSession::LoopSound& l = loops[h];
        l.set = r.i32(), l.number = r.i32(), l.has_pos = r.b(), l.pos = r.vec();
    }

    const uint32_t globals_n = r.u32();
    if (globals_n != GameVars::kGlobalCount)
        throw std::runtime_error("Spielstand: Zahl der Spielvariablen passt nicht");
    std::vector<int32_t> globals(globals_n);
    for (int32_t& g : globals) g = r.i32();
    std::map<GameVars::ObjectKey, int32_t> objects;
    for (size_t n = r.count(16); n > 0; --n) {
        const int32_t o = r.i32();
        const uint32_t p = r.u32(), off = r.u32();
        objects[std::make_tuple(o, p, off)] = r.i32();
    }
    std::map<GameVars::NamedKey, int32_t> scenes, levels;
    for (size_t n = r.count(12); n > 0; --n) {
        std::string k = r.str();
        const uint32_t off = r.u32();
        scenes[std::make_pair(k, off)] = r.i32();
    }
    for (size_t n = r.count(12); n > 0; --n) {
        std::string k = r.str();
        const uint32_t off = r.u32();
        levels[std::make_pair(k, off)] = r.i32();
    }

    const bool vm_loaded = r.b();
    std::vector<int32_t> data(r.count(4));
    for (int32_t& d : data) d = r.i32();

    std::vector<std::string> api_anims(r.count(4));
    for (std::string& n : api_anims) n = r.str();
    const int32_t next_sound = r.i32(), next_room_anim = r.i32();
    NullApi::State ns;
    for (size_t n = r.count(8); n > 0; --n) {
        const int32_t k = r.i32();
        ns.handles_by_id[k] = r.i32();
    }
    ns.next_handle = r.i32(), ns.random = r.u32(), ns.timer_start = r.i32();
    if (ns.next_handle < 0 || ns.next_handle > kMaxCounter)
        throw std::runtime_error("Spielstand: Nummer des nächsten Objekts unplausibel");
    std::map<std::string, int32_t> topics;
    std::map<int32_t, std::string> char_triggers;
    std::string room_trigger = "NULL";
    int32_t brk = 0, answer = -1, saved_input = 1, next_speech = 1;
    uint32_t serial = 0;
    if (version >= 2) {
        for (size_t n = r.count(8); n > 0; --n) {
            std::string k = r.str();
            topics[k] = r.i32();
        }
        for (size_t n = r.count(8); n > 0; --n) {
            const int32_t a = r.i32();
            char_triggers[a] = r.str();
        }
        room_trigger = r.str();
        brk = r.i32(), answer = r.i32(), saved_input = r.i32();
        serial = r.u32(), next_speech = r.i32();
    }
    bool has_items = false;
    ByteView items_state;
    if (version >= 3) {
        has_items = r.b();
        items_state = r.take(r.count(0));
        // Vor dem Ersetzen prüfen, damit ein kaputter Stand die Session unverändert lässt.
        if (has_items && s.sinks_.items) s.sinks_.items->check_state(items_state);
    }
    ByteView magic_state;
    const bool has_magic = version >= 4;
    if (has_magic) {
        magic_state = r.take(r.count(0));
        s.magic_->read_state(magic_state, false);  // nur prüfen
    }
    ByteView combat_state;
    const bool has_combat = version >= 5;
    if (has_combat) {
        combat_state = r.take(r.count(0));
        if (s.combat_ && combat_state.size) s.combat_->read_state(combat_state, false);  // nur prüfen
    }
    ByteView story_state;
    const bool has_story = version >= 6;
    if (has_story) {
        story_state = r.take(r.count(0));
        s.story_->read_state(story_state, false);  // nur prüfen
    }
    std::vector<CharScripts::Entry> lists;
    if (version >= 7) {
        const size_t n = r.count(16);
        for (size_t i = 0; i < n; ++i) {
            CharScripts::Entry e;
            e.actor = r.i32(), e.head = r.i32();
            if (version >= 15) {
                e.base = r.i32(), e.pc = r.i32(), e.state = r.i32(), e.count = r.i32();
                e.index = r.i32(), e.rounds = r.i32(), e.partner = r.i32();
                e.goal.x = r.f32(), e.goal.y = r.f32(), e.goal.z = r.f32();
            } else {
                e.base = e.head, e.pc = r.i32(), e.count = r.i32();
                const bool polling = r.b(), halted = r.b();
                e.state = polling || halted ? 2 : 1;
            }
            e.bad = r.b();
            lists.push_back(e);
        }
    }
    ByteView gens_state;
    if (version >= 8) {
        gens_state = r.take(r.count(0));
        s.generators_->read_state(gens_state, false, version >= 23);  // nur prüfen
    }
    std::map<std::string, std::vector<CharHistory::Entry>> history;
    if (version >= 11) {
        for (size_t n = r.count(8); n > 0; --n) {
            std::vector<CharHistory::Entry>& list = history[r.str()];
            list.resize(r.count(28));
            for (CharHistory::Entry& e : list) {
                e.handle = r.i32(), e.handle_id = r.i32(), e.id = r.str(), e.position = r.vec(), e.yaw = r.f32();
                if (version >= 20) e.hero = r.b();
            }
        }
    }
    std::map<int32_t, CharHistory::Hero> heroes;
    if (version >= 12) {
        for (size_t n = r.count(24); n > 0; --n) {
            CharHistory::Hero& h = heroes[r.i32()];
            h.handle = r.i32(), h.hp_max = r.i32(), h.mp = r.i32(), h.mp_max = r.i32(), h.orb = r.i32();
        }
    }
    int32_t force_speed = 0, force_follow = 0;
    if (version >= 13) force_speed = r.i32(), force_follow = r.i32();
    int64_t local_timer = 0;
    if (version >= 17) local_timer = r.i64();
    std::vector<HeroTeleport> teleports;
    if (version >= 18) {
        for (size_t n = r.count(24); n > 0; --n) {
            HeroTeleport t;
            t.pad = r.vec(), t.radius = r.f32(), t.next = r.u32();
            for (size_t m = r.count(12); m > 0; --m) t.targets.push_back(r.vec());
            teleports.push_back(std::move(t));
        }
    }
    DoorWatch doors;
    if (version >= 19) doors.frames = r.i32(), doors.index = r.i32(), doors.unreachable = r.i32(), doors.open = r.b();
    if (r.remaining() != 0) throw std::runtime_error("Spielstand: Daten hinter dem Zustand");
    if (primary < 0 || (!party.empty() && primary >= int(party.size())))
        throw std::runtime_error("Spielstand: primärer Held außerhalb der Gruppe");

    // Raum laden (kann werfen; die Session ist bis hier unverändert).
    std::unique_ptr<Room> next = load_room(s.data_, s.levels_, room, variant);
    for (auto& kv : actors) kv.second.set = &s.chars_.get(kv.second.id);
    std::unique_ptr<ScriptVm> vm(new ScriptVm(*s.api_, s.vars_));
    const int32_t keep_level = s.vars_.global(GameVars::kCurrentLevel);
    const int32_t keep_scene = s.vars_.global(GameVars::kCurrentScene);
    if (vm_loaded && next->has_script) {
        vm->load(next->script, next->name, next->zone);  // setzt CURRENT_LEVEL/SCENE, die Werte kommen unten zurück
        if (vm->data_words() != data.size()) {
            s.vars_.set_global(GameVars::kCurrentLevel, keep_level);
            s.vars_.set_global(GameVars::kCurrentScene, keep_scene);
            throw std::runtime_error("Spielstand: Datenabschnitt des Raumskripts " + room + " hat " +
                                     std::to_string(vm->data_words()) + " Wörter, gespeichert " +
                                     std::to_string(data.size()) + " (andere Spieldaten?)");
        }
        for (uint32_t i = 0; i < data.size(); ++i) vm->set_data_var(i, data[i]);
    } else if (vm_loaded || !data.empty()) {
        throw std::runtime_error("Spielstand: Raum " + room + " hat kein Skript, der Stand erwartet eins");
    }

    // Ab hier wird ersetzt.
    s.sinks_.audio->stop_room_sounds();
    s.reset_state();
    s.vm_ = std::move(vm);
    s.room_ = std::move(next);
    s.tick_ = tick;
    s.scroll_x_ = scroll_x, s.scroll_y_ = scroll_y;
    s.force_scroll_ = force_scroll, s.force_x_ = force_x, s.force_y_ = force_y;
    s.input_system_ = input_system;
    s.room_changes_ = room_changes;
    s.music_ = music;
    s.next_handle_ = next_handle, s.next_handle_id_ = next_handle_id;
    s.primary_ = primary, s.david_ = david;
    s.party_ = std::move(party);
    s.actors_ = std::move(actors);
    s.room_anims_ = std::move(anims);
    s.waypoints_ = std::move(waypoints);
    s.room_memory_ = std::move(memory);
    s.history_->rooms_ = std::move(history);
    s.history_->heroes_ = std::move(heroes);
    s.force_speed_ = force_speed, s.force_follow_ = force_follow;
    s.local_timer_ = local_timer;
    s.teleports_ = std::move(teleports);
    s.doors_ = doors;
    s.loop_sounds_ = std::move(loops);
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) s.vars_.set_global(b, globals[b]);
    s.vars_.replace_fields(std::move(objects), std::move(scenes), std::move(levels));
    s.api_->anims_ = std::move(api_anims);
    s.api_->next_sound_ = next_sound;
    s.api_->next_room_anim_ = next_room_anim;
    s.api_->set_state(ns);
    // Dialog: ENG des Raums laden wie beim Betreten, dann den Zustand der Skriptseite zurücksetzen.
    DialogRunner& d = *s.dialog_;
    d.enter_room(room);
    d.topics_ = std::move(topics);
    d.char_triggers_ = std::move(char_triggers);
    d.room_trigger_ = room_trigger;
    d.break_ = brk, d.answer_ = answer, d.saved_input_ = saved_input;
    d.serial_ = serial, d.next_speech_ = next_speech;
    if (has_items && s.sinks_.items) s.sinks_.items->load_state(items_state);
    if (has_magic) s.magic_->read_state(magic_state, true);
    for (auto& kv : s.actors_)
        if (kv.second.hero) werewolf::restore(s, kv.second);
    // Kampf: nach den Figuren (Fighter::info kommt aus ihnen). Ältere Stände: Kämpfer neu anlegen.
    if (s.combat_) {
        if (has_combat && combat_state.size)
            s.combat_->read_state(combat_state, true);
        else
            s.combat_->rebuild_from_actors();
    }
    s.charscripts_->restore(lists);
    if (version >= 8)
        s.generators_->read_state(gens_state, true, version >= 23);
    else
        s.generators_->clear();
    if (has_story) {
        s.story_->read_state(story_state, true);
    } else {
        s.story_->entered(room, -1);  // ältere Stände: Eingangstür unbekannt, nur der Raum gilt als besucht
    }

    // Ton: Musik und Raumgeräusche in Schleife wieder anwerfen (gleiche Kennungen wie vorher).
    s.sinks_.audio->play_music(s.music_);
    for (const auto& kv : s.loop_sounds_)
        s.sinks_.audio->play_sound(kv.first, kv.second.set, kv.second.number, true, kv.second.has_pos, kv.second.pos);
}

std::vector<uint8_t> save_session(const GameSession& s) {
    return SaveAccess::save(s);
}
void load_session(GameSession& s, ByteView state) {
    SaveAccess::load(s, state);
}
bool can_save(const GameSession& s) {
    return SaveAccess::can_save(s);
}

SaveGame capture_save(const GameSession& s, const std::string& name) {
    SaveGame g;
    g.info.name = name.substr(0, kMaxSaveName);
    g.info.saved_at = int64_t(std::time(nullptr));
    g.info.room = s.has_room() ? s.room().name : std::string();
    g.info.ticks = s.ticks();
    g.session = save_session(s);
    return g;
}

SaveGame save_to_slot(GameSession& s, SaveStore& store, int slot, const std::string& name, const SavePreview& preview) {
    const int32_t before = s.vars().global(GameVars::kSavedGames);
    s.vars().set_global(GameVars::kSavedGames, before + 1);
    try {
        SaveGame g = capture_save(s, name);
        g.preview = preview;
        store.write(slot, g);
        return g;
    } catch (...) {
        s.vars().set_global(GameVars::kSavedGames, before);
        throw;
    }
}

SavePreview make_preview(const uint32_t* pixels, int width, int height, int w, int h) {
    SavePreview p;
    if (!pixels || width <= 0 || height <= 0 || w <= 0 || h <= 0) return p;
    p.width = w, p.height = h;
    p.pixels.resize(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const int y0 = y * height / h, y1 = std::max(y0 + 1, (y + 1) * height / h);
        for (int x = 0; x < w; ++x) {
            const int x0 = x * width / w, x1 = std::max(x0 + 1, (x + 1) * width / w);
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int sy = y0; sy < y1 && sy < height; ++sy)
                for (int sx = x0; sx < x1 && sx < width; ++sx) {
                    const uint32_t c = pixels[size_t(sy) * width + sx];
                    r += (c >> 16) & 0xff, g += (c >> 8) & 0xff, b += c & 0xff, ++n;
                }
            if (n) p.pixels[size_t(y) * w + x] = ((r / n) << 16) | ((g / n) << 8) | (b / n);
        }
    }
    return p;
}

// CRC-32 nach dem verbreiteten Verfahren (Polynom 0xEDB88320 gespiegelt, Start und Ende mit ~0), Tabelle zur Laufzeit.
uint32_t crc32(ByteView data, uint32_t crc) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < data.size; ++i) crc = table[(crc ^ data.data[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

std::vector<uint8_t> encode_save(const SaveGame& g) {
    Writer w;
    w.raw(tag("RSAV"));
    w.u32(kSaveVersion);
    w.u32(4);
    auto section = [&](const char(&t)[5], const std::vector<uint8_t>& body) {
        w.raw(tag(t));
        w.u32(uint32_t(body.size()));
        w.bytes.insert(w.bytes.end(), body.begin(), body.end());
    };
    Writer info;
    info.str(g.info.name.substr(0, kMaxSaveName));
    info.i64(g.info.saved_at);
    info.str(g.info.room);
    info.i64(g.info.ticks);
    section("INFO", info.bytes);
    Writer prev;
    const bool has_preview = g.preview.width > 0 && g.preview.height > 0 &&
                             g.preview.pixels.size() == size_t(g.preview.width) * g.preview.height;
    prev.u16(uint16_t(has_preview ? g.preview.width : 0));
    prev.u16(uint16_t(has_preview ? g.preview.height : 0));
    if (has_preview)
        for (uint32_t c : g.preview.pixels) prev.u8(uint8_t(c >> 16)), prev.u8(uint8_t(c >> 8)), prev.u8(uint8_t(c));
    section("PREV", prev.bytes);
    section("SESS", g.session);
    Writer items;
    items.count(g.items.size());
    for (const SaveItem& it : g.items)
        items.i32(it.owner), items.i32(it.type), items.i32(it.count), items.i32(it.charge), items.u32(it.flags);
    section("ITEM", items.bytes);
    w.u32(crc32({w.bytes.data(), w.bytes.size()}));
    return w.bytes;
}

SaveGame decode_save(ByteView file, bool info_only) {
    if (file.size < 16) throw std::runtime_error("Spielstand: Datei zu kurz");
    if (file.read<uint32_t>(0) != tag("RSAV")) throw std::runtime_error("Spielstand: keine Spielstandsdatei (Kennung)");
    const uint32_t stored = file.read<uint32_t>(file.size - 4);
    if (crc32(file.sub(0, file.size - 4)) != stored)
        throw std::runtime_error("Spielstand: Prüfsumme falsch (Datei beschädigt)");
    Reader r = make_reader(file.sub(0, file.size - 4));
    r.u32();
    SaveGame g;
    g.info.version = r.u32();
    if (g.info.version == 0 || g.info.version > kSaveVersion)
        throw std::runtime_error("Spielstand: Formatversion " + std::to_string(g.info.version) + " ist neuer als " +
                                 std::to_string(kSaveVersion));
    const uint32_t sections = r.u32();
    bool have_info = false, have_session = false;
    for (uint32_t i = 0; i < sections; ++i) {
        const uint32_t t = r.u32();
        const uint32_t n = r.u32();
        ByteView body = r.take(n);
        Reader b = make_reader(body);
        if (t == tag("INFO")) {
            g.info.name = b.str();
            g.info.saved_at = b.i64();
            g.info.room = b.str();
            g.info.ticks = b.i64();
            have_info = true;
        } else if (t == tag("PREV")) {
            const int w = b.u16(), h = b.u16();
            if (size_t(w) * h * 3 > b.remaining()) throw std::runtime_error("Spielstand: Vorschaubild abgeschnitten");
            g.preview.width = w, g.preview.height = h;
            g.preview.pixels.resize(size_t(w) * h);
            for (uint32_t& c : g.preview.pixels) {
                const uint32_t rr = b.u8(), gg = b.u8(), bb = b.u8();
                c = (rr << 16) | (gg << 8) | bb;
            }
        } else if (t == tag("SESS")) {
            have_session = true;
            if (!info_only) g.session.assign(body.begin(), body.end());
        } else if (t == tag("ITEM")) {
            if (info_only) continue;
            g.items.resize(b.count(20));
            for (SaveItem& it : g.items)
                it.owner = b.i32(), it.type = b.i32(), it.count = b.i32(), it.charge = b.i32(), it.flags = b.u32();
        }
        // Unbekannte Abschnitte: übergehen.
    }
    if (r.remaining() != 0) throw std::runtime_error("Spielstand: Daten hinter dem letzten Abschnitt");
    if (!have_info || !have_session) throw std::runtime_error("Spielstand: Abschnitt INFO oder SESS fehlt");
    return g;
}

std::string format_save_time(int64_t saved_at) {
    const std::time_t t = std::time_t(saved_at);
    std::tm tm = {};
#ifdef _WIN32
    if (localtime_s(&tm, &t) != 0) return std::string();
#else
    if (!localtime_r(&t, &tm)) return std::string();
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d.%02d.%04d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900,
                  tm.tm_hour, tm.tm_min);
    return buf;
}

std::string format_play_time(int64_t ticks) {
    const int64_t s = ticks / kTicksPerSecond;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", (long long)(s / 3600), (long long)(s / 60 % 60),
                  (long long)(s % 60));
    return buf;
}

// ---------------------------------------------------------------------------------------------------------
// Ablage

void write_save_file(const std::string& path, const SaveGame& g) {
    const size_t slash = path.find_last_of("\\/");
    if (slash != std::string::npos) make_directory(path.substr(0, slash));  // gibt es den Ordner schon: kein Fehler
    const std::string tmp = path + ".tmp";
    write_file(tmp, encode_save(g));
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        throw std::runtime_error("Spielstand: kann " + path + " nicht schreiben");
    }
}

SaveGame read_save_file(const std::string& path) {
    std::vector<uint8_t> bytes = read_file(path);
    return decode_save({bytes.data(), bytes.size()});
}

SaveStore::SaveStore(std::string dir, int slots) : dir_(std::move(dir)), slots_(slots < 1 ? 1 : slots) {}

std::string SaveStore::default_dir() {
    return path_join(exe_directory(), "saves");
}

void SaveStore::check_slot(int slot) const {
    if (slot < 0 || slot >= slots_)
        throw std::runtime_error("Spielstand: Platz " + std::to_string(slot + 1) + " gibt es nicht");
}

std::string SaveStore::path(int slot) const {
    check_slot(slot);
    char name[32];
    std::snprintf(name, sizeof(name), "save%02d.sav", slot + 1);
    return path_join(dir_, name);
}

bool SaveStore::exists(int slot) const {
    return file_exists(path(slot));
}

SaveStore::Entry SaveStore::entry(int slot) const {
    Entry e;
    const std::string p = path(slot);
    if (!file_exists(p)) return e;
    e.used = true;
    try {
        std::vector<uint8_t> bytes = read_file(p);
        SaveGame g = decode_save({bytes.data(), bytes.size()}, true);
        e.info = g.info;
        e.preview = std::move(g.preview);
    } catch (const std::exception& ex) {
        e.broken = true;
        e.error = ex.what();
    }
    return e;
}

std::vector<SaveStore::Entry> SaveStore::list() const {
    std::vector<Entry> out;
    out.reserve(size_t(slots_ > 0 ? slots_ : 0));
    for (int i = 0; i < slots_; ++i) out.push_back(entry(i));
    return out;
}

void SaveStore::write(int slot, const SaveGame& g) {
    write_save_file(path(slot), g);
}

SaveGame SaveStore::read(int slot) const {
    return read_save_file(path(slot));
}

bool SaveStore::remove(int slot) {
    return std::remove(path(slot).c_str()) == 0;
}

}  // namespace silver::game

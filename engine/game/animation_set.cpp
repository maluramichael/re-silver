#include "game/animation_set.h"

#include <cctype>
#include <cmath>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/script.h"
#include "core/file.h"
#include "core/log.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"
#include "script/null_api.h"
#include "script/vm.h"

namespace silver::game {

std::string lower_ascii(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

namespace {

uint32_t find_global(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

std::string strip_tail(std::string s) {
    while (!s.empty() && (s.back() == '.' || s.back() == '!' || s.back() == '*' || s.back() == ' ')) s.pop_back();
    return s;
}

std::string strip_digits(std::string s) {
    while (!s.empty() && std::isdigit(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

// Liest eine Tabelle von Einträgen zu `stride` Wörtern ab Adresse `table` (erstes Wort Zeiger auf einen Namen, bei
// stride 6 das zweite Wort die Ereignisnummer); Ende mit Namenszeiger 0 oder außerhalb der Daten.
std::map<int, std::string> read_anim_table(const ScriptVm& vm, int32_t table, int stride) {
    std::map<int, std::string> out;
    if (!vm.is_data_address(table)) return out;
    for (int i = 0; i < 256; ++i) {
        const int32_t name = vm.read_word(table, i * stride);
        if (name == 0 || !vm.is_data_address(name)) break;
        const int event = stride == 6 ? vm.read_word(table, i * stride + 1) : i;
        const std::string s = lower_ascii(vm.read_string(name));
        if (!s.empty() && !out.count(event)) out[event] = s;
    }
    return out;
}

}  // namespace

CharacterLibrary::CharacterLibrary(const GameData& data) : data_(data) {
    const std::string base = lower_ascii(data.path("chars/"));
    for (const std::string& full : data.find("chr")) {
        std::string p = lower_ascii(full);
        for (char& c : p)
            if (c == '\\') c = '/';
        std::string b = base;
        for (char& c : b)
            if (c == '\\') c = '/';
        if (p.compare(0, b.size(), b) == 0) chr_files_.insert("chars/" + p.substr(b.size()));
    }
}

CharacterLibrary::~CharacterLibrary() = default;

std::string CharacterLibrary::folder_for(const std::string& character_id) const {
    const std::string s = strip_tail(lower_ascii(character_id));
    std::vector<std::string> cand;
    if (!s.empty() && std::string("hnfbi").find(s[0]) != std::string::npos) {
        cand.push_back(s.substr(1));
        cand.push_back(strip_digits(s.substr(1)));
    }
    cand.push_back(s);
    cand.push_back(strip_digits(s));
    for (const std::string& c : cand) {
        if (c.empty()) continue;
        std::string chr = "chars/";
        chr += c;
        chr += "/";
        chr += c;
        chr += ".chr";
        if (chr_files_.count(chr)) return c;
    }
    return std::string();
}

const std::map<int, std::string>& CharacterLibrary::general_table() {
    if (general_loaded_) return general_;
    general_loaded_ = true;
    const std::string path = data_.path("chars/anims/gen_anim.sct");
    if (!file_exists(path)) return general_;
    try {
        std::vector<uint8_t> bytes = read_file(path);
        ScriptFile file = parse_script({bytes.data(), bytes.size()});
        NullApi api;
        GameVars vars;
        ScriptVm vm(api, vars);
        vm.load(file, "chars/anims", "chars");
        vm.enter();
        const uint32_t b = find_global("general_movement_anims_table_p");
        general_ = read_anim_table(vm, vars.global(b), 5);
    } catch (const std::exception& e) {
        log_line("gen_anim.sct: %s", e.what());
    }
    return general_;
}

const AnimInfo* CharacterLibrary::anim(const std::string& folder, const std::string& name) {
    const std::string n = lower_ascii(name);
    std::vector<std::string> paths;
    if (!folder.empty()) {
        paths.push_back("chars/" + folder + "/" + n + ".anm");
        paths.push_back("chars/" + folder + "/" + n + ".an2");
    }
    paths.push_back("chars/anims/" + n + ".anm");
    for (const std::string& p : paths) {
        auto it = anims_.find(p);
        if (it == anims_.end()) {
            std::unique_ptr<AnimInfo> info;
            const std::string full = data_.path(p);
            if (file_exists(full)) {
                try {
                    std::vector<uint8_t> bytes = read_file(full);
                    Animation a = parse_animation({bytes.data(), bytes.size()});
                    info.reset(new AnimInfo);
                    info->path = p;
                    info->frames = a.last_frame + 1;
                    info->loop = a.loop != 0;
                    for (const AnimVecTrack& t : a.positions) {
                        if (t.node != 0 || t.keys.size() < 2) continue;
                        const AnimVecKey& k0 = t.keys.front();
                        const AnimVecKey& k1 = t.keys.back();
                        if (k1.frame <= k0.frame) continue;
                        for (const AnimVecKey& k : t.keys)
                            info->root.push_back({int(k.frame), k.v[0] - k0.v[0], k.v[2] - k0.v[2]});
                        const float dx = k1.v[0] - k0.v[0], dz = k1.v[2] - k0.v[2];
                        info->root_motion = std::sqrt(dx * dx + dz * dz) / float(k1.frame - k0.frame);
                    }
                } catch (const std::exception& e) {
                    log_line("Animation %s: %s", p.c_str(), e.what());
                    info.reset();
                }
            }
            it = anims_.emplace(p, std::move(info)).first;
        }
        if (it->second) return it->second.get();
    }
    return nullptr;
}

AnimationSet CharacterLibrary::resolve(const std::string& id) {
    AnimationSet s;
    s.id = id;
    s.folder = folder_for(id);
    if (!s.folder.empty()) s.model = "chars/" + s.folder + "/" + s.folder + ".chr";

    // Figurenskript: Werte (Skript 0) und eigene Bewegungstabelle (Skript 1).
    const std::string sct = "chars/" + s.folder + "/" + s.folder + ".sct";
    if (!s.folder.empty() && file_exists(data_.path(sct))) {
        try {
            std::vector<uint8_t> bytes = read_file(data_.path(sct));
            ScriptFile file = parse_script({bytes.data(), bytes.size()});
            NullApi api;
            GameVars vars;
            ScriptVm vm(api, vars);
            const int32_t object = 1;
            vars.set_global(GameVars::kScriptObject, object);
            vm.load(file, "chars/" + s.folder, "chars");
            vm.enter();
            vm.tick();
            s.hp = vars.object_field(object, GameVars::kCharacterStats, 28);
            s.mp = vars.object_field(object, GameVars::kCharacterStats, 32);
            const int32_t holder = vars.global(find_global("override_movement_anims_table"));
            if (vm.is_data_address(holder)) s.overrides = read_anim_table(vm, vm.read_word(holder, 0), 6);
        } catch (const std::exception& e) {
            log_line("Figurenskript %s: %s", sct.c_str(), e.what());
        }
    }

    const std::map<int, std::string>& gen = general_table();
    auto pick = [&](int event, const char* fallback, std::string& path, uint32_t& frames, float* speed) {
        std::string name;
        auto o = s.overrides.find(event);
        if (o != s.overrides.end())
            name = o->second;
        else {
            auto g = gen.find(event);
            name = g != gen.end() ? g->second : fallback;
        }
        const AnimInfo* a = anim(s.folder, name);
        if (!a && name != fallback) a = anim(s.folder, fallback);
        if (!a) return;
        path = a->path;
        frames = a->frames;
        if (event == 0) s.stand_loop = a->loop || a->frames <= 1;
        if (speed && a->root_motion > 0.5f) *speed = a->root_motion;
    };
    pick(0, "ustand", s.stand, s.stand_frames, nullptr);
    pick(2, "walk", s.walk, s.walk_frames, &s.walk_speed);
    pick(8, "run", s.run, s.run_frames, &s.run_speed);
    if (s.run_speed < s.walk_speed) s.run_speed = 2 * s.walk_speed;

    // Spieldaten (engine/gamedata): Modell, Bewegungsplätze 0/2/8 (mit Überschreibungen und der Dateisuche im
    // Figurenordner), Werte, Figurnummer aus charstat.sct. Die Heuristik oben bleibt Rückfall.
    if (const GameDatabase* db = database()) {
        if (const CharacterInfo* c = s.folder.empty() ? nullptr : db->character(s.folder)) {
            s.provisional = false;
            s.info = c;
            if (!c->model.empty()) s.model = c->model;
            if (c->has_stats) {
                s.hp = c->stats.hp;
                s.mp = c->stats.magic;
            }
            if (c->handle > 0) s.char_handle = c->handle;
            auto take = [&](int slot, std::string& path, uint32_t& frames) {
                if (slot >= int(c->anims.move.size())) return;
                const AnimEntry& e = c->anims.move[size_t(slot)];
                if (e.file.empty()) return;
                const AnimInfo* a = anim_file(e.file);
                if (!a) return;
                path = a->path;
                frames = a->frames;
            };
            take(0, s.stand, s.stand_frames);
            if (!c->anims.move.empty() && !c->anims.move[0].file.empty())
                if (const AnimInfo* st = anim_file(c->anims.move[0].file)) s.stand_loop = st->loop || st->frames <= 1;
            take(2, s.walk, s.walk_frames);
            take(8, s.run, s.run_frames);
            // Fortbewegung je Bild aus dem Weg eines Zyklus (walk.anm 228 in 30 Bildern, belegt in gamedata).
            if (c->walk_frames > 1 && c->walk_distance > 1) s.walk_speed = c->walk_distance / float(c->walk_frames);
            if (c->run_frames > 1 && c->run_distance > 1) s.run_speed = c->run_distance / float(c->run_frames);
            if (s.run_speed < s.walk_speed) s.run_speed = 2 * s.walk_speed;
        }
    }
    // Nur Truhen (Vorsilbe b) halten die Stehanimation auf Bild 0. Lerche, Hirsch, Lloyd und Baumgeist haben auch
    // eine Stehanimation ohne Schleifenkennzeichen, ihr Verhalten im Original ist offen: sie laufen wie bisher.
    if (s.id.empty() || (s.id[0] != 'b' && s.id[0] != 'B')) s.stand_loop = true;
    return s;
}

const GameDatabase* CharacterLibrary::database() {
    if (db_tried_) return db_;
    db_tried_ = true;
    // Ein Laden je Spielverzeichnis und Prozess: die Datenbank ist unveränderlich, Sessions teilen sie.
    static std::map<std::string, std::unique_ptr<GameDatabase>> cache;
    auto it = cache.find(data_.root());
    if (it == cache.end()) {
        std::unique_ptr<GameDatabase> db;
        try {
            db.reset(new GameDatabase(load_game_database(data_)));
        } catch (const std::exception& e) {
            log_line("Spieldaten (engine/gamedata): %s, Rückfall auf die Heuristik", e.what());
        }
        it = cache.emplace(data_.root(), std::move(db)).first;
    }
    db_ = it->second.get();
    return db_;
}

const AnimInfo* CharacterLibrary::anim_file(const std::string& rel) {
    const std::string p = lower_ascii(rel);
    auto it = anims_.find(p);
    if (it != anims_.end()) return it->second.get();
    // Name ohne Ordner und Endung, gesucht im Ordner der Datei (gleiches Ergebnis wie anim()).
    const size_t slash = p.find_last_of('/');
    const size_t dot = p.find_last_of('.');
    const std::string name = p.substr(slash + 1, dot == std::string::npos ? std::string::npos : dot - slash - 1);
    const std::string dir = p.substr(0, slash);
    const std::string folder = dir.compare(0, 6, "chars/") == 0 ? dir.substr(6) : std::string();
    return anim(folder == "anims" ? std::string() : folder, name);
}

const AnimationSet& CharacterLibrary::get(const std::string& character_id) {
    const std::string key = lower_ascii(character_id);
    auto it = sets_.find(key);
    if (it != sets_.end()) return *it->second;
    std::unique_ptr<AnimationSet> s(new AnimationSet(resolve(character_id)));
    const AnimationSet& ref = *s;
    sets_[key] = std::move(s);
    return ref;
}

AnimationSet resolve_animations(const GameData& data, const std::string& character_id) {
    CharacterLibrary lib(data);
    return lib.get(character_id);
}

}  // namespace silver::game

// Laden der Spieldaten aus den Datenskripten. Aufbau der Tabellen und Belege: docs/module-spieldaten.md.
#include "gamedata/game_database.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <exception>
#include <map>
#include <memory>
#include <set>

#include "assets/animation.h"
#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "core/file.h"
#include "gamedata/data_script.h"
#include "gamedata/script_refs.h"
#include "script/game_vars.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Alle Dateien einer Endung als Pfad unter silver/, klein, mit Schrägstrich.
std::vector<std::string> rel_files(const GameData& data, const char* ext) {
    std::vector<std::string> out;
    const std::string base = lower(data.path("")) + "/";
    for (const std::string& p : data.find(ext)) {
        std::string l = lower(p);
        for (char& c : l)
            if (c == '\\') c = '/';
        std::string b = base;
        for (char& c : b)
            if (c == '\\') c = '/';
        if (l.compare(0, b.size(), b) == 0) out.push_back(l.substr(b.size()));
    }
    return out;
}

std::string folder_of(const std::string& rel) {  // chars/<x>/datei -> x, sonst leer
    if (rel.compare(0, 6, "chars/") != 0) return std::string();
    size_t slash = rel.find('/', 6);
    if (slash == std::string::npos) return std::string();
    return rel.substr(6, slash - 6);
}

std::string stem_of(const std::string& rel) {
    size_t slash = rel.find_last_of('/');
    std::string f = slash == std::string::npos ? rel : rel.substr(slash + 1);
    size_t dot = f.find_last_of('.');
    return dot == std::string::npos ? f : f.substr(0, dot);
}

// Dateiindex für die Auflösung von Animationsnamen ohne Dateisystemzugriffe.
struct AnimIndex {
    std::set<std::string> files;  // klein, unter silver/

    std::string resolve(const std::string& folder, const std::string& name) const {
        const std::string n = lower(name);
        if (n.empty()) return std::string();
        if (!folder.empty()) {
            for (const char* ext : {".anm", ".an2"}) {
                std::string c = "chars/";
                c.append(folder).append("/").append(n).append(ext);
                if (files.count(c)) return c;
            }
        }
        std::string c = "chars/anims/" + n + ".anm";
        return files.count(c) ? c : std::string();
    }
};

// ---- Animationstabellen (chars/anims/gen_anim.sct) ----

constexpr int kMoveSlots = 165;
constexpr int kAttackGroups = 5;
constexpr int kAttackSlots = 28;

AttackAnim read_attack(const DataScript& ds, int32_t address) {
    AttackAnim a;
    for (int i = 0; i < 10; ++i) a.raw[i] = ds.word(address, i);
    a.code = a.raw[0];
    a.name = ds.str(a.raw[1]);
    a.node = a.raw[4];
    a.hit_from = a.raw[5];
    a.hit_to = a.raw[6];
    return a;
}

void load_anim_tables(const GameData& data, GameDatabase& db) {
    DataScript ds(data, "chars/anims/gen_anim.sct");
    const int32_t move = ds.global("general_movement_anims_table_p");
    for (int slot = 0; slot < kMoveSlots; ++slot) {
        int32_t name = ds.word(move, slot * 5);
        db.move_slot_names.push_back(ds.is_address(name) ? ds.str(name) : std::string());
    }
    if (ds.word(move, kMoveSlots * 5) != 0) db.warnings.push_back("gen_anim: Bewegungstabelle endet nicht nach 165");
    const int32_t attack = ds.global("attack_anims_table_pp");
    db.attack_groups.assign(kAttackGroups, std::vector<AttackAnim>(kAttackSlots));
    for (int g = 0; g < kAttackGroups; ++g)
        for (int s = 0; s < kAttackSlots; ++s) {
            int32_t p = ds.word(attack, g * kAttackSlots + s);
            if (ds.is_address(p))
                db.attack_groups[size_t(g)][size_t(s)] = read_attack(ds, p);
            else if (p != 0)
                db.warnings.push_back("gen_anim: Angriffstabelle mit Zahl statt Zeiger");
        }
}

// Alle 165 Plätze mit den Namen aus gen_anim.sct, aufgelöst im Ordner der Figur.
void base_move_set(const AnimIndex& index, const std::string& folder, const GameDatabase& db, AnimationSet& set) {
    set.move.assign(kMoveSlots, AnimEntry());
    for (int slot = 0; slot < kMoveSlots; ++slot) {
        AnimEntry& e = set.move[size_t(slot)];
        e.table = AnimTable::Move;
        e.slot = slot;
        e.action = move_slot_action(slot);
        e.name = db.move_slot_names[size_t(slot)];
        e.file = index.resolve(folder, e.name);
        e.source = "gen_anim.sct Platz " + std::to_string(slot);
    }
}

// Überschreibungen im Figurenskript: override_movement_anims_table zeigt auf {Liste, 0, 0}, die Liste hat
// Einträge zu 6 Wörtern {Name, Platz, 0, 0|1, 0, 0} bis Name 0 (belegt an albert, beth, bear; Test).
// override_attack_anims_table zeigt direkt auf Sätze zu 10 Wörtern bis Wort 0 = 0.
void load_overrides(const DataScript& ds, const AnimIndex& index, const std::string& folder, CharacterInfo& c) {
    AnimationSet& set = c.anims;
    const std::string script = folder + ".sct";
    const int32_t mt = ds.global("override_movement_anims_table");
    if (ds.is_address(mt)) {
        int32_t list = ds.word(mt, 0);
        for (int i = 0; i < 200 && ds.is_address(list); ++i) {
            int32_t name = ds.word(list, i * 6);
            if (!ds.is_address(name)) break;
            int32_t slot = ds.word(list, i * 6 + 1);
            if (slot < 0 || slot >= kMoveSlots) {
                c.script_error += "Überschreibung mit Platz " + std::to_string(slot) + "; ";
                continue;
            }
            AnimEntry& e = set.move[size_t(slot)];
            e.name = ds.str(name);
            e.file = index.resolve(folder, e.name);
            e.source = script + " Überschreibung Platz " + std::to_string(slot) + " (Datenwort " +
                       std::to_string(DataScript::word_of(list) + uint32_t(i * 6)) + ")";
        }
    }
    const int32_t at = ds.global("override_attack_anims_table");
    if (ds.is_address(at)) {
        for (int i = 0; i < 100; ++i) {
            if (!ds.is_address(at + i * 40 + 36)) break;
            int32_t code = ds.word(at, i * 10);
            if (code == 0) break;
            AnimEntry e;
            e.table = AnimTable::Attack;
            e.attack = read_attack(ds, at + i * 40);
            e.slot = code & 0xffff;
            e.action = attack_slot_action(e.slot);
            e.name = e.attack.name;
            e.file = index.resolve(folder, e.name);
            e.source = script + " Angriff " + std::to_string(i) + " (Code " + std::to_string(code >> 16) + ":" +
                       std::to_string(code & 0xffff) + ")";
            set.attack.push_back(e);
        }
    }
}

// Ohne eigene Angriffe: alle Gruppen der allgemeinen Tabelle, aufgelöst im Ordner der Figur.
void add_general_attacks(const AnimIndex& index, const std::string& folder, const GameDatabase& db, AnimationSet& set) {
    for (size_t g = 0; g < db.attack_groups.size(); ++g)
        for (size_t s = 0; s < db.attack_groups[g].size(); ++s) {
            const AttackAnim& a = db.attack_groups[g][s];
            if (a.name.empty()) continue;
            AnimEntry e;
            e.table = AnimTable::Attack;
            e.slot = int(s);
            e.group = int(g);
            e.action = attack_slot_action(int(s));
            e.name = a.name;
            e.file = index.resolve(folder, a.name);
            e.attack = a;
            e.source = "gen_anim.sct Angriffsgruppe " + std::to_string(g) + " Platz " + std::to_string(s);
            set.attack.push_back(e);
        }
}

// ---- Figuren ----

const char* const kSkipFolders[] = {"anims", "items"};

void model_measure(const GameData& data, const std::string& rel, CharacterInfo& c) {
    std::vector<uint8_t> f = read_file(data.path(rel));
    Model m = parse_model({f.data(), f.size()});
    c.node_count = int(m.nodes.size());
    // Ruhelage: jeder Knoten liegt an der Summe der Lagen bis zur Wurzel (docs/module-figuren.md).
    std::vector<std::array<float, 3>> world(m.nodes.size());
    for (size_t i = 0; i < m.nodes.size(); ++i) {
        float p[3] = {0, 0, 0};
        size_t n = i;
        for (int guard = 0; guard < 256; ++guard) {
            for (int k = 0; k < 3; ++k) p[k] += m.nodes[n].pos[k];
            int32_t parent = m.nodes[n].parent;
            if (parent < 0 || size_t(parent) >= m.nodes.size() || size_t(parent) == n) break;
            n = size_t(parent);
        }
        world[i] = {p[0], p[1], p[2]};
    }
    std::vector<int> mesh_node(m.meshes.size(), -1);
    for (size_t g = 0; g < m.groups.size(); ++g)
        for (uint32_t id : m.groups[g].mesh_ids) {
            uint32_t idx = id - m.first_mesh_id;
            if (id >= m.first_mesh_id && idx < mesh_node.size()) mesh_node[idx] = int(g);
        }
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t k = 0; k < m.meshes.size(); ++k) {
        const std::vector<float>& v = m.meshes[k].vertices;
        float off[3] = {0, 0, 0};
        int n = mesh_node[k];
        if (n >= 0 && size_t(n) < world.size())
            for (int a = 0; a < 3; ++a) off[a] = world[size_t(n)][size_t(a)];
        for (size_t i = 0; i + 2 < v.size(); i += 3) {
            if (!std::isfinite(v[i]) || !std::isfinite(v[i + 1]) || !std::isfinite(v[i + 2])) continue;
            for (int a = 0; a < 3; ++a) {
                float x = v[i + size_t(a)] + off[a];
                lo[a] = std::min(lo[a], x);
                hi[a] = std::max(hi[a], x);
            }
        }
    }
    if (lo[0] <= hi[0]) {
        c.width = hi[0] - lo[0];
        c.height = hi[1] - lo[1];
        c.depth = hi[2] - lo[2];
        c.min_y = lo[1];
    }
}

const struct {
    uint32_t ptr, offset;
} kScanPointers[] = {{1, 24}, {2, 256}, {3, 220}, {4, 60}, {5, 252}, {6, 64}, {7, 36}, {10, 64}, {11, 32}, {12, 64}};

void load_character(const GameData& data, const AnimIndex& index, const GameDatabase& db, const std::string& folder,
                    bool has_model, bool has_script, CharacterInfo& c) {
    c.name = folder;
    if (has_model) c.model = "chars/" + folder + "/" + folder + ".chr";
    if (has_script) c.script = "chars/" + folder + "/" + folder + ".sct";
    for (const std::string& f : index.files)
        if (folder_of(f) == folder) c.anim_files.push_back(f);
    if (has_model) {
        try {
            model_measure(data, c.model, c);
        } catch (const std::exception& e) {
            c.script_error += std::string("Modell: ") + e.what() + "; ";
        }
    }
    std::unique_ptr<DataScript> ds;
    if (has_script) {
        try {
            ds.reset(new DataScript(data, c.script));
            if (ds->aborted()) c.script_error += "Skript abgebrochen; ";
            if (ds->bad_data()) c.script_error += "Datenzugriff außerhalb; ";
        } catch (const std::exception& e) {
            c.script_error += e.what();
            ds.reset();
        }
    }
    if (ds) {
        for (const auto& sp : kScanPointers)
            for (uint32_t off = 0; off < sp.offset; off += 4) {
                int32_t v = ds->field(sp.ptr, off);
                if (v != 0) c.fields.push_back({sp.ptr, off, v, game_var_label(4, sp.ptr, off)});
            }
        CharStats& s = c.stats;
        s.level = ds->field(3, 4);
        s.strength = ds->field(3, 8);
        s.dexterity = ds->field(3, 12);
        s.ranged = ds->field(3, 16);
        s.wisdom = ds->field(3, 20);
        s.constitution = ds->field(3, 24);
        s.hp = ds->field(3, 28);
        s.magic = ds->field(3, 32);
        s.armour = ds->field(3, 44);
        s.body_height = ds->field(3, 48);
        s.body_radius = ds->field(3, 52);
        c.has_stats = s.hp != 0 || s.level != 0 || s.strength != 0;
        const int32_t inv = ds->global("global_inventory_p");
        if (ds->is_address(inv))
            for (int32_t w : ds->words_until(inv, -1, 256)) c.inventory.push_back(w);
        const int32_t sel = ds->global("global_selected_weapon");
        c.selected_weapon = sel == DataScript::kUnset ? -1 : sel;
    }
    base_move_set(index, folder, db, c.anims);
    if (ds) load_overrides(*ds, index, folder, c);
    if (c.anims.attack.empty()) add_general_attacks(index, folder, db, c.anims);
}

}  // namespace

const CharacterInfo* GameDatabase::character(const std::string& name) const {
    const std::string n = lower(name);
    for (const CharacterInfo& c : characters)
        if (c.name == n) return &c;
    return nullptr;
}

const ItemInfo* GameDatabase::item(int id) const {
    return id >= 0 && size_t(id) < items.size() ? &items[size_t(id)] : nullptr;
}

const ItemInfo* GameDatabase::item_by_key(const std::string& key) const {
    for (const ItemInfo& i : items)
        if (!i.key.empty() && lower(i.key) == lower(key)) return &i;
    return nullptr;
}

const SpellInfo* GameDatabase::spell(int orb) const {
    for (const SpellInfo& s : spells)
        if (s.orb == orb) return &s;
    return nullptr;
}

const EnemyType* GameDatabase::enemy(int id) const {
    return id >= 0 && size_t(id) < enemies.size() ? &enemies[size_t(id)] : nullptr;
}

void load_items(const GameData& data, GameDatabase& db);
void load_enemies(const GameData& data, GameDatabase& db);
void load_script_refs(const GameData& data, GameDatabase& db);
void load_hero_table(const GameData& data, GameDatabase& db);

const GameDatabase& shared_game_database(const GameData& data) {
    struct Loaded {
        std::unique_ptr<GameDatabase> db;
        std::exception_ptr failure;
    };
    static std::map<std::string, Loaded> cache;
    const auto added = cache.emplace(data.root(), Loaded());
    Loaded& loaded = added.first->second;
    if (added.second) {
        try {
            loaded.db = std::make_unique<GameDatabase>(load_game_database(data));
        } catch (...) {
            loaded.failure = std::current_exception();
        }
    }
    if (loaded.failure) std::rethrow_exception(loaded.failure);
    return *loaded.db;
}

GameDatabase load_game_database(const GameData& data) {
    GameDatabase db;
    load_anim_tables(data, db);

    AnimIndex index;
    for (const char* ext : {"anm", "an2"})
        for (const std::string& f : rel_files(data, ext)) index.files.insert(f);
    std::set<std::string> folders, models, scripts;
    for (const std::string& f : rel_files(data, "chr")) {
        std::string d = folder_of(f);
        if (!d.empty() && stem_of(f) == d) models.insert(d), folders.insert(d);
    }
    for (const std::string& f : rel_files(data, "sct")) {
        std::string d = folder_of(f);
        if (!d.empty() && stem_of(f) == d) scripts.insert(d), folders.insert(d);
    }
    for (const char* skip : kSkipFolders) folders.erase(skip);
    for (const std::string& d : folders) {
        CharacterInfo c;
        load_character(data, index, db, d, models.count(d) != 0, scripts.count(d) != 0, c);
        db.characters.push_back(std::move(c));
    }
    load_hero_table(data, db);
    load_items(data, db);
    load_enemies(data, db);
    load_script_refs(data, db);

    // Gesten aus den Raumskripten: play_char_anim/load_anim mit einem Namen, zu dem es eine Datei im Ordner einer
    // Figur gibt (belegt durch die Lage der Datei; welche Figur das Skript meint, ist so nur vermutet).
    for (CharacterInfo& c : db.characters)
        for (const auto& a : db.refs.anims) {
            std::string file;
            for (const char* ext : {".anm", ".an2"})
                if (file.empty() && index.files.count("chars/" + c.name + "/" + a.first + ext))
                    file = "chars/" + c.name + "/" + a.first + ext;
            if (file.empty()) continue;
            bool known = false;
            for (const AnimEntry& e : c.anims.move) known = known || lower(e.name) == a.first;
            if (known) continue;
            AnimEntry e;
            e.table = AnimTable::Script;
            e.action = AnimAction::Gesture;
            e.name = a.first;
            e.file = file;
            e.source = "Raumskripte (play_char_anim/load_anim, " + std::to_string(a.second) + " Aufrufe)";
            c.anims.script.push_back(e);
        }

    // Weg je Zyklus aus den Animationen der Plätze 2 und 8 (Knoten 0, Lagespur, z erster bis letzter Schlüssel).
    std::map<std::string, std::pair<float, int>> cache;
    auto measure = [&](const std::string& file) -> std::pair<float, int> {
        if (file.empty()) return {0.0f, 0};
        auto it = cache.find(file);
        if (it != cache.end()) return it->second;
        std::pair<float, int> r(0.0f, 0);
        try {
            std::vector<uint8_t> f = read_file(data.path(file));
            Animation an = parse_animation({f.data(), f.size()});
            // Ein Zyklus reicht von Bild 0 bis zur letzten Bildnummer, die wieder der Lage von Bild 0 entspricht
            // (walk.anm: Schlüssel bei 0 und 30, Weg 228; vermutet: Bild 30 ist Bild 0 des nächsten Zyklus).
            r.second = int(an.last_frame);
            for (const AnimVecTrack& t : an.positions)
                if (t.node == 0 && t.keys.size() >= 2) r.first = t.keys.back().v[2] - t.keys.front().v[2];
        } catch (const std::exception&) {  // NOLINT(bugprone-empty-catch): fehlt die Animation, bleiben Weg und Zahl 0
        }
        cache[file] = r;
        return r;
    };
    for (CharacterInfo& c : db.characters) {
        if (c.anims.move.size() <= 8) continue;
        std::pair<float, int> w = measure(c.anims.move[2].file), r = measure(c.anims.move[8].file);
        c.walk_distance = w.first;
        c.walk_frames = w.second;
        c.run_distance = r.first;
        c.run_frames = r.second;
    }
    return db;
}

}  // namespace silver

// Gegenstände, Zauber, Gegner, Heldentabelle und Verweise aus den Raumskripten. Belege: docs/module-spieldaten.md.
#include <algorithm>
#include <cctype>
#include <exception>
#include <map>
#include <set>

#include "assets/dialog.h"
#include "assets/game_data.h"
#include "core/file.h"
#include "gamedata/data_script.h"
#include "gamedata/game_database.h"
#include "gamedata/script_refs.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Texte aus levels/global/global/global.eng: Antwortname -> Text (wie engine/ui/ui_assets, dort belegt).
std::map<std::string, std::string> global_texts(const GameData& data) {
    std::map<std::string, std::string> out;
    std::vector<uint8_t> f = read_file(data.path("levels/global/global/global.eng"));
    Dialog d = parse_dialog({f.data(), f.size()});
    for (const DialogReply& r : d.replies)
        if (!out.count(r.name)) out[r.name] = r.text;
    return out;
}

ItemKind kind_of(int type) {
    switch (type) {
        case 1:
            return ItemKind::HandWeapon;
        case 2:
            return ItemKind::Launcher;
        case 3:
            return ItemKind::Shield;
        case 4:
            return ItemKind::Potion;
        case 5:
            return ItemKind::Vial;
        case 6:
            return ItemKind::MagicOrb;
        case 7:
            return ItemKind::MagicWeapon;
        case 8:
            return ItemKind::Food;
        case 9:
            return ItemKind::Summon;
        case 10:
            return ItemKind::Special;
        case 11:
            return ItemKind::Thrown;
        case 12:
            return ItemKind::Ring;
        case 13:
            return ItemKind::Key;
        case 14:
        case 15:
        case 16:
            return ItemKind::Story;
        default:
            return ItemKind::Other;
    }
}

// Symbolblätter in der Gesamtliste (Wort 13 / 2), belegt am Bild, siehe ItemIcon.
ItemIcon icon_of(int32_t v) {
    ItemIcon icon;
    if (v <= 0 || v >= 65536 || (v & 1)) return icon;
    const int n = v / 2;
    const struct {
        int first, count;
        const char* sheet;
    } kSheets[] = {{0, 56, "p_main"}, {80, 48, "p_pack"}, {180, 13, "c_items"}, {200, 17, "p_misc"}};
    for (const auto& s : kSheets)
        if (n >= s.first && n < s.first + s.count) {
            icon.sheet = s.sheet;
            icon.frame = n - s.first;
        }
    return icon;
}

// Name eines Gegnereintrags ohne Vorsilbe und Endzeichen ("fsgrunt" -> sgrunt, "hgrandad." -> grandad,
// "fgonch!" -> gonch).
std::string template_folder(const std::string& name) {
    std::string n = lower(name.size() > 1 ? name.substr(1) : name);
    while (!n.empty() && !std::isalnum(static_cast<unsigned char>(n.back())) && n.back() != '_') n.pop_back();
    return n;
}

}  // namespace

const char* item_kind_name(ItemKind k) {
    switch (k) {
        case ItemKind::MagicOrb:
            return "Kugel";
        case ItemKind::Launcher:
            return "Fernwaffe";
        case ItemKind::Thrown:
            return "Wurfwaffe";
        case ItemKind::HandWeapon:
            return "Handwaffe";
        case ItemKind::Shield:
            return "Schild";
        case ItemKind::Special:
            return "Spezialangriff";
        case ItemKind::Potion:
            return "Trank";
        case ItemKind::Vial:
            return "Phiole";
        case ItemKind::Food:
            return "Nahrung";
        case ItemKind::Key:
            return "Schlüssel";
        case ItemKind::MagicWeapon:
            return "magische Waffe";
        case ItemKind::Ring:
            return "Ring/Amulett";
        case ItemKind::Summon:
            return "Beschwörung";
        case ItemKind::Story:
            return "Story";
        case ItemKind::Other:
            return "anderes";
    }
    return "?";
}

namespace {

// Geschossmodelle (extra.sct, extra_templates: je 3 Wörter {Name, Zahl, 0} bis Name 0, belegt: 12 Einträge).
void load_extra_templates(const GameData& data, std::vector<std::string>& out) {
    DataScript ex(data, "chars/extra.sct");
    int32_t t = ex.global("extra_templates");
    for (int i = 0; i < 64 && ex.is_address(t + i * 12); ++i) {
        int32_t name = ex.word(t, i * 3);
        if (!ex.is_address(name)) break;
        out.push_back(ex.str(name));
    }
}

// Schadenstabelle (damage.sct, damage_table_pp: Zeiger auf Sätze zu 12 Wörtern bis 0, belegt: 69 Sätze).
void load_damage_table(const GameData& data, std::vector<std::vector<int32_t>>& out) {
    DataScript dm(data, "chars/damage.sct");
    int32_t t = dm.global("damage_table_pp");
    for (int i = 0; i < 256 && dm.is_address(t + i * 4); ++i) {
        int32_t p = dm.word(t, i);
        if (!dm.is_address(p)) break;
        std::vector<int32_t> rec;
        rec.reserve(12);
        for (int k = 0; k < 12; ++k) rec.push_back(dm.word(p, k));
        out.push_back(rec);
    }
}

// chars/items/<name>.chr, sonst chars/<name>/<name>.chr; "" ohne beide.
std::string item_model(const GameData& data, const std::string& model_name) {
    const std::string n = lower(model_name);
    std::string c1 = "chars/items/";
    c1 += n;
    c1 += ".chr";
    std::string c2 = "chars/";
    c2 += n;
    c2 += "/";
    c2 += n;
    c2 += ".chr";
    for (const std::string& c : {c1, c2})
        if (file_exists(data.path(c))) return c;
    return std::string();
}

ItemInfo read_item(const DataScript& ds, int32_t table, int id, const std::map<std::string, std::string>& texts,
                   const std::vector<std::string>& extra_templates) {
    ItemInfo it;
    it.id = id;
    for (int k = 0; k < 24; ++k) it.raw[k] = ds.word(table, id * 24 + k);
    it.category = int(int16_t(uint16_t(uint32_t(it.raw[0]) >> 16)));
    it.sub_index = int(uint32_t(it.raw[0]) & 0xffff);
    it.type = it.raw[1];
    it.kind = kind_of(it.type);
    it.flags = it.raw[2];
    it.stack = it.raw[3];
    it.element = uint32_t(it.raw[4]);
    it.hands = it.raw[5];
    it.hand_node = it.raw[6];
    it.second_node = it.raw[7];
    if (ds.is_address(it.raw[8])) it.model_name = ds.str(it.raw[8]);
    if (ds.is_address(it.raw[9])) it.key = ds.str(it.raw[9]);
    if (!it.key.empty() && texts.count(it.key)) it.text = texts.at(it.key);
    if (ds.is_address(it.raw[11]))
        for (int32_t n : ds.words_until(it.raw[11], -1, 16))
            it.projectiles.push_back(n >= 0 && size_t(n) < extra_templates.size() ? extra_templates[size_t(n)]
                                                                                  : "#" + std::to_string(n));
    it.scale = it.raw[12];
    it.icon_value = it.raw[13];
    it.icon = icon_of(it.icon_value);
    it.reach = it.raw[15];
    if (ds.is_address(it.raw[18])) it.ground_anim = ds.str(it.raw[18]);
    if (ds.is_address(it.raw[20])) {
        if (it.kind == ItemKind::HandWeapon || it.kind == ItemKind::MagicWeapon) {
            for (int k = 0; k < 4; ++k) it.damage[k] = ds.word(it.raw[20], k);
            it.has_damage = true;
        }
    } else {
        it.value_a = it.raw[20];
    }
    it.value_b = it.raw[21];
    if (ds.is_address(it.raw[16])) {
        const double fill = word_as_float(ds.word(it.raw[16], 0));
        if (fill > 0) it.charge_per_tick = 1 / (6 * fill);
        it.drain_per_tick = double(word_as_float(ds.word(it.raw[16], 1))) / 100;
        it.charge_flags = ds.word(it.raw[16], 2);
    }
    if (it.kind == ItemKind::Potion || it.kind == ItemKind::Vial) it.potion_index = it.raw[23];
    return it;
}

// Zauber: die acht Kugeln sind die ersten acht Einträge (Art 6, belegt). Kugelbilder und Töne nach Dateinamen.
struct OrbFiles {
    const char* sprite;
    const char* sound_prefixes[4];
};
const OrbFiles kOrbs[] = {
    {"fireorb", {"fire", "firarea", "firebal", nullptr}}, {"iceorb", {"ice", "ib", "ic", "freeze"}},
    {"lifeorb", {"life", "reslife", nullptr, nullptr}},   {"lningorb", {"lstr", "lbeam", "lcast", "thun"}},
    {"earthorb", {"earth", nullptr, nullptr, nullptr}},   {"acidorb", {"acid", nullptr, nullptr, nullptr}},
    {"timeorb", {"time", "slow", "fast", nullptr}},       {"lightorb", {"light", "lite", "lht", nullptr}},
};

// Namen der Töne direkt in sound/, klein und ohne ".wav".
std::vector<std::string> sound_names(const GameData& data) {
    std::vector<std::string> sounds;
    const std::string base = lower(data.path("sound"));
    for (const std::string& p : data.find("wav")) {
        std::string l = lower(p);
        if (l.compare(0, base.size(), base) != 0) continue;
        size_t slash = l.find_last_of("\\/");
        std::string f = l.substr(slash + 1);
        if (l.substr(0, slash) == base) sounds.push_back(f.substr(0, f.size() - 4));
    }
    return sounds;
}

void read_spell_costs(const DataScript& ds, int32_t costs, SpellInfo& s) {
    if (!ds.is_address(costs)) return;
    for (int k = 0; k < 3; ++k) {
        s.cost_ranged[k] = ds.word(costs, k);
        s.cost_area[k] = ds.word(costs, 3 + k);
    }
    int32_t lv = ds.word(costs, 6);
    for (int k = 0; k < 3 && ds.is_address(lv); ++k) {
        int32_t p = ds.word(lv, k);
        if (ds.is_address(p))
            for (int j = 0; j < 3; ++j) s.level_params[k][j] = ds.word(p, j);
    }
}

void pick_damage_records(const std::vector<std::vector<int32_t>>& table, SpellInfo& s) {
    int nr = 0, na = 0;
    for (size_t d = 0; d < table.size() && d < 31; ++d) {
        if (uint32_t(table[d][10]) != s.element || s.element == 0) continue;
        s.damage_entries.push_back(int(d));
        if (d < 16 && nr < 3) s.record_ranged[nr++] = int(d);
        if (d >= 16 && na < 3 && table[d][2] > 0) s.record_area[na++] = int(d);
    }
    // Höhere Stufen ohne eigenen Satz behalten den letzten (Licht fern: Satz 15 auf allen drei Stufen).
    for (int k = 1; k < 3; ++k) {
        if (s.record_ranged[k] < 0) s.record_ranged[k] = s.record_ranged[k - 1];
        if (s.record_area[k] < 0) s.record_area[k] = s.record_area[k - 1];
    }
}

void add_spell_sounds(const std::vector<std::string>& sounds, const OrbFiles& orb, SpellInfo& s) {
    for (const std::string& snd : sounds)
        for (const char* prefix : orb.sound_prefixes)
            if (prefix && snd.compare(0, std::string(prefix).size(), prefix) == 0) {
                s.sounds.push_back("sound/" + snd + ".wav");
                break;
            }
}

}  // namespace

void load_items(const GameData& data, GameDatabase& db) {
    std::map<std::string, std::string> texts;
    try {
        texts = global_texts(data);
    } catch (const std::exception& e) {
        db.warnings.push_back(std::string("global.eng: ") + e.what());
    }
    load_extra_templates(data, db.extra_templates);
    load_damage_table(data, db.damage_table);
    DataScript ds(data, "chars/items/weapons.sct");
    const int32_t table = ds.global("item_table");
    for (int id = 0; id < 512 && ds.is_address(table + id * 96); ++id) {
        if (ds.word(table, id * 24) == -1) break;
        ItemInfo it = read_item(ds, table, id, texts, db.extra_templates);
        if (!it.model_name.empty()) it.model = item_model(data, it.model_name);
        db.items.push_back(it);
    }

    const std::vector<std::string> sounds = sound_names(data);
    const int32_t upgrade = ds.global("magic_upgrade_data");
    for (int k = 0; k < 3 && ds.is_address(upgrade); ++k)
        db.golem_levels[k] = {ds.word(upgrade, k * 4 + 1), ds.word(upgrade, k * 4 + 3)};
    for (int orb = 0; orb < 8 && size_t(orb) < db.items.size(); ++orb) {
        const ItemInfo& it = db.items[size_t(orb)];
        SpellInfo s;
        s.orb = orb;
        s.item = it.id;
        s.name = it.model_name;
        s.key = it.key;
        s.text = it.text;
        s.element = it.element;
        s.icon_frame = it.icon.sheet == "p_main" ? it.icon.frame : -1;
        s.orb_sprite = std::string("sprites/") + kOrbs[orb].sprite + ".spr";
        s.projectiles = it.projectiles;
        read_spell_costs(ds, it.raw[20], s);
        for (int k = 0; k < 3 && ds.is_address(upgrade); ++k)
            s.level_factor[k] = word_as_float(ds.word(upgrade, k * 4 + 2));
        pick_damage_records(db.damage_table, s);
        add_spell_sounds(sounds, kOrbs[orb], s);
        db.spells.push_back(s);
    }
}

void load_hero_table(const GameData& data, GameDatabase& db) {
    DataScript ds(data, "chars/charstat.sct");
    // valid_hero_list_p: Sätze zu 7 Wörtern {Kennung, x, y, z, Richtung im Lager, 0, -1} bis Kennung 0 (belegt: David,
    // Sekune, Vivienne, Chiaro, Jug, Cagen; David ohne Platz).
    std::vector<int32_t> hero_handles;
    const int32_t hl = ds.global("valid_hero_list_p");
    for (int i = 0; i < 64 && ds.is_address(hl + i * 28 + 24); ++i) {
        int32_t h = ds.word(hl, i * 7);
        if (h == 0) break;
        hero_handles.push_back(h);
        const CampSpot spot{h, ds.word(hl, i * 7 + 1), ds.word(hl, i * 7 + 2), ds.word(hl, i * 7 + 3),
                            ds.word(hl, i * 7 + 4)};
        if (spot.x || spot.y || spot.z) db.camp_spots.push_back(spot);
    }
    // handle_names_p: Sätze zu 7 Wörtern {Name, Bits, ?, ?, Anzeigename oder 0, zweiter Name oder 0, Zeiger} bis
    // Name 0. Kennung = (Nummer + 1) x 65536 (belegt: DAVID ist der erste Satz, die Skripte nennen David 65536).
    const int32_t t = ds.global("handle_names_p");
    for (int i = 0; i < 512 && ds.is_address(t + i * 28 + 24); ++i) {
        int32_t name = ds.word(t, i * 7);
        if (!ds.is_address(name)) break;
        const std::string n = lower(ds.str(name));
        for (CharacterInfo& c : db.characters)
            if (c.name == n && c.handle < 0) {
                c.handle = (i + 1) * 65536;
                c.handle_name = ds.str(name);
                if (ds.is_address(ds.word(t, i * 7 + 4))) c.display_name = ds.str(ds.word(t, i * 7 + 4));
                c.hero = std::find(hero_handles.begin(), hero_handles.end(), c.handle) != hero_handles.end();
            }
    }
}

namespace {

// Aufbau wie in der Exe (0x451900): KI-Art, bei einer Art ein Wert und Paare bis -1; danach die Verhaltensmodule
// [Nummer, Wert, Paare, -1] bis -1. Die Angriffslust ist der Wert von Modul 7, its key 7 the limit of the attack round.
void read_behaviour(EnemyType& e) {
    constexpr int32_t kModule = 7, kLimitKey = 7;
    const size_t n = e.ai.size();
    const auto skip_pairs = [&](size_t j) {
        while (j + 1 < n && e.ai[j] != -1) j += 2;
        return j + 1;
    };
    for (size_t j = e.ai_kind == -1 ? 1 : skip_pairs(2); j + 1 < n && e.ai[j] != -1; j = skip_pairs(j + 2)) {
        if (e.ai[j] != kModule) continue;
        e.ai_level = e.ai[j + 1];
        for (size_t p = j + 2; p + 1 < n && e.ai[p] != -1; p += 2)
            if (e.ai[p] == kLimitKey && e.ai[p + 1] != 0) e.round_limit = e.ai[p + 1];
    }
}

}  // namespace

void load_enemies(const GameData& data, GameDatabase& db) {
    DataScript ds(data, "chars/chartemp.sct");
    const int32_t t = ds.global("character_templates_pp");
    // Liste aus Paaren {Eintrag, Langname} bis Wort 0 (belegt: 216 Paare; die Langnamen wie "devious_grunt" stehen
    // in der Datei, silver-sct enemies.md gibt dieselben wieder).
    std::vector<std::pair<int32_t, int32_t>> recs;
    for (int i = 0; i < 1024 && ds.is_address(t + i * 8 + 4); ++i) {
        int32_t p = ds.word(t, i * 2);
        if (!ds.is_address(p)) break;
        recs.push_back({p, ds.word(t, i * 2 + 1)});
    }
    for (size_t i = 0; i < recs.size(); ++i) {
        EnemyType e;
        e.id = int(i);
        const int32_t rec = recs[i].first;
        int32_t name = ds.word(rec, 0);
        e.template_name = ds.is_address(name) ? ds.str(name) : std::string();
        if (!e.template_name.empty()) e.prefix = e.template_name[0];
        if (ds.is_address(recs[i].second)) e.long_name = ds.str(recs[i].second);
        // Der Eintrag endet, wo seine Namenszeichenkette beginnt (sie liegt direkt dahinter, belegt: bei allen 216
        // endet der Eintrag dort mit -1).
        const int32_t end = ds.is_address(name) && name > rec ? name : rec + 4 * 128;
        for (int32_t a = rec + 4; a < end && ds.is_address(a); a += 4) e.raw.push_back(ds.word(a));
        size_t k = 0;
        auto next = [&]() { return k < e.raw.size() ? e.raw[k++] : -1; };
        e.kind = next();
        e.spawn_fx = next();
        e.spawn_param = next();
        while (k < e.raw.size() && e.raw[k] != -1 && k + 2 < e.raw.size()) {
            EnemyItem it;
            it.item = next();
            it.equipped = next();
            it.flags = next();
            // Kugeln (Nummer 0 bis 7) tragen ein viertes Wort (Feuer- und Schneegeist: "0 1 0 1", "1 1 0 1",
            // vermutet Stufe); sonst stünde der Rest um ein Wort verschoben.
            if (it.item >= 0 && it.item < 8) it.level = next();
            e.items.push_back(it);
        }
        if (k < e.raw.size()) ++k;  // -1 hinter den Gegenständen
        e.ai.assign(e.raw.begin() + std::ptrdiff_t(k), e.raw.end());
        if (!e.ai.empty()) e.ai_kind = e.ai[0];
        read_behaviour(e);
        const std::string folder = template_folder(e.template_name);
        for (size_t c = 0; c < db.characters.size(); ++c)
            if (db.characters[c].name == folder) {
                e.folder = folder;
                e.character = int(c);
            }
        db.enemies.push_back(e);
    }
}

void load_script_refs(const GameData& data, GameDatabase& db) {
    ScriptRefs& r = db.refs;
    for (const std::string& path : data.find("sct")) {
        std::string l = lower(path);
        for (char& c : l)
            if (c == '\\') c = '/';
        const size_t lv = l.find("/levels/");
        if (lv == std::string::npos) continue;
        std::vector<uint8_t> f = read_file(path);
        ScriptFile sf;
        try {
            sf = parse_script({f.data(), f.size()});
        } catch (const std::exception& e) {
            db.warnings.push_back(l + ": " + e.what());
            continue;
        }
        ++r.files;
        const std::string room = l.substr(lv + 8, l.find_last_of('/') - lv - 8);
        visit_script_calls(sf, [&](const ScriptCallRef& c) {
            auto arg = [&](size_t i) -> const ScriptArg* { return i < c.args.size() ? &c.args[i] : nullptr; };
            int item_arg = -1;
            switch (c.function) {
                case 6:
                case 154:
                case 174:
                case 176:
                    item_arg = 1;
                    break;  // add_item_to_char, put_item_in_position,
                            // get_char_item_if_equiped/_exists
                case 48:
                case 184:
                    item_arg = 0;
                    break;  // create_item, load_item
                default:
                    break;
            }
            if (item_arg >= 0) {
                ++r.item_calls;
                const ScriptArg* a = arg(size_t(item_arg));
                if (a && a->kind == ScriptArg::Int)
                    ++r.items[a->value];
                else
                    ++r.item_calls_dynamic;
            }
            if (c.function == 150 || c.function == 151) {
                const ScriptArg* a = arg(0);
                if (a && a->kind == ScriptArg::Int) ++r.enemies[a->value];
            }
            if (c.function == 147 || c.function == 188) {  // create_char(pos, "name", ...), load_char("name")
                const ScriptArg* a = arg(c.function == 147 ? 1 : 0);
                if (a && a->kind == ScriptArg::String) ++r.chars[lower(a->text)];
            }
            if (c.function == 300 || c.function == 183) {  // play_char_anim(char, "name", x), load_anim("name")
                const ScriptArg* a = arg(c.function == 300 ? 1 : 0);
                if (a && a->kind == ScriptArg::String) ++r.anims[lower(a->text)];
            }
            if (c.function == 266) {  // set_char_lvl(char, n)
                const ScriptArg* a = arg(1);
                if (a && a->kind == ScriptArg::Int) ++r.levels[a->value];
                if (std::find(r.level_rooms.begin(), r.level_rooms.end(), room) == r.level_rooms.end())
                    r.level_rooms.push_back(room);
            }
        });
    }
    for (EnemyType& e : db.enemies) {
        auto it = r.enemies.find(e.id);
        e.created = it == r.enemies.end() ? 0 : it->second;
    }
}

}  // namespace silver

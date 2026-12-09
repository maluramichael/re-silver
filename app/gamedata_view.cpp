#include "gamedata_view.h"

#include "platform/args.h"
#include "platform/clock.h"
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "gamedata/game_database.h"
#include "gamedata/rules.h"
#include "gfx/surface.h"
#include "model_view.h"
#include "platform/window.h"
#include "ui/ui_assets.h"

namespace silver {
namespace {

struct Options {
    std::string data;
    std::string what = "all";
    double anim_seconds = 2.0;
    bool sheet = false;  // -gamedata-sheet: Animationen einer Figur als Kachelbild
    int sheet_page = 0;  // -gamedata-page n: Seite des Kachelbilds (je 20 Animationen)
    int scale = 1;
    double quit_after = 0;
    std::string shot;
    double shot_at = 1;
};

Options parse() {
    Options o;
    for (int i = 1; i < process_argc(); ++i) {
        std::string a = process_argv()[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= process_argc()) throw std::runtime_error("Wert fehlt nach " + a);
            return process_argv()[++i];
        };
        if (a == "-data")
            o.data = next();
        else if (a == "-gamedata") {
            if (i + 1 < process_argc() && process_argv()[i + 1][0] != '-') o.what = next();
        } else if (a == "-gamedata-anim-s")
            o.anim_seconds = std::atof(next().c_str());
        else if (a == "-gamedata-sheet")
            o.sheet = true;
        else if (a == "-gamedata-page")
            o.sheet_page = std::max(0, std::atoi(next().c_str()));
        else if (a == "-scale")
            o.scale = std::max(1, std::atoi(next().c_str()));
        else if (a == "-quit")
            o.quit_after = std::atof(next().c_str());
        else if (a == "-shot")
            o.shot = next();
        else if (a == "-shot-at")
            o.shot_at = std::atof(next().c_str());
        else if (a == "-background")
            continue;  // wirkt über SILVER_BACKGROUND (app/main.cpp)
        else
            throw std::runtime_error("unbekannte Option " + a);
    }
    if (o.data.empty()) o.data = exe_directory();
    if (o.anim_seconds < 0.1) o.anim_seconds = 0.1;
    return o;
}

// ENG-Texte sind Windows-1252 (docs/module-oberflaeche.md), das Log ist UTF-8.
std::string cp1252_to_utf8(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (c < 0x80) {
            out += char(c);
        } else {
            out += char(0xc0 | (c >> 6));
            out += char(0x80 | (c & 0x3f));
        }
    }
    return out;
}

// Für die Schriften des Spiels (Windows-1252): UTF-8 aus dem Quelltext, nur U+0080 bis U+00FF.
std::string utf8_to_cp1252(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if ((c & 0xe0) == 0xc0 && i + 1 < s.size()) {
            out += char(((c & 0x1f) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3f));
            ++i;
        } else {
            out += char(c);
        }
    }
    return out;
}

std::string join_ints(const int32_t* v, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) s += (i ? " " : "") + std::to_string(v[i]);
    return s;
}

std::string join_ints(const std::vector<int32_t>& v) {
    return join_ints(v.data(), v.size());
}

const char* table_name(AnimTable t) {
    return t == AnimTable::Move ? "Bew." : t == AnimTable::Attack ? "Angr." : "Skript";
}

void log_character(const CharacterInfo& c, bool details) {
    log_line("Figur %s: Modell %s, Skript %s%s%s", c.name.c_str(), c.model.empty() ? "-" : c.model.c_str(),
             c.script.empty() ? "-" : c.script.c_str(),
             c.script_error.empty() ? "" : ", Fehler: ", c.script_error.c_str());
    if (!c.model.empty())
        log_line(
            "  Maße: %d Knoten, Höhe %.0f, Breite %.0f, Tiefe %.0f (Fuß bei y %.0f); gehen %.0f in %d Bildern, "
            "laufen %.0f in %d Bildern",
            c.node_count, c.height, c.width, c.depth, c.min_y, c.walk_distance, c.walk_frames, c.run_distance,
            c.run_frames);
    if (c.handle >= 0)
        log_line("  charstat: %s, Kennung %d, Anzeigename %s, Held %s", c.handle_name.c_str(), c.handle,
                 c.display_name.empty() ? "-" : c.display_name.c_str(), c.hero ? "ja" : "nein");
    if (c.has_stats) {
        const CharStats& s = c.stats;
        log_line(
            "  Werte: LEVEL %d STRENGTH %d DEXTERITY %d RANGED %d WISDOM %d CONSTITUTION %d HP %d MAGIC %d "
            "ARMOUR_CLASS %d (+48: %d, +52: %d)",
            s.level, s.strength, s.dexterity, s.ranged, s.wisdom, s.constitution, s.hp, s.magic, s.armour,
            s.body_height, s.body_radius);
    }
    if (!c.inventory.empty() || c.selected_weapon != -1) {
        std::string inv;
        for (int i : c.inventory) inv += std::to_string(i) + " ";
        log_line("  Inventar: %sgewählte Waffe %d", inv.c_str(), c.selected_weapon);
    }
    if (!details) return;
    for (const ObjectField& f : c.fields) log_line("  Feld %s = %d", f.label.c_str(), f.value);
    auto entry = [&](const AnimEntry& e) {
        std::string extra;
        if (e.table == AnimTable::Attack)
            extra = " [" + join_ints(e.attack.raw, 1) + " " + join_ints(e.attack.raw + 2, 8) + "]";
        log_line("  %-6s %3d %-18s %-12s %-34s %s%s", table_name(e.table), e.slot, anim_action_name(e.action),
                 e.name.c_str(), e.file.empty() ? "(keine Datei)" : e.file.c_str(), e.source.c_str(), extra.c_str());
    };
    for (const AnimEntry& e : c.anims.move)
        if (!e.name.empty() && (e.action != AnimAction::None || e.source.find("gen_anim") == std::string::npos))
            entry(e);
    for (const AnimEntry& e : c.anims.attack) entry(e);
    for (const AnimEntry& e : c.anims.script) entry(e);
}

void log_items(const GameDatabase& db) {
    for (const ItemInfo& it : db.items) {
        log_line("Gegenstand %3d %-14s %-9s %-9s \"%s\" Modell %s Symbol %s %d (Wert %d) Kat %d.%d Art %d", it.id,
                 item_kind_name(it.kind), it.model_name.c_str(), it.key.c_str(), cp1252_to_utf8(it.text).c_str(),
                 it.model.empty() ? "-" : it.model.c_str(), it.icon.sheet.empty() ? "-" : it.icon.sheet.c_str(),
                 it.icon.frame, it.icon_value, it.category, it.sub_index, it.type);
        std::string proj;
        for (const std::string& p : it.projectiles) proj += p + " ";
        log_line("    Element %u Hände %d Knoten %d/%d Reichweite %d Wert20 %d Wert21 %d Schaden %s Geschosse %s",
                 it.element, it.hands, it.hand_node, it.second_node, it.reach, it.value_a, it.value_b,
                 it.has_damage ? join_ints(it.damage, 4).c_str() : "-", proj.c_str());
    }
    for (size_t i = 0; i < db.damage_table.size(); ++i)
        log_line("damage.sct %2zu: %s", i, join_ints(db.damage_table[i]).c_str());
    std::string ex;
    for (size_t i = 0; i < db.extra_templates.size(); ++i) ex += std::to_string(i) + "=" + db.extra_templates[i] + " ";
    log_line("extra.sct: %s", ex.c_str());
}

void log_spells(const GameDatabase& db) {
    for (const SpellInfo& s : db.spells) {
        std::string proj, snd;
        for (const std::string& p : s.projectiles) proj += p + " ";
        for (const std::string& p : s.sounds) snd += p.substr(6) + " ";
        log_line(
            "Zauber %d %-9s %-9s \"%s\" Element %u, Kosten fern %d/%d/%d, Fläche %d/%d/%d, Schaden fern "
            "%d/%d/%d, Fläche %d/%d/%d, Stufenwerte %s | %s | %s, Faktor %.2f/%.2f/%.2f",
            s.orb, s.name.c_str(), s.key.c_str(), cp1252_to_utf8(s.text).c_str(), s.element, s.cost_ranged[0],
            s.cost_ranged[1], s.cost_ranged[2], s.cost_area[0], s.cost_area[1], s.cost_area[2], s.record_ranged[0],
            s.record_ranged[1], s.record_ranged[2], s.record_area[0], s.record_area[1], s.record_area[2],
            join_ints(s.level_params[0], 3).c_str(), join_ints(s.level_params[1], 3).c_str(),
            join_ints(s.level_params[2], 3).c_str(), s.level_factor[0], s.level_factor[1], s.level_factor[2]);
        log_line("    Kugel %s, Symbol p_main %d, Geschosse %s, Töne %s", s.orb_sprite.c_str(), s.icon_frame,
                 proj.c_str(), snd.c_str());
    }
}

void log_enemies(const GameDatabase& db) {
    for (const EnemyType& e : db.enemies) {
        std::string items;
        for (const EnemyItem& i : e.items)
            items += std::to_string(i.item) + (i.equipped ? "a" : "") + (i.flags & 1 ? "f" : "") + " ";
        log_line("Gegner %3d %-12s %-24s Ordner %-10s Art %d Effekt %d/%d Stufe-KI %d Räume %d Gegenstände %s| KI %s",
                 e.id, e.template_name.c_str(), e.long_name.c_str(), e.folder.empty() ? "-" : e.folder.c_str(), e.kind,
                 e.spawn_fx, e.spawn_param, e.ai_level, e.created, items.c_str(), join_ints(e.ai).c_str());
    }
}

void log_overview(const GameDatabase& db, const std::string& what) {
    log_line(
        "Spieldaten: %zu Figurenordner, %zu Gegenstände, %zu Zauber, %zu Gegnertypen, %zu Bewegungsplätze, "
        "%zu Angriffsgruppen",
        db.characters.size(), db.items.size(), db.spells.size(), db.enemies.size(), db.move_slot_names.size(),
        db.attack_groups.size());
    log_line(
        "Raumskripte: %d Dateien, %d Gegenstandsaufrufe (%d nicht fest), %zu Gegenstandsnummern, %zu "
        "Gegnernummern, %zu Figurennamen, %zu Animationsnamen",
        db.refs.files, db.refs.item_calls, db.refs.item_calls_dynamic, db.refs.items.size(), db.refs.enemies.size(),
        db.refs.chars.size(), db.refs.anims.size());
    std::string lv;
    for (const auto& l : db.refs.levels) lv += std::to_string(l.first) + "x" + std::to_string(l.second) + " ";
    std::string rooms;
    for (const std::string& r : db.refs.level_rooms) rooms += r + " ";
    log_line("set_char_lvl: Stufen %s in %s", lv.c_str(), rooms.c_str());
    for (const std::string& w : db.warnings) log_line("Warnung: %s", w.c_str());
    if (what == "all" || what == "figur") {
        for (size_t i = 0; i < db.move_slot_names.size(); ++i)
            log_line("gen_anim Platz %3zu %-12s %s", i, db.move_slot_names[i].c_str(),
                     anim_action_name(move_slot_action(int(i))));
        for (size_t g = 0; g < db.attack_groups.size(); ++g)
            for (size_t s = 0; s < db.attack_groups[g].size(); ++s) {
                const AttackAnim& a = db.attack_groups[g][s];
                if (!a.name.empty())
                    log_line("gen_anim Angriff %zu.%2zu %-10s %-18s %s", g, s, a.name.c_str(),
                             anim_action_name(attack_slot_action(int(s))), join_ints(a.raw, 10).c_str());
            }
        for (const CharacterInfo& c : db.characters) log_character(c, false);
    }
    if (what == "all" || what == "items") log_items(db);
    if (what == "all" || what == "spells") log_spells(db);
    if (what == "all" || what == "enemies") log_enemies(db);
    if (what == "all" || what == "rules")
        for (const std::string& r : describe_rules(db)) log_line("Regel: %s", r.c_str());
}

// Animationen einer Figur in der Reihenfolge der Ansicht: je Datei einmal, zuerst die mit Aktion.
std::vector<const AnimEntry*> playlist(const CharacterInfo& c) {
    std::vector<const AnimEntry*> out;
    std::set<std::string> seen;
    auto add = [&](const AnimEntry& e) {
        if (e.file.empty() || seen.count(e.file)) return;
        seen.insert(e.file);
        out.push_back(&e);
    };
    // Zuerst stehen, gehen, laufen, dann alles aus dem eigenen Ordner der Figur (Überschreibungen), dann der Rest.
    for (int slot : {0, 2, 8})
        if (size_t(slot) < c.anims.move.size()) add(c.anims.move[size_t(slot)]);
    const std::string own = "chars/" + c.name + "/";
    for (const std::vector<AnimEntry>* l : {&c.anims.move, &c.anims.attack, &c.anims.script})
        for (const AnimEntry& e : *l)
            if (e.file.compare(0, own.size(), own) == 0) add(e);
    for (const AnimEntry& e : c.anims.move)
        if (e.action != AnimAction::None) add(e);
    for (const AnimEntry& e : c.anims.attack) add(e);
    for (const AnimEntry& e : c.anims.script) add(e);
    for (const AnimEntry& e : c.anims.move) add(e);
    return out;
}

double anim_seconds_of(const GameData& data, const std::string& file) {
    try {
        std::vector<uint8_t> f = read_file(data.path(file));
        Animation a = parse_animation({f.data(), f.size()});
        return (double(a.last_frame) + 1.0) / rules::kAnimFps;
    } catch (const std::exception&) {
        return 1.0;
    }
}

void copy_into(Surface& dst, const Surface& src, int x0, int y0) {
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x) {
            int X = x0 + x, Y = y0 + y;
            if (X >= 0 && Y >= 0 && X < dst.width() && Y < dst.height())
                dst.pixels()[size_t(Y) * size_t(dst.width()) + size_t(X)] =
                    src.pixels()[size_t(y) * size_t(src.width()) + size_t(x)];
        }
}

void label(Surface& s, const ui::UiAssets& assets, int x, int y, const std::string& utf8) {
    const ui::Font& f = assets.font("systfont");
    const std::string text = utf8_to_cp1252(utf8);
    s.fill_rect(x, y, std::min(s.width() - x, f.text_width(text) + 4), f.line_height(), rgb(0, 0, 0));
    f.draw(s, assets.palette(), x + 2, y, text);
}

// Kachelbild: bis zu 20 Animationen einer Figur, je in der Mitte ihrer Laufzeit.
void draw_anim_sheet(Surface& s, const GameData& data, const ui::UiAssets& assets, const CharacterInfo& c,
                     const std::vector<const AnimEntry*>& list, size_t first) {
    s.clear(rgb(30, 30, 45));
    const int cols = 5, rows = 4, w = s.width() / cols, h = s.height() / rows;
    for (size_t i = 0; i < size_t(cols * rows) && first + i < list.size(); ++i) {
        const AnimEntry& e = *list[first + i];
        Surface tile(w - 2, h - 2);
        ModelView mv(data, c.model, e.file);
        mv.update(nullptr, anim_seconds_of(data, e.file) * 0.5);
        mv.draw(tile);
        int x = int(i % cols) * w + 1, y = int(i / cols) * h + 1;
        copy_into(s, tile, x, y);
        label(s, assets, x, y, e.name);
        label(s, assets, x, y + h - 22, anim_action_name(e.action));
    }
}

// Symboltafel: alle Gegenstände mit Symbol, Nummer und Namen.
void draw_item_sheet(Surface& s, const GameDatabase& db, const ui::UiAssets& assets) {
    s.clear(rgb(30, 30, 45));
    const int cols = 10, w = s.width() / cols, h = 58;
    const ui::Font& f = assets.font("systfont");
    int n = 0;
    for (const ItemInfo& it : db.items) {
        int x = (n % cols) * w, y = (n / cols) * h;
        ++n;
        if (!it.icon.sheet.empty())
            assets.sprites(it.icon.sheet).draw(s, assets.palette(), it.icon.frame, x + w / 2, y + 22);
        std::string name = std::to_string(it.id) + " " + (it.text.empty() ? it.model_name : it.text);
        while (name.size() > 3 && f.text_width(name) > w - 2) name.pop_back();
        f.draw(s, assets.palette(), x + 1, y + 42, name);
    }
}

}  // namespace

bool gamedata_view_requested() {
    for (int i = 1; i < process_argc(); ++i)
        if (std::string(process_argv()[i]) == "-gamedata") return true;
    return false;
}

int run_gamedata_view() {
    Options opt = parse();
    log_open(path_join(exe_directory(), "silver.log"));
    GameData data(opt.data);
    const uint32_t t0 = tick_ms();
    GameDatabase db = load_game_database(data);
    log_line("silver.exe Spieldaten (%s), Daten: %s, geladen in %lu ms", opt.what.c_str(), data.root().c_str(),
             tick_ms() - t0);
    const CharacterInfo* fig = db.character(opt.what);
    if (fig) {
        log_overview(db, "none");
        log_character(*fig, true);
    } else {
        log_overview(db, opt.what);
    }
    const bool items = opt.what == "items";
    if (!items && (!fig || fig->model.empty())) return 0;  // nur Log

    ui::UiAssets assets(data);
    const int sw = items ? 1024 : 640, sh = items ? 768 : 480;
    Surface screen(sw, sh);
    std::vector<const AnimEntry*> list;
    if (fig) {
        list = playlist(*fig);
        log_line("Ansicht %s: %zu Animationen", fig->name.c_str(), list.size());
    }
    std::unique_ptr<ModelView> view;
    size_t current = size_t(-1);
    if (items) draw_item_sheet(screen, db, assets);
    if (fig && opt.sheet) draw_anim_sheet(screen, data, assets, *fig, list, size_t(opt.sheet_page) * 20);

    Window win("Silver Spieldaten (re-silver)", sw * opt.scale, sh * opt.scale);
    const uint32_t start = tick_ms();
    bool shot_done = opt.shot.empty();
    const bool shot_each = opt.shot.find("%d") != std::string::npos;
    size_t shots_taken = 0;
    while (win.pump_messages()) {
        const double t = (tick_ms() - start) / 1000.0;
        if (fig && !opt.sheet && !list.empty()) {
            size_t i = size_t(t / opt.anim_seconds) % list.size();
            if (i != current) {
                current = i;
                view.reset(new ModelView(data, fig->model, list[i]->file));
                log_line("Animation %zu/%zu: %s %s (%s)", i + 1, list.size(), list[i]->name.c_str(),
                         list[i]->file.c_str(), anim_action_name(list[i]->action));
            }
            view->update(&win, t - double(i) * opt.anim_seconds);
            view->draw(screen);
            label(screen, assets, 4, 4, fig->name + ": " + list[i]->name + " - " + anim_action_name(list[i]->action));
            label(screen, assets, 4, 24, list[i]->file + " (" + list[i]->source + ")");
            if (shot_each && i == shots_taken && t - double(i) * opt.anim_seconds >= opt.anim_seconds * 0.5) {
                char name[512];
                std::snprintf(name, sizeof(name), opt.shot.c_str(), int(i));
                screen.save_bmp(name);
                ++shots_taken;
            }
        }
        win.present(screen);
        if (!shot_done && !shot_each && t >= opt.shot_at) {
            screen.save_bmp(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && t >= opt.quit_after) break;
        sleep_ms(15);
    }
    return 0;
}

}  // namespace silver

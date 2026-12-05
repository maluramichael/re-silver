#include "game_app.h"
#include "game_dialog.h"
#include "game_items_ui.h"
#include "game_combat.h"
#include "game_story.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "audio/audio_device.h"
#include "audio/sound_table.h"
#include "core/file.h"
#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/items_system.h"
#include "gamedata/game_database.h"
#include "game/magic.h"
#include "game/magic_input.h"
#include "game/story.h"
#include "gfx/surface.h"
#include "platform/window.h"
#include "scene/room_scene.h"
#include "script/vm.h"
#include "ui/cursor.h"
#include "ui/hud.h"
#include "ui/ui_assets.h"
#include "video/smacker.h"
#include "magic_view.h"

namespace silver {

using namespace silver::game;

namespace {

struct Options {
    std::string data;
    std::string room;  // leer: neues Spiel
    int arrive = -1;
    int32_t state = 0;  // -state n: room_state des Startraums (Entwicklerwerkzeug, docs/module-handlung.md)
    std::vector<std::string> heroes;
    std::string input;
    int scale = 1;
    double quit_after = 0;
    std::string shot;
    double shot_at = 1;
    bool mute = false;
    std::vector<std::string> items;  // GameItemsUi::apply_options: Paare (Schalter, Wert)
    // Magie (docs/module-magie.md): Kugeln der Gruppe, Stufe, Gegner zum Ausprobieren, modernes Tastenschema.
    std::vector<int> orbs;
    int orb_level = 1;
    std::vector<std::string> enemies;  // name:x,z
    bool magic_modern = false;
    std::string controls = "classic";  // -controls classic|modern (Kampf, docs/module-kampf.md)
    bool combat_bot = false;           // -combat-bot: Autopilot für Bildbelege (app/game_combat.h)
};

Options parse_options() {
    Options o;
    for (int i = 1; i < __argc; ++i) {
        std::string a = __argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= __argc) throw std::runtime_error("Wert fehlt nach " + a);
            return __argv[++i];
        };
        if (a == "-data") o.data = next();
        else if (a == "-game") {
            if (i + 1 < __argc && __argv[i + 1][0] != '-') o.room = __argv[++i];
        } else if (a == "-arrive") o.arrive = std::atoi(next().c_str());
        else if (a == "-state") o.state = std::atoi(next().c_str());
        else if (a == "-hero") o.heroes.push_back(next());
        else if (a == "-input") o.input = next();
        else if (a == "-scale") o.scale = std::atoi(next().c_str());
        else if (a == "-quit") o.quit_after = std::atof(next().c_str());
        else if (a == "-shot") o.shot = next();
        else if (a == "-shot-at") o.shot_at = std::atof(next().c_str());
        else if (a == "-mute") o.mute = true;
        else if (GameItemsUi::is_option(a)) o.items.push_back(a), o.items.push_back(next());
        else if (a == "-orbs") {
            const std::string v = next();
            if (v == "all") for (int k = 0; k < kOrbCount; ++k) o.orbs.push_back(k);
            else {
                std::stringstream ss(v);
                std::string item;
                while (std::getline(ss, item, ',')) o.orbs.push_back(std::atoi(item.c_str()));
            }
        } else if (a == "-orb-level") o.orb_level = std::atoi(next().c_str());
        else if (a == "-enemy") o.enemies.push_back(next());
        else if (a == "-magic-modern") o.magic_modern = true;
        else if (a == "-controls") o.controls = next();
        else if (a == "-combat-bot") o.combat_bot = true;
        else if (a == "-background") continue;  // wirkt über SILVER_BACKGROUND (app/main.cpp)
        else throw std::runtime_error("unbekannte Option für -game: " + a);
    }
    if (o.data.empty()) o.data = exe_directory();
    if (o.scale < 1) o.scale = 1;
    return o;
}

// ---------------------------------------------------------------------------------------------------------
// Eingabeskript (-input): Ereignisse auf Logiktakten.

struct ScriptEvent {
    int64_t tick = 0;
    std::string kind;  // press, rpress, move, key, shot, quit, orb (Magie), goto, var, map (Handlung)
    bool ctrl = false;  // ctrlclick: Strg gehalten (Zauber, docs/module-magie.md)
    int x = 0, y = 0;
    int key = 0;
    std::string file;
};

int key_code(const std::string& k) {
    if (k == "tab") return VK_TAB;
    if (k == "quote") return 0xde;
    if (k == "esc") return VK_ESCAPE;
    if (k == "space") return VK_SPACE;
    if (k.size() >= 2 && (k[0] == 'f' || k[0] == 'F') && std::isdigit(static_cast<unsigned char>(k[1])))
        return 0x6f + std::atoi(k.c_str() + 1);  // F1 = 0x70
    if (k.size() == 1) return std::toupper(static_cast<unsigned char>(k[0]));
    throw std::runtime_error("-input: unbekannte Taste " + k);
}

std::vector<ScriptEvent> parse_input_script(const std::string& text) {
    std::vector<ScriptEvent> out;
    int64_t t = 0;
    std::stringstream ss(text);
    std::string item;
    while (std::getline(ss, item, ';')) {
        if (item.empty()) continue;
        std::vector<std::string> f;
        std::stringstream is(item);
        std::string part;
        while (std::getline(is, part, ',')) f.push_back(part);
        const std::string& k = f[0];
        auto num = [&](size_t i) {
            if (i >= f.size()) throw std::runtime_error("-input: Wert fehlt in " + item);
            return std::atoi(f[i].c_str());
        };
        ScriptEvent e;
        e.tick = t;
        if (k == "wait") {
            t += int64_t(std::lround(std::atof(f.size() > 1 ? f[1].c_str() : "1") * kTicksPerSecond));
            continue;
        } else if (k == "down" || k == "rdown" || k == "drag") {
            // Kampfgesten: Taste drücken und halten, mit gehaltener Taste ziehen (docs/module-kampf.md).
            e.kind = k;
            e.x = num(1), e.y = num(2);
            out.push_back(e);
            t += 1;
        } else if (k == "up" || k == "rup") {
            e.kind = k;
            out.push_back(e);
            t += 1;
        } else if (k == "ctrl" || k == "shift") {
            e.kind = k;
            e.key = f.size() > 1 ? std::atoi(f[1].c_str()) : 1;
            out.push_back(e);
        } else if (k == "hold" || k == "release") {
            e.kind = k;
            e.key = key_code(f.size() > 1 ? f[1] : "");
            out.push_back(e);
        } else if (k == "click" || k == "rclick" || k == "move") {
            e.kind = k == "click" ? "press" : (k == "rclick" ? "rpress" : "move");
            e.x = num(1), e.y = num(2);
            out.push_back(e);
            t += 1;
        } else if (k == "ctrlclick") {
            e.kind = "press";
            e.ctrl = true;
            e.x = num(1), e.y = num(2);
            out.push_back(e);
            t += 1;
        } else if (k == "orb") {
            e.kind = "orb";
            e.x = num(1);
            e.y = f.size() > 2 ? num(2) : -1;
            out.push_back(e);
            t += 1;
        } else if (k == "dclick") {
            e.kind = "press";
            e.x = num(1), e.y = num(2);
            out.push_back(e);
            e.tick = t + 2;  // zweiter Druck 0,1 s später (Doppelklick, game/input.h)
            out.push_back(e);
            t += 3;
        } else if (k == "key") {
            e.kind = "key";
            e.key = key_code(f.size() > 1 ? f[1] : "");
            out.push_back(e);
            t += 1;
        } else if (k == "shot") {
            e.kind = "shot";
            e.file = f.size() > 1 ? f[1] : "shot.bmp";
            out.push_back(e);
        } else if (k == "quit") {
            e.kind = "quit";
            out.push_back(e);
        } else if (k == "goto") {
            // goto,gebiet/raum[,zustand]: Gruppe sofort dorthin (GameSession::debug_goto)
            e.kind = "goto";
            e.file = f.size() > 1 ? f[1] : "";
            e.x = f.size() > 2 ? num(2) : 0;
            out.push_back(e);
            t += 1;
        } else if (k == "var") {
            // var,wort,wert: Datenwort des Raumskripts setzen (GameSession::debug_set_script_var)
            e.kind = "var";
            e.x = num(1), e.y = num(2);
            out.push_back(e);
        } else if (k == "map") {
            e.kind = "map";  // Karte geben (wie show_map ohne Öffnen)
            out.push_back(e);
        } else if (k == "exit") {
            // exit,n oder exit,gebiet[/raum]: primären Helden durch Ausgang n bzw. den ersten Ausgang mit diesem Ziel
            // schicken (wie ein Klick auf das Symbol)
            e.kind = "exit";
            e.file = f.size() > 1 ? f[1] : "";
            e.x = std::isdigit(static_cast<unsigned char>(e.file.empty() ? 'x' : e.file[0])) ? num(1) : -1;
            out.push_back(e);
            t += 1;
        } else if (k == "clickzone") {
            // clickzone,art: Linksklick auf die Bildmitte der Klickfläche dieser Art (game/room.h RoomZone)
            e.kind = "clickzone";
            e.x = num(1);
            out.push_back(e);
            t += 1;
        } else if (k == "walk") {
            e.kind = "walk";  // walk,x,y,z: primären Helden zu diesem Raumpunkt laufen lassen
            e.file = item;
            out.push_back(e);
            t += 1;
        } else {
            throw std::runtime_error("-input: unbekannter Befehl " + k);
        }
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------
// Ton: AudioSink über AudioDevice und die Tontabelle aus sfxdefs.sct (docs/module-ton.md).

class DeviceAudio : public AudioSink {
public:
    DeviceAudio(AudioDevice& dev, const GameData& data) : dev_(dev), dev_data_(data) {
        try {
            table_ = load_sound_table(data);
        } catch (const std::exception& e) {
            log_line("Tontabelle: %s", e.what());
        }
    }
    void play_file(int32_t handle, const std::string& name, bool, const Vec3&) override {
        SoundParams p;
        const SoundHandle h = dev_.play(sound_file(name), p);
        if (h) handles_[handle] = h;
    }
    void play_sound(int32_t handle, int32_t set, int32_t number, bool loop, bool, const Vec3&) override {
        const SoundEntry* e = table_.entry(set, number);
        if (!e || e->variants.empty()) return;
        const SoundVariant& v = e->variants[e->random ? size_t(std::rand()) % e->variants.size() : 0];
        if (v.name.empty()) return;
        SoundParams p;
        p.loop = loop;
        // Wort 3 als Lautstärke (vermutet), 100 = voll.
        p.volume = std::max(0.1f, std::min(1.0f, float(v.volume) / 100.0f));
        const SoundHandle h = dev_.play(sound_file(v.name), p);
        if (h) handles_[handle] = h;
    }
    void stop_sound(int32_t handle) override {
        auto it = handles_.find(handle);
        if (it != handles_.end()) dev_.stop(it->second), handles_.erase(it);
    }
    void set_volume(int32_t handle, int32_t volume) override {
        auto it = handles_.find(handle);
        if (it != handles_.end()) dev_.set_volume(it->second, std::max(0, volume) / 100.0f);
    }
    void play_music(const std::string& name) override {
        if (name.empty()) dev_.stop_music();
        else dev_.play_music(name);
    }
    void play_speech(int32_t handle, const std::string& path) override {
        SoundParams p;
        p.category = SoundCategory::Speech;
        const SoundHandle h = dev_.play(path, p);
        if (h) handles_[handle] = h;
    }
    void stop_room_sounds() override {
        for (auto& kv : handles_) dev_.stop(kv.second);
        handles_.clear();
    }
    void play_named(const std::string& name, bool, const Vec3&) override {
        if (!file_exists(dev_data_.path(sound_file(name)))) return;
        SoundParams p;
        p.volume = 0.8f;
        dev_.play(sound_file(name), p);
    }

private:
    AudioDevice& dev_;
    const GameData& dev_data_;
    SoundTable table_;
    std::map<int32_t, SoundHandle> handles_;
};

// ---------------------------------------------------------------------------------------------------------
// Darstellung: eigenes Raumarchiv (der Hintergrund wird für die Raumanimationen geändert), Figuren, Animationen.

struct ModelFile {
    std::vector<uint8_t> bytes;
    Model model;
};

struct AnimPlayer {
    std::unique_ptr<MappedFile> file;
    std::unique_ptr<SmackerDecoder> dec;
    int64_t decoded = 0;  // Zahl der next_frame-Aufrufe
};

class GameRenderer {
public:
    explicit GameRenderer(const GameData& data) : data_(data), magic_(data) {
        std::vector<uint8_t> f = read_file(data.path("sprites/shadow.spr"));
        SpriteSheet sheet = parse_sprite_sheet({f.data(), f.size()});
        shadow_ = make_shadow_blob(decode_sprite(sheet, 0).image, 0);
    }

    void draw(Surface& s, const GameSession& g, GameItemsUi* items = nullptr) {
        sync(g);
        update_room_anims(g);
        std::vector<SceneActor> list;
        for (const auto& kv : g.actors()) {
            const Actor& a = kv.second;
            if (!a.set || a.set->model.empty()) continue;
            if (magic_.hidden(g, a)) continue;
            const Model* m = model(a.set->model);
            if (!m) continue;
            SceneActor sa;
            sa.model = m;
            sa.position = a.position;
            sa.yaw_deg = a.yaw;
            const Animation* an = a.anim.empty() ? nullptr : anim(a.anim);
            if (an && !an->other_layout) {
                std::vector<AnimSample> samples = sample_animation(*an, m->nodes.size(), a.frame);
                // Knoten 0 trägt die Fortbewegung; die Logik bewegt die Figur selbst (docs/module-figuren.md).
                if (!samples.empty())
                    samples[0].pos[0] = samples[0].pos[2] = samples[0].pos_first[0] = samples[0].pos_first[2] = 0;
                sa.pose = model_anim_pose(*m, samples);
            } else {
                sa.pose = model_rest_pose(*m);
            }
            // Helden: Waffe und Schild aus dem Rucksack (Gegenstände); andere Figuren: Ausrüstung des Kampfes.
            if (items && a.hero) items->decorate(g, a, sa);
            else
                combat_attachments(g, a, m->nodes.size(), [this](const std::string& rel) { return model(rel); },
                                   sa.attachments);
            list.push_back(std::move(sa));
        }
        if (items) items->add_ground(g, list);  // Gegenstände am Boden
        magic_.add_models(g, list);
        scene_->draw(s, g.scroll_x(), g.scroll_y(), list);
        magic_.draw(s, *scene_, g);
    }

private:
    void sync(const GameSession& g) {
        if (scene_ && room_ == g.room().name && changes_ == g.room_changes()) return;
        room_ = g.room().name;
        changes_ = g.room_changes();
        scene_.reset();
        players_.clear();
        pak_file_ = read_file(g.room().pak_path);  // Raumvariante rep<n>.pak (game/story.h)
        pak_.reset(new RoomPak(parse_room_pak({pak_file_.data(), pak_file_.size()})));
        rd_.reset(new RoomData(parse_room_data(*pak_)));
        scene_.reset(new RoomScene(*pak_, *rd_));
        scene_->set_shadow(shadow_);
    }

    void update_room_anims(const GameSession& g) {
        IndexedImage& bg = pak_->background.image;
        for (const RoomAnim& r : g.room_anims()) {
            AnimPlayer& p = players_[r.handle];
            if (!p.dec) {
                try {
                    p.file.reset(new MappedFile(data_.path(r.path)));
                    p.dec.reset(new SmackerDecoder(p.file->view()));
                } catch (const std::exception& e) {
                    log_line("Raumanimation %s: %s", r.path.c_str(), e.what());
                    p.file.reset();
                    continue;
                }
            }
            if (!p.dec) continue;
            const double ms = double(g.ticks() - r.start_tick) * 1000.0 / kTicksPerSecond;
            int64_t want = r.paused ? 1 : int64_t(ms / std::max(1.0, r.frame_ms)) + 1;  // wartet: erstes Bild
            if (!r.loop) want = std::min<int64_t>(want, std::max(1, r.frames));
            int budget = 64;
            bool changed = false;
            while (p.decoded < want && budget-- > 0) {
                if (!p.dec->next_frame(r.loop)) break;
                ++p.decoded;
                changed = true;
            }
            if (!changed && p.decoded > 0) continue;
            // Farben der SMK über den Farbwürfel auf die Raumpalette (308 von 325 haben ohnehin die Raumpalette).
            uint8_t map[256];
            const Palette& pal = p.dec->palette();
            for (int i = 0; i < 256; ++i) map[i] = rd_->colors.lookup(pal.rgb[i * 3], pal.rgb[i * 3 + 1], pal.rgb[i * 3 + 2]);
            const IndexedImage& img = p.dec->image();
            for (int y = 0; y < img.height; ++y) {
                const int by = r.y + y;
                if (by < 0 || by >= bg.height) continue;
                for (int x = 0; x < img.width; ++x) {
                    const int bx = r.x + x;
                    if (bx < 0 || bx >= bg.width) continue;
                    bg.pixels[size_t(by) * bg.width + bx] = map[img.pixels[size_t(y) * img.width + x]];
                }
            }
        }
    }

    const Model* model(const std::string& rel) {
        auto it = models_.find(rel);
        if (it != models_.end()) return it->second ? &it->second->model : nullptr;
        std::unique_ptr<ModelFile> m;
        try {
            m.reset(new ModelFile);
            m->bytes = read_file(data_.path(rel));
            m->model = parse_model({m->bytes.data(), m->bytes.size()});
        } catch (const std::exception& e) {
            log_line("Modell %s: %s", rel.c_str(), e.what());
            m.reset();
        }
        const Model* p = m ? &m->model : nullptr;
        models_[rel] = std::move(m);
        return p;
    }

    const Animation* anim(const std::string& rel) {
        auto it = anims_.find(rel);
        if (it != anims_.end()) return it->second.get();
        std::unique_ptr<Animation> a;
        try {
            std::vector<uint8_t> b = read_file(data_.path(rel));
            a.reset(new Animation(parse_animation({b.data(), b.size()})));
        } catch (const std::exception& e) {
            log_line("Animation %s: %s", rel.c_str(), e.what());
        }
        const Animation* p = a.get();
        anims_[rel] = std::move(a);
        return p;
    }

    const GameData& data_;
    MagicView magic_;
    ShadowBlob shadow_;
    std::string room_;
    int changes_ = -1;
    std::vector<uint8_t> pak_file_;
    std::unique_ptr<RoomPak> pak_;
    std::unique_ptr<RoomData> rd_;
    std::unique_ptr<RoomScene> scene_;
    std::map<int32_t, AnimPlayer> players_;
    std::map<std::string, std::unique_ptr<ModelFile>> models_;
    std::map<std::string, std::unique_ptr<Animation>> anims_;
};

// Porträt in c_ports.spr nach Ordner der Figur. David 2, Sekune 3, Jug 4 wie in der Oberflächen-Demo
// (docs/module-oberflaeche.md, vermutet); die übrigen sind offen.
int portrait_for(const Actor& a) {
    const std::string f = a.set ? a.set->folder : std::string();
    if (f == "david") return 2;
    if (f == "sekune") return 3;
    if (f == "jug") return 4;
    return 5;
}

ui::PartyView party_view(const GameSession& g) {
    ui::PartyView p;
    for (size_t i = 0; i < g.party().size(); ++i) {
        const Actor* a = g.actor(g.party()[i].handle);
        if (!a) continue;
        ui::HeroView h;
        h.name = a->id;
        h.portrait = portrait_for(*a);
        h.hp = a->hp, h.hp_max = std::max(1, a->hp_max);
        h.mp = a->mp, h.mp_max = std::max(1, a->mp_max);
        h.shield = a->shield, h.shield_max = a->shield_max;
        h.selected = g.party()[i].selected;
        h.primary = int(i) == g.primary();
        p.heroes.push_back(h);
    }
    p.current = g.primary();
    return p;
}

// Ausgänge mit Lage im Bild (für Eingabeskripte: wohin klicken).
void log_room(const GameSession& g) {
    for (const RoomExit& e : g.room().exits) {
        float x = 0, y = 0, d = 0;
        g.room().projection.project(e.center, x, y, d);
        log_line("  Ausgang %d -> %s (Ankunft %d)%s, Mitte im Bild %d,%d", e.exit, e.target.c_str(), e.target_exit,
                 g.exit_blocked(e.exit) ? " gesperrt" : "", int(x) - g.scroll_x(), int(y) - g.scroll_y());
    }
    for (const RoomZone& z : g.room().zones) {
        float x = 0, y = 0, d = 0;
        g.room().projection.project(z.center, x, y, d);
        log_line("  Klickfläche Art %d bei %.0f %.0f %.0f, Mitte im Bild %d,%d", z.type, z.center.x, z.center.y, z.center.z,
                 int(x) - g.scroll_x(), int(y) - g.scroll_y());
    }
    for (const auto& kv : g.actors()) {
        const Actor& a = kv.second;
        float x = 0, y = 0, d = 0;
        g.room().projection.project(a.position, x, y, d);
        log_line("  Figur %s (%s) bei %.0f %.0f %.0f, im Bild %d,%d", a.id.c_str(),
                 a.set && !a.set->model.empty() ? a.set->model.c_str() : "unsichtbar", a.position.x, a.position.y,
                 a.position.z, int(x) - g.scroll_x(), int(y) - g.scroll_y());
    }
}

void log_counts(const char* title, const std::map<uint32_t, uint64_t>& m) {
    std::vector<std::pair<uint64_t, uint32_t>> v;
    for (const auto& kv : m) v.push_back({kv.second, kv.first});
    std::sort(v.rbegin(), v.rend());
    std::string line;
    for (size_t i = 0; i < v.size() && i < 25; ++i) line += " " + std::to_string(v[i].second) + ":" + std::to_string(v[i].first);
    log_line("%s (%zu Funktionen):%s", title, m.size(), line.c_str());
}

}  // namespace

bool game_requested() {
    for (int i = 1; i < __argc; ++i)
        if (std::string(__argv[i]) == "-game") return true;
    return false;
}

int run_game_app() {
    Options opt = parse_options();
    log_open(path_join(exe_directory(), "silver.log"));
    GameData data(opt.data);
    log_line("silver.exe Spiel, Daten: %s, Raum %s", data.root().c_str(), opt.room.empty() ? "(neues Spiel)" : opt.room.c_str());

    const int out_w = 640, out_h = 480;  // Ausgabe; Breitbild später (Viewport getrennt)
    Window win("Silver (re-silver)", out_w * opt.scale, out_h * opt.scale);
    std::unique_ptr<AudioDevice> device;
    std::unique_ptr<DeviceAudio> audio;
    if (!opt.mute) {
        device.reset(new AudioDevice(win.handle(), data));
        audio.reset(new DeviceAudio(*device, data));
    }
    // Gegenstände (docs/module-gegenstaende.md): Spieldaten und Regeln für das ItemSystem.
    const GameDatabase db = load_game_database(data);
    ItemSystem items(db, load_items_data(data));
    for (const std::string& w : items.data().warnings) log_line("Gegenstände: %s", w.c_str());
    GameSession::Sinks sinks;
    sinks.audio = audio.get();
    sinks.items = &items;
    CombatBot bot;
    bot.set_items(&items);
    if (opt.combat_bot) sinks.dialog = &bot;
    GameSession g(data, sinks);
    Viewport view;
    view.width = out_w, view.height = out_h;
    g.set_viewport(view);
    if (opt.room.empty()) items.new_game(), g.new_game();
    else g.start_in(opt.room, opt.arrive, opt.state);
    for (const std::string& h : opt.heroes) g.add_hero(h);
    for (int o : opt.orbs) g.magic().give_orb(o, opt.orb_level >= 3 ? 60 : opt.orb_level == 2 ? 20 : 0);
    if (!opt.orbs.empty()) g.submit(Command::select_orb(opt.orbs[0], std::max(0, opt.orb_level - 1)));
    for (const std::string& e : opt.enemies) {
        const size_t c = e.find(':');
        float x = 0, z = 0;
        if (c == std::string::npos || std::sscanf(e.c_str() + c + 1, "%f,%f", &x, &z) != 2) continue;
        Vec3 pos{x, g.primary_actor() ? g.primary_actor()->position.y : 0, z}, gp;
        if (g.room().mesh.ground(pos, gp)) pos = gp;
        g.magic().spawn_enemy(e.substr(0, c), pos);
    }

    ui::UiAssets assets(data);
    ui::Hud hud(assets);
    GameDialogView dialog_view(assets);
    GameItemsUi items_ui(data, assets, items);
    items_ui.apply_options(opt.items, g);
    auto items_view = [&]() {
        ui::PartyView v = party_view(g);
        items_ui.fill(g, v);
        return v;
    };
    ui::MouseCursor cursor(assets.sprites("mouse"));
    GameRenderer renderer(data);
    std::unique_ptr<InputScheme> input_scheme(opt.controls == "modern" ? static_cast<InputScheme*>(new ModernInput)
                                                                        : new ClassicInput);
    InputScheme& input = *input_scheme;
    MagicInput magic_input(opt.magic_modern || opt.controls == "modern" ? MagicInput::Scheme::Modern
                                                                         : MagicInput::Scheme::Classic);
    bool party_dead = false;
    install_combat_signals(g, &party_dead);
    log_line("Steuerung: %s", opt.controls.c_str());
    GameMapOverlay map_overlay(assets);
    GameMovieOverlay movie_overlay(data);
    Surface screen(out_w, out_h);

    const bool scripted = !opt.input.empty();
    std::vector<ScriptEvent> events = scripted ? parse_input_script(opt.input) : std::vector<ScriptEvent>();
    size_t next_event = 0;
    int script_mx = out_w / 2, script_my = out_h / 2;
    bool script_left = false, script_right = false, script_ctrl = false, script_shift = false;
    bool script_keys[256] = {};

    LARGE_INTEGER freq, start, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    bool prev_left = false, prev_right = false, keys[256] = {};
    bool shot_done = opt.shot.empty();
    bool running = true;
    std::string last_room = g.room().name;
    log_room(g);
    // Eingabeskript nach Bildern (ein Bild = ein Takt, solange kein Film und keine Karte die Logik anhält).
    int64_t frame_no = 0;
    while (running && win.pump_messages()) {
        const int64_t frame = frame_no++;
        QueryPerformanceCounter(&now);
        const double t = double(now.QuadPart - start.QuadPart) / double(freq.QuadPart);

        // Eingabe dieses Bilds.
        InputFrame in;
        in.output_w = out_w, in.output_h = out_h;
        std::vector<std::string> shots;
        if (scripted) {
            in.ui.time = double(frame) / kTicksPerSecond;
            while (next_event < events.size() && events[next_event].tick <= frame) {
                const ScriptEvent& e = events[next_event++];
                if (e.kind == "press" || e.kind == "rpress" || e.kind == "move" || e.kind == "down" ||
                    e.kind == "rdown" || e.kind == "drag")
                    script_mx = e.x, script_my = e.y;
                if (e.kind == "down") in.ui.left_pressed = script_left = true;
                if (e.kind == "rdown") in.ui.right_pressed = script_right = true;
                if (e.kind == "up") in.ui.left_released = true, script_left = false;
                if (e.kind == "rup") in.ui.right_released = true, script_right = false;
                if (e.kind == "ctrl") script_ctrl = e.key != 0;
                if (e.kind == "shift") script_shift = e.key != 0;
                if (e.kind == "hold") script_keys[e.key & 0xff] = true, in.ui.key_pressed[e.key & 0xff] = true;
                if (e.kind == "release") script_keys[e.key & 0xff] = false;
                if (e.kind == "press") in.ui.left_pressed = in.ui.left_down = true, in.ctrl = in.ctrl || e.ctrl;
                if (e.kind == "clickzone") {
                    for (const RoomZone& z : g.room().zones) {
                        float zx = 0, zy = 0, zd = 0;
                        if (z.type != e.x || !g.room().projection.project(z.center, zx, zy, zd)) continue;
                        script_mx = int(zx) - g.scroll_x(), script_my = int(zy) - g.scroll_y();
                        in.ui.left_pressed = in.ui.left_down = true;
                        log_line("Takt %lld: Klick auf Klickfläche %d bei %d,%d", (long long)g.ticks(), z.type, script_mx,
                                 script_my);
                        break;
                    }
                }
                if (e.kind == "orb") g.submit(Command::select_orb(e.x, e.y));
                if (e.kind == "rpress") in.ui.right_pressed = in.ui.right_down = true;
                if (e.kind == "key") in.ui.key_pressed[e.key & 0xff] = true;
                if (e.kind == "shot") shots.push_back(e.file);
                if (e.kind == "quit") running = false;
                if (e.kind == "goto") g.debug_goto(e.file, e.x);
                if (e.kind == "var") g.debug_set_script_var(uint32_t(e.x), e.y);
                if (e.kind == "map") g.story().give_map();
                if (e.kind == "exit") {
                    int n = e.x;
                    for (const RoomExit& x : g.room().exits)
                        if (n < 0 && !e.file.empty() && x.target.compare(0, e.file.size(), e.file) == 0) n = x.exit;
                    if (n >= 0) g.submit(Command::use_exit(n, true));
                }
                if (e.kind == "walk") {
                    Vec3 p;
                    if (std::sscanf(e.file.c_str(), "walk,%f,%f,%f", &p.x, &p.y, &p.z) == 3) g.submit(Command::move_to(p, true));
                }
                if (e.kind == "press" || e.kind == "rpress") break;  // ein Klick je Takt
            }
            in.ui.mouse_x = script_mx, in.ui.mouse_y = script_my;
            if (script_left) in.ui.left_down = true;
            if (script_right) in.ui.right_down = true;
            in.ctrl = script_ctrl || in.ctrl, in.shift = script_shift;  // ctrlclick (Magie) oder ctrl-Ereignis (Kampf)
            for (int k = 0; k < 256; ++k) in.key_down[k] = script_keys[k];
        } else {
            in.ui.time = t;
            in.ui.mouse_x = out_w / 2, in.ui.mouse_y = out_h / 2;
            if (win.mouse_seen()) win.mouse_in(out_w, out_h, in.ui.mouse_x, in.ui.mouse_y);
            in.ui.left_down = win.mouse_left();
            in.ui.right_down = win.mouse_right();
            in.ui.left_pressed = in.ui.left_down && !prev_left;
            in.ui.right_pressed = in.ui.right_down && !prev_right;
            in.ui.left_released = !in.ui.left_down && prev_left;
            in.ui.right_released = !in.ui.right_down && prev_right;
            prev_left = in.ui.left_down, prev_right = in.ui.right_down;
            for (int k = 1; k < 256; ++k) {
                const bool d = win.key_down(k);
                in.ui.key_pressed[k] = d && !keys[k];
                in.key_down[k] = d;
                keys[k] = d;
            }
            in.alt = win.key_down(VK_MENU), in.ctrl = win.key_down(VK_CONTROL), in.shift = win.key_down(VK_SHIFT);
        }

        // Dialog zuerst (docs/module-dialoge.md), dann Gegenstände (Kreismenü, Inventar, Handel verbrauchen die
        // Eingabe; Klick auf Gegenstände im Raum), dann Porträts (Handbuch S. 6: Klick auf einen Helden), dann die Welt.
        std::vector<Command> cmds;
        // Handlung (docs/module-handlung.md): Film aus einem Skript oder Weltkarte halten die Logik an.
        const bool movie = movie_overlay.update(in, g, t);
        if (movie_overlay.credits_done()) running = false;
        const bool paused = movie || map_overlay.update(in, g);
        if (!paused) story_click_zones(in, g);
        if (!paused && !dialog_view.update(in.ui, g, cmds)) {
            const bool items_took = items_ui.update(in, g);
            const ui::PartyView pv = items_view();
            const ui::HudAction ha = items_took ? ui::HudAction() : hud.update(in.ui, pv);
            if (ha.kind != ui::HudAction::None) {
                g.submit(Command::select_hero(ha.hero, ha.kind == ui::HudAction::AddHero || in.alt));
                in.ui.left_pressed = in.ui.right_pressed = false;
            }
            if (!items_took) {
                if (magic_input.update(in, g, cmds)) in.ui.left_pressed = false;  // Strg plus Klick: Zauber
                input.update(in, g, cmds);
            }
        }
        if (opt.combat_bot) bot.update(g, cmds);
        for (const Command& c : cmds) {
            log_line("Takt %lld: Befehl %s", (long long)g.ticks(), describe(c).c_str());
            g.submit(c);
        }

        // Feste Taktrate: im Skriptbetrieb genau ein Takt je Bild (reproduzierbar), sonst nach der Uhr.
        if (paused) {
            if (scripted) {
                const double due = double(frame_no) / kTicksPerSecond;
                if (due > t) Sleep(DWORD((due - t) * 1000.0));
            } else {
                Sleep(5);
            }
        } else if (scripted) {
            g.tick();
            const double due = double(frame_no) / kTicksPerSecond;
            if (due > t) Sleep(DWORD((due - t) * 1000.0));
        } else {
            const int64_t want = int64_t(t * kTicksPerSecond);
            int guard = 0;
            while (g.ticks() < want && guard++ < 10) g.tick();
        }
        if (g.room().name != last_room) {
            log_line("Takt %lld: jetzt in %s", (long long)g.ticks(), g.room().name.c_str());
            last_room = g.room().name;
            log_room(g);
        }

        if (movie) {
            movie_overlay.draw(screen);
        } else if (map_overlay.is_open()) {
            map_overlay.draw(screen);
            cursor.set_kind(ui::MouseCursor::Arrow);
            cursor.update(in.ui.time);
            cursor.draw(screen, assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
        }
        if (movie || map_overlay.is_open()) {
            win.present(screen);
            for (const std::string& f : shots) {
                screen.save_bmp(f);
                log_line("Bild gespeichert: %s (%s)", f.c_str(), movie ? "Film" : "Weltkarte");
            }
            if (opt.quit_after > 0 && t >= opt.quit_after) break;
            continue;
        }
        renderer.draw(screen, g, &items_ui);
        draw_combat_overlay(screen, g);
        const ui::PartyView shown = items_view();
        hud.draw(screen, shown, in.ui.time);
        items_ui.draw(screen, g, shown, in.ui.time);
        dialog_view.draw(screen, g);
        const Hover hv = g.dialog().blocks_input() ? Hover() : input.hover();
        cursor.set_kind(hv.kind == Hover::Kind::Talk ? ui::MouseCursor::Talk
                        : hv.kind == Hover::Kind::Enemy ? ui::MouseCursor::Attack
                        : hv.kind == Hover::Kind::Exit ? ui::MouseCursor::Exit
                        : hv.kind == Hover::Kind::ExitBlocked ? ui::MouseCursor::ExitBlocked
                                                             : ui::MouseCursor::Arrow);
        if (magic_input.cursor() >= 0) cursor.set_kind(magic_input.cursor());
        if (items_ui.cursor_kind() >= 0) cursor.set_kind(items_ui.cursor_kind());
        items_ui.draw_cursor(screen, in.ui.mouse_x, in.ui.mouse_y);
        cursor.update(in.ui.time);
        cursor.draw(screen, assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
        win.present(screen);

        for (const std::string& f : shots) {
            screen.save_bmp(f);
            log_line("Bild gespeichert: %s (Takt %lld, %s)", f.c_str(), (long long)g.ticks(), g.room().name.c_str());
        }
        if (!shot_done && t >= opt.shot_at) {
            screen.save_bmp(opt.shot);
            log_line("Bild gespeichert: %s", opt.shot.c_str());
            shot_done = true;
        }
        if (opt.quit_after > 0 && t >= opt.quit_after) break;
        if (!scripted) Sleep(5);
    }

    const Actor* p = g.primary_actor();
    log_line("Ende nach %lld Takten in %s, David bei %.0f %.0f %.0f, %zu Figuren, %d Raumwechsel", (long long)g.ticks(),
             g.room().name.c_str(), p ? p->position.x : 0, p ? p->position.y : 0, p ? p->position.z : 0,
             g.actors().size(), g.room_changes());
    log_line("%s", combat_summary(g).c_str());
    log_counts("Skriptfunktionen bedient", g.handled_counts());
    log_counts("Skriptfunktionen an Platzhalter", g.placeholder_counts());
    log_counts("Skriptfunktionen ohne Umsetzung (NullApi)", g.unhandled_counts());
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// GameView: das Spiel ohne eigene Schleife, für den Spielablauf (app/game_shell.cpp). Gleiche Teile wie oben.

namespace {
constexpr int64_t kGameOverDelayTicks = 40;  // Todesanimation des letzten Helden zeigen, dann Game Over (eigene Wahl)
}  // namespace

struct GameView::Impl {
    Impl(const GameData& d, AudioDevice* device)
        : data(d), db(load_game_database(d)), items(db, load_items_data(d)),
          audio(device ? new DeviceAudio(*device, d) : nullptr), session(d, sinks_for(audio.get(), &items, &bot)),
          assets(d), hud(assets), cursor(assets.sprites("mouse")), renderer(new GameRenderer(d)), dialog_view(assets),
          items_ui(d, assets, items), map_overlay(assets) {
        for (const std::string& w : items.data().warnings) log_line("Gegenstände: %s", w.c_str());
        Viewport view;
        view.width = 640, view.height = 480;
        session.set_viewport(view);
        bot.set_items(&items);
        install_combat_signals(session, nullptr);  // Log; Game Over über GameView::party_dead
        make_input();
    }
    // Der Autopilot hört die Dialoge immer mit (DialogSink wirkt nicht auf die Logik), handelt aber nur, wenn an.
    static GameSession::Sinks sinks_for(AudioSink* a, ItemSink* i, DialogSink* d) {
        GameSession::Sinks s;
        s.audio = a;
        s.items = i;
        s.dialog = d;
        return s;
    }
    void make_input() {
        input.reset(modern ? static_cast<InputScheme*>(new ModernInput) : new ClassicInput);
        magic_input.reset(new MagicInput(modern ? MagicInput::Scheme::Modern : MagicInput::Scheme::Classic));
    }
    ui::PartyView party(bool energy_always) const {
        ui::PartyView v = party_view(session);
        items_ui.fill(session, v);
        v.energy_bars = energy_always;
        return v;
    }

    const GameData& data;
    const GameDatabase db;
    ItemSystem items;
    std::unique_ptr<DeviceAudio> audio;
    CombatBot bot;  // vor der Session: sie bekommt ihn als DialogSink
    GameSession session;
    ui::UiAssets assets;
    ui::Hud hud;
    ui::MouseCursor cursor;
    std::unique_ptr<GameRenderer> renderer;
    GameDialogView dialog_view;
    GameItemsUi items_ui;
    std::unique_ptr<InputScheme> input;
    std::unique_ptr<MagicInput> magic_input;
    bool bot_on = false;
    bool modern = false;
    GameMapOverlay map_overlay;  // Weltkarte (docs/module-handlung.md)
    std::string last_room;
    int64_t dead_ticks = 0;  // Takte seit dem Tod der Gruppe
};

GameView::GameView(const GameData& data, AudioDevice* audio) : impl_(new Impl(data, audio)) {}
GameView::~GameView() = default;

GameSession& GameView::session() { return impl_->session; }

void GameView::new_game() {
    impl_->items.new_game();  // Startausrüstung (docs/module-gegenstaende.md)
    impl_->session.new_game();
}

void GameView::reset_renderer() {
    impl_->renderer.reset(new GameRenderer(impl_->data));
    impl_->make_input();
    impl_->dead_ticks = 0;
}

void GameView::set_modern_controls(bool modern) {
    if (impl_->modern == modern && impl_->input) return;
    impl_->modern = modern;
    impl_->make_input();
    log_line("Steuerung: %s", modern ? "modern" : "klassisch");
}

void GameView::set_combat_bot(bool on) { impl_->bot_on = on; }

bool GameView::party_dead() const {
    const CombatSystem* cs = impl_->session.combat();
    return cs && cs->party_dead() && impl_->dead_ticks >= kGameOverDelayTicks;
}

void GameView::update(const InputFrame& frame, int ticks) {
    Impl& m = *impl_;
    GameSession& g = m.session;
    InputFrame in = frame;
    // Weltkarte offen: kein Takt (docs/module-handlung.md). Film aus einem Skript: die Logik steht von selbst.
    if (m.map_overlay.update(in, g)) return;
    story_click_zones(in, g);
    // Reihenfolge wie bei -game: Dialog, Gegenstände, Porträts, Welt.
    std::vector<Command> cmds;
    if (g.has_room() && !m.dialog_view.update(in.ui, g, cmds)) {
        const bool items_took = m.items_ui.update(in, g);
        const ui::PartyView pv = m.party(energy_always_);
        const ui::HudAction ha = items_took ? ui::HudAction() : m.hud.update(in.ui, pv);
        if (ha.kind != ui::HudAction::None) {
            g.submit(Command::select_hero(ha.hero, ha.kind == ui::HudAction::AddHero || in.alt));
            in.ui.left_pressed = in.ui.right_pressed = false;
        }
        if (!items_took) {
            if (m.magic_input->update(in, g, cmds)) in.ui.left_pressed = false;  // Strg plus Klick: Zauber
            m.input->update(in, g, cmds);
        }
    }
    if (m.bot_on && g.has_room()) m.bot.update(g, cmds);
    for (const Command& c : cmds) {
        log_line("Takt %lld: Befehl %s", (long long)g.ticks(), describe(c).c_str());
        g.submit(c);
    }
    for (int i = 0; i < ticks; ++i) g.tick();
    if (const CombatSystem* cs = g.combat()) m.dead_ticks = cs->party_dead() ? m.dead_ticks + ticks : 0;
    if (g.has_room() && g.room().name != m.last_room) {
        m.last_room = g.room().name;
        log_line("Takt %lld: jetzt in %s", (long long)g.ticks(), m.last_room.c_str());
        log_room(g);
    }
}

void GameView::draw(Surface& s, const InputFrame& in, bool overlay) {
    Impl& m = *impl_;
    GameSession& g = m.session;
    if (!g.has_room()) {
        s.clear(0);
        return;
    }
    if (m.map_overlay.is_open()) {
        m.map_overlay.draw(s);
        if (!overlay) return;
        m.cursor.set_kind(ui::MouseCursor::Arrow);
        m.cursor.update(in.ui.time);
        m.cursor.draw(s, m.assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
        return;
    }
    m.renderer->draw(s, g, &m.items_ui);
    if (!overlay) return;
    draw_combat_overlay(s, g);  // Lebensbalken über Gegnern im Kampf (app/game_combat.h)
    const ui::PartyView pv = m.party(energy_always_);
    m.hud.draw(s, pv, in.ui.time);
    m.items_ui.draw(s, g, pv, in.ui.time);
    m.dialog_view.draw(s, g);
    const Hover hv = g.dialog().blocks_input() ? Hover() : m.input->hover();
    m.cursor.set_kind(hv.kind == Hover::Kind::Talk ? ui::MouseCursor::Talk
                      : hv.kind == Hover::Kind::Enemy ? ui::MouseCursor::Attack
                      : hv.kind == Hover::Kind::Exit ? ui::MouseCursor::Exit
                      : hv.kind == Hover::Kind::ExitBlocked ? ui::MouseCursor::ExitBlocked
                                                           : ui::MouseCursor::Arrow);
    if (m.magic_input->cursor() >= 0) m.cursor.set_kind(m.magic_input->cursor());
    if (m.items_ui.cursor_kind() >= 0) m.cursor.set_kind(m.items_ui.cursor_kind());
    m.items_ui.draw_cursor(s, in.ui.mouse_x, in.ui.mouse_y);
    m.cursor.update(in.ui.time);
    m.cursor.draw(s, m.assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
}

}  // namespace silver

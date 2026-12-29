#include "game_view.h"
#include "game_combat.h"
#include "game_dialog.h"
#include "game_items_ui.h"
#include "game_story.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "coop/guest.h"
#include "coop/host.h"
#include "coop/sound_tap.h"
#include "core/file.h"
#include "core/log.h"
#include "game/autopilot.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_audio.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/items_system.h"
#include "game/magic.h"
#include "game/magic_input.h"
#include "game/magic_items.h"
#include "game/mirror.h"
#include "game/savegame.h"
#include "game/story.h"
#include "game/wide_camera.h"
#include "gamedata/game_database.h"
#include "gfx/surface.h"
#include "magic_view.h"
#include "mods/session_mods.h"
#include "platform/clock.h"
#include "scene/room_scene.h"
#include "ui/cursor.h"
#include "ui/hud.h"
#include "ui/ui_assets.h"
#include "video/smacker.h"

namespace silver {

using namespace silver::game;

namespace {

// ---------------------------------------------------------------------------------------------------------
// Darstellung: eigenes Raumarchiv (der Hintergrund wird für die Raumanimationen geändert), Figuren, Animationen.

struct ModelFile {
    std::vector<uint8_t> bytes;
    Model model;
};

// Auswahlring unter einer Gruppenfigur (Karte #3561, nach der Beschreibung des Originalbilds, vermutet): grün beim
// gesteuerten Helden, blau bei den anderen der Gruppe, sonst keiner. Co-op: yellow for the heroes of other players.
uint32_t party_ring(const GameSession& g, int32_t handle) {
    for (size_t i = 0; i < g.party().size(); ++i)
        if (g.party()[i].handle == handle)
            return int(i) == g.primary() ? 0x40d050u : g.led_by_player(handle) ? 0xe0c020u : 0x4070f0u;
    return 0;
}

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

    // Zustand, der beim Zeichnen weiterlebt (Raumarchiv, Smacker im Hintergrundbild), auf den Takt der Session bringen.
    // Nach jedem Takt aufrufen, auch wenn nicht gezeichnet wird: sonst hinge das Bild davon ab, wie oft gezeichnet
    // wurde (Zeitraffer, -headless).
    void advance(const GameSession& g) {
        if (!g.has_room()) return;
        sync(g);
        update_room_anims(g);
    }

    // Summe r+g+b der hellsten Farbe der Raumpalette (0 ohne Raum).
    int brightest() const {
        int best = 0;
        if (pak_)
            for (int i = 0; i < 256; ++i) {
                const uint8_t* c = &pak_->background.palette.rgb[i * 3];
                best = std::max(best, c[0] + c[1] + c[2]);
            }
        return best;
    }

    // Für draw_hd: dieselbe Szene zusätzlich vergrößert nach hd, und s ohne Effekte und Oberfläche nach plain.
    void set_targets(Surface* hd, Surface* plain) { hd_ = hd, plain_ = plain, hd_drawn_ = false; }
    // Hat draw die Szene nach hd gezeichnet? (Nicht bei Weltkarte und ohne Raum.)
    bool hd_drawn() const { return hd_drawn_; }

    void draw(Surface& s, const GameSession& g, GameItemsUi* items = nullptr) {
        advance(g);
        std::vector<SceneActor> list;
        for (const auto& kv : g.actors()) {
            const Actor& a = kv.second;
            if (g.model_of(a).empty()) continue;
            if (magic_.hidden(g, a) || g.hidden(a.handle)) continue;
            const Model* m = model(g.model_of(a));
            if (!m) continue;
            SceneActor sa;
            sa.model = m;
            sa.position = a.position;
            sa.yaw_deg = a.yaw;
            sa.ring_color = party_ring(g, a.handle);
            sa.translucent = game::magic_items::unseen(g, a.handle);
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
            if (items && a.hero)
                items->decorate(g, a, sa);
            else
                combat_attachments(
                    g, a, m->nodes.size(), [this](const std::string& rel) { return model(rel); }, sa.attachments);
            list.push_back(std::move(sa));
        }
        if (items) items->add_ground(g, list);  // Gegenstände am Boden
        magic_.add_models(g, list);
        SceneOptions opt;
        // Laufziel nur beim Klicklauf: Skripte führen den Helden ohne Ring, Tasten (move_dir) setzen keinen Weg.
        const Actor* h = g.primary_actor();
        if (h && h->ordered && !h->path.empty()) opt.target = h->path.back(), opt.target_diameter = 60;
        scene_->draw(s, g.scroll_x(), g.scroll_y(), list, opt);
        if (hd_) {
            scene_->draw(*hd_, g.scroll_x(), g.scroll_y(), list, opt, float(hd_->width()) / float(s.width()));
            *plain_ = s;
            hd_drawn_ = true;
        }
        magic_.draw(s, *scene_, g);
    }

private:
    Surface* hd_ = nullptr;
    Surface* plain_ = nullptr;
    bool hd_drawn_ = false;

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
        for (const RoomAnim* anim : g.room_anims_in_draw_order()) {
            const RoomAnim& r = *anim;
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
            const int64_t want = r.pictures(g.ticks());
            bool changed = false;
            while (p.decoded < want) {
                if (!p.dec->next_frame(r.loop)) break;
                ++p.decoded;
                changed = true;
            }
            if (!changed && p.decoded > 0) continue;
            // Farben der SMK über den Farbwürfel auf die Raumpalette (308 von 325 haben ohnehin die Raumpalette).
            uint8_t map[256];
            const Palette& pal = p.dec->palette();
            for (int i = 0; i < 256; ++i)
                map[i] = rd_->colors.lookup(pal.rgb[i * 3], pal.rgb[i * 3 + 1], pal.rgb[i * 3 + 2]);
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

// Porträt in c_ports.spr nach Ordner der Figur (ui::hero_portrait, eine Stelle mit dem Dialog, Karte 3296: Sekune
// hatte in der Leiste das Bild von Vivienne, alle übrigen Helden das von Sekune).
int portrait_for(const Actor& a) {
    const int p = ui::hero_portrait(a.set ? a.set->folder : std::string());
    return p >= 0 ? p : 2;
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
        log_line("  Klickfläche Art %d bei %.0f %.0f %.0f, Mitte im Bild %d,%d", z.type, z.center.x, z.center.y,
                 z.center.z, int(x) - g.scroll_x(), int(y) - g.scroll_y());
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
    v.reserve(m.size());
    for (const auto& kv : m) v.push_back({kv.second, kv.first});
    std::sort(v.rbegin(), v.rend());
    std::string line;
    for (size_t i = 0; i < v.size() && i < 25; ++i)
        line += " " + std::to_string(v[i].second) + ":" + std::to_string(v[i].first);
    log_line("%s (%zu Funktionen):%s", title, m.size(), line.c_str());
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------
// GameView: das Spiel ohne Fenster und Schleife (die liegt in app/game_shell.cpp).

namespace {
void draw_mod_texts(Surface& s, const ui::UiAssets& assets, const std::vector<mods::ModText>& texts) {
    const ui::Font& font = assets.font("font");
    for (const mods::ModText& t : texts) font.draw(s, assets.palette(), t.x, t.y, t.text);
}

void draw_notice(Surface& s, const ui::UiAssets& assets, const std::string& text) {
    constexpr int kTop = 60;
    const ui::Font& font = assets.font("systfont");
    const int width = font.text_width(text), x = (s.width() - width) / 2;
    ui::shade_rect(s, ui::Rect{x - 8, kTop - 4, width + 16, font.line_height() + 8}, 0, 150);
    font.draw(s, assets.text_palette(ui::TextColor::Brown), x, kTop, text);
}

constexpr int64_t kGameOverDelayTicks = 40;  // Todesanimation des letzten Helden zeigen, dann Game Over (eigene Wahl)
}  // namespace

struct GameView::Impl {
    Impl(const GameData& d, SoundOutput* sound)
        : data(d),
          db(load_game_database(d)),
          items(db, load_items_data(d)),
          audio(sound ? new GameAudio(*sound, d) : nullptr),
          tap(audio.get()),
          session(d, sinks_for(&tap, &items, &bot)),
          assets(d),
          hud(assets),
          cursor(assets.sprites("mouse")),
          renderer(new GameRenderer(d)),
          dialog_view(assets),
          items_ui(d, assets, items),
          map_overlay(assets) {
        for (const std::string& w : items.data().warnings) log_line("Gegenstände: %s", w.c_str());
        Viewport view;
        view.width = 640, view.height = 480;
        session.set_viewport(view);
        bot.set_items(&items);
        autopilot.auto_movies = false;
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
        magic_input.reset(
            new MagicInput(modern || magic_modern ? MagicInput::Scheme::Modern : MagicInput::Scheme::Classic));
        apply_keys();
    }
    void apply_keys() {
        if (input) input->set_keys(keys);
        if (magic_input) magic_input->set_keys(keys);
        items_ui.set_keys(keys);
        map_overlay.set_key(keys[game::KeyAction::Map]);
    }
    // Neuer Raum ins Protokoll, Darstellung auf den Takt der Session.
    void after_ticks() {
        if (session.has_room() && session.room().name != last_room) {
            last_room = session.room().name;
            log_line("Takt %lld: jetzt in %s", (long long)session.ticks(), last_room.c_str());
            log_room(session);
        }
        renderer->advance(session);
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
    std::unique_ptr<GameAudio> audio;
    coop::SoundTap tap;  // what the guests of a co-op game hear
    CombatBot bot;       // vor der Session: sie bekommt ihn als DialogSink
    GameSession session;
    std::string wide_room;  // draw_hd: Raum und nachgeführter Ausschnitt
    float wide_y = 0;
    ui::UiAssets assets;
    ui::Hud hud;
    ui::MouseCursor cursor;
    std::unique_ptr<GameRenderer> renderer;
    GameDialogView dialog_view;
    GameItemsUi items_ui;
    std::unique_ptr<InputScheme> input;
    std::unique_ptr<MagicInput> magic_input;
    bool bot_on = false;
    Autopilot autopilot;
    bool autopilot_on = false;
    bool modern = false;
    bool magic_modern = false;
    game::KeyBindings keys;      // wählbare Tasten, an jedes neue Eingabeschema weitergegeben
    GameMapOverlay map_overlay;  // Weltkarte (docs/module-handlung.md)
    std::string last_room;
    coop::Host* host = nullptr;
    coop::Guest* guest = nullptr;
    int64_t dead_ticks = 0;                   // Takte seit dem Tod der Gruppe
    std::unique_ptr<mods::SessionMods> mods;  // Lua-Mods, nur mit Skripten (use_mods)
    bool starting = false;                    // start() läuft: load() meldet den Beginn nicht selbst
    // Zeiger nach dem, was unter der Maus liegt; Magie und Gegenstände haben Vorrang. in: Maus in Bildpixeln.
    void draw_pointer(Surface& s, const InputFrame& in) {
        const Hover hv = session.dialog().blocks_input() ? Hover() : input->hover();
        cursor.set_kind(hv.kind == Hover::Kind::Talk          ? ui::MouseCursor::Talk
                        : hv.kind == Hover::Kind::Enemy       ? ui::MouseCursor::Attack
                        : hv.kind == Hover::Kind::Exit        ? ui::MouseCursor::Exit
                        : hv.kind == Hover::Kind::ExitBlocked ? ui::MouseCursor::ExitBlocked
                                                              : ui::MouseCursor::Arrow);
        if (magic_input->cursor() >= 0) cursor.set_kind(magic_input->cursor());
        if (items_ui.cursor_kind() >= 0) cursor.set_kind(items_ui.cursor_kind());
        items_ui.draw_cursor(s, in.ui.mouse_x, in.ui.mouse_y);
        cursor.update(in.ui.time);
        cursor.draw(s, assets.palette(), in.ui.mouse_x, in.ui.mouse_y);
    }
    void restart_mods() const {
        if (mods && session.has_room()) mods->start();
    }
};

GameView::GameView(const GameData& data, SoundOutput* sound) : impl_(new Impl(data, sound)) {}
GameView::~GameView() = default;

GameSession& GameView::session() {
    return impl_->session;
}

ItemSystem& GameView::items() {
    return impl_->items;
}

void GameView::start(const GameStart& start) {
    GameSession& g = impl_->session;
    impl_->starting = true;
    if (!start.load.empty()) {
        const SaveGame save = read_save_file(start.load);
        load(save.session);
        log_line("Schnappschuss %s geladen: %s, Takt %lld", start.load.c_str(), save.info.room.c_str(),
                 (long long)save.info.ticks);
    } else if (start.room.empty()) {
        impl_->items.new_game();  // Startausrüstung (docs/module-gegenstaende.md)
        g.new_game();
    } else {
        g.start_in(start.room, start.arrive, start.state);
    }
    for (const std::string& h : start.heroes) g.add_hero(h);
    for (int o : start.orbs) g.magic().give_orb(o, start.orb_level >= 3 ? 60 : start.orb_level == 2 ? 20 : 0);
    if (!start.orbs.empty()) g.submit(Command::select_orb(start.orbs[0], std::max(0, start.orb_level - 1)));
    for (const std::string& e : start.enemies) {
        const size_t c = e.find(':');
        float x = 0, z = 0;
        if (c == std::string::npos || std::sscanf(e.c_str() + c + 1, "%f,%f", &x, &z) != 2) continue;
        Vec3 pos{x, g.primary_actor() ? g.primary_actor()->position.y : 0, z}, ground;
        if (g.room().mesh.ground(pos, ground)) pos = ground;
        const std::string id = e.substr(0, c);
        if (id.find_first_not_of("0123456789") == std::string::npos && g.combat())
            g.combat()->spawn_enemy(std::atoi(id.c_str()), 0, pos, 0);  // chartemp.sct: with its own AI level
        else
            g.magic().spawn_enemy(id, pos);
    }
    impl_->items_ui.apply_options(start.items, g);
    impl_->starting = false;
    impl_->restart_mods();
}

void GameView::use_mods(std::shared_ptr<const mods::ModSet> set, int menu_key) {
    const bool scripted = set && std::any_of(set->mods().begin(), set->mods().end(),
                                             [](const mods::ModInfo& m) { return !m.script.empty(); });
    impl_->mods.reset(scripted ? new mods::SessionMods(std::move(set), impl_->session, &impl_->items, menu_key)
                               : nullptr);
    impl_->restart_mods();  // schon ein Raum (Spielstand vor dem Aufruf geladen): Beginn melden
}

void GameView::log_summary() const {
    const GameSession& g = impl_->session;
    if (!g.has_room()) return;
    const Actor* p = g.primary_actor();
    log_line("Ende nach %lld Takten in %s, David bei %.0f %.0f %.0f, %zu Figuren, %d Raumwechsel", (long long)g.ticks(),
             g.room().name.c_str(), p ? p->position.x : 0, p ? p->position.y : 0, p ? p->position.z : 0,
             g.actors().size(), g.room_changes());
    log_line("%s", combat_summary(g).c_str());
    log_counts("Skriptfunktionen bedient", g.handled_counts());
    log_counts("Skriptfunktionen an Platzhalter", g.placeholder_counts());
    log_counts("Skriptfunktionen ohne Umsetzung (NullApi)", g.unhandled_counts());
}

void GameView::load(const std::vector<uint8_t>& state) {
    load_session(impl_->session, {state.data(), state.size()});
    reset_view();
    if (!impl_->starting) impl_->restart_mods();
}

// Darstellung neu aufbauen (Raumanimationen, Hintergrund), Gestenzustand vergessen.
void GameView::reset_view() {
    impl_->renderer.reset(new GameRenderer(impl_->data));
    impl_->make_input();
    impl_->dead_ticks = 0;
}

void GameView::set_modern_controls(bool modern, bool magic_modern) {
    if (impl_->modern == modern && impl_->magic_modern == magic_modern && impl_->input) return;
    impl_->modern = modern;
    impl_->magic_modern = magic_modern;
    impl_->make_input();
    log_line("Steuerung: %s", modern ? "modern" : "klassisch");
}

void GameView::set_key_bindings(const game::KeyBindings& keys) {
    impl_->keys = keys;
    impl_->apply_keys();
}

void GameView::set_dialogue(bool subtitles, bool speech) {
    subtitles_ = subtitles;
    speech_ = speech;
    impl_->dialog_view.set_subtitles(subtitles);
    impl_->session.dialog().set_speech_enabled(speech);
}

void GameView::set_combat_bot(bool on) {
    impl_->bot_on = on;
}

void GameView::set_autopilot(bool on) {
    impl_->autopilot_on = on;
}

void GameView::set_speed(int speed) {
    if (impl_->audio) impl_->audio->set_speed(speed);
}

void GameView::set_running(bool running) {
    if (impl_->audio) impl_->audio->set_running(running && !impl_->map_overlay.is_open());
}

bool GameView::party_dead() const {
    const CombatSystem* cs = impl_->session.combat();
    return cs && cs->party_dead() && impl_->dead_ticks >= kGameOverDelayTicks;
}

int GameView::play_width(int max_w) const {
    const Impl& m = *impl_;
    if (!m.session.has_room() || m.map_overlay.is_open() || m.items_ui.inventory_open() || m.items_ui.trade_open())
        return 640;
    return play_view_width(m.session.room().width, max_w);
}

namespace {

// Ist das Bild breiter als das Sichtfenster der Logik, gilt der breitere Ausschnitt, solange dieses Objekt lebt: zum
// Zeichnen und für die Maus, nie für die Takte.
class WideSwap {
public:
    WideSwap(GameSession& g, int width) : g_(g), on_(g.has_room() && width > g.viewport().width) {
        if (!on_) return;
        view_.width = width, view_.height = g.viewport().height;
        x_ = wide_scroll_x(g.scroll_x(), g.room().width, width), y_ = g.scroll_y();
        g_.swap_view(view_, x_, y_);
    }
    ~WideSwap() {
        if (on_) g_.swap_view(view_, x_, y_);
    }
    WideSwap(const WideSwap&) = delete;
    WideSwap& operator=(const WideSwap&) = delete;
    WideSwap(WideSwap&&) = delete;
    WideSwap& operator=(WideSwap&&) = delete;

private:
    GameSession& g_;
    bool on_;
    Viewport view_;
    int x_ = 0, y_ = 0;
};

// Im breiten Bild steht die Oberfläche mittig: die Maus in ihren Koordinaten, die Welt zählt ui_dx wieder dazu.
void center_ui(InputFrame& in) {
    in.ui_dx = std::max(0, in.output_w - 640) / 2;
    in.ui.mouse_x -= in.ui_dx;
}

}  // namespace

void GameView::set_menu_auto_close(bool on) {
    impl_->items_ui.set_auto_close(on);
}

void GameView::update(const InputFrame& frame, int ticks) {
    Impl& m = *impl_;
    GameSession& g = m.session;
    InputFrame in = frame;
    // Weltkarte offen: kein Takt (docs/module-handlung.md). Film aus einem Skript: die Logik steht von selbst.
    if (m.autopilot_on) g.story().take_map_request();  // die Karte hielte den Lauf an
    if (!m.guest && m.map_overlay.update(in, g)) return;
    std::unique_ptr<WideSwap> wide(new WideSwap(g, frame.output_w));
    center_ui(in);
    if (!m.guest && !m.items_ui.window_open()) story_click_zones(in, g);
    // Reihenfolge: Dialog zuerst (docs/module-dialoge.md), dann Gegenstände (Kreismenü, Inventar, Handel verbrauchen
    // die Eingabe; Klick auf Gegenstände im Raum), dann Porträts (Handbuch S. 6: Klick auf einen Helden), dann die
    // Welt.
    std::vector<Command> cmds;
    if (g.has_room() && !m.dialog_view.update(in.ui, g, cmds)) {
        const bool items_took = m.items_ui.update(in, g);
        const ui::PartyView pv = m.party(energy_always_);
        const ui::HudAction ha = items_took ? ui::HudAction() : m.hud.update(in.ui, pv);
        if (ha.kind != ui::HudAction::None) {
            cmds.push_back(Command::select_hero(ha.hero, ha.kind == ui::HudAction::AddHero || in.alt));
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
    if (m.guest) {  // the rest is up to the host, exchange shows it
        for (const Command& c : g.take_commands()) m.guest->order(c);
        return;
    }
    wide.reset();  // die Takte laufen mit dem Sichtfenster des Originals
    const bool alone = !m.host || !m.host->guests();
    if (m.items_ui.inventory_open() && alone) ticks = 0;  // Exe 0x4f4810: eigene Schleife, kein Spieltakt
    if (m.mods) m.mods->keys(frame.ui.key_pressed);
    m.tap.record(!alone);  // only what the logic plays, not the clicks of the host
    for (int i = 0; i < ticks; ++i) {
        if (m.autopilot_on && g.has_room()) m.autopilot.step(g);
        g.tick();
        if (m.mods) m.mods->after_tick();  // Lua-Ereignisse zwischen zwei Takten, nie mittendrin
    }
    m.tap.record(false);
    if (const CombatSystem* cs = g.combat()) m.dead_ticks = cs->party_dead() ? m.dead_ticks + ticks : 0;
    m.after_ticks();
}

void GameView::set_coop(coop::Host* host, coop::Guest* guest) {
    Impl& m = *impl_;
    m.host = host, m.guest = guest;
    if (guest)
        m.items_ui.set_remote([guest](const Command& c) { guest->order(c); });
    else
        m.items_ui.set_remote(nullptr);
}

void GameView::exchange(bool running) {
    Impl& m = *impl_;
    if (m.guest) return show_host();
    if (!m.host) return;
    const bool goes_on = running && !m.map_overlay.is_open();
    m.host->receive(&m.session, goes_on, now_seconds());
    m.host->send(m.session, m.tap.take(), goes_on, now_seconds());
}

void GameView::show_host() {
    Impl& m = *impl_;
    m.guest->update(now_seconds());
    const auto picture = m.guest->take_state();
    if (picture) {
        try {
            show_mirror(m.session, {picture->state.data(), picture->state.size()}, m.guest->player());
        } catch (const std::exception& e) {
            log_line("Koop: %s", e.what());
            m.guest->end(coop::Guest::End::Broken);
            return;
        }
        if (picture->new_game) {
            m.tap.stop_room_sounds();
            start_mirror_loops(m.session);
            reset_view();
        }
    }
    for (const coop::SoundEvent& e : m.guest->take_sounds()) coop::play_event(m.tap, e);
    if (picture) m.after_ticks();
}

bool GameView::take_pointer(int output_w, int& x, int& y) {
    if (!impl_->items_ui.take_pointer(x, y)) return false;
    x += std::max(0, output_w - 640) / 2;  // as in center_ui
    return true;
}

void GameView::follow() {
    Impl& m = *impl_;
    GameSession& g = m.session;
    if (g.has_room()) {
        ui::UiInput nobody;  // ohne Eingabe; was das Dialogfenster daraus befehlen will, verfällt
        nobody.time = double(g.ticks()) / kTicksPerSecond;
        std::vector<Command> dropped;
        m.dialog_view.update(nobody, g, dropped);
    }
    m.after_ticks();
}

namespace {

// Die Fenster sind für 640x480 gesetzt: in einem anderen Ausschnitt (draw_hd) waagrecht mittig und am unteren Rand.
// Bei 640x480 ändert sich nichts. draw zeichnet auf ein 640x480-Bild, das vorher den Ausschnitt darunter bekommt.
template <class Draw>
void draw_anchored(Surface& s, const Draw& draw) {
    const int dx = (s.width() - 640) / 2, dy = s.height() - 480;
    Surface t(640, 480);
    auto copy = [&](bool back) {
        for (int y = std::max(0, -dy); y < std::min(480, s.height() - dy); ++y)
            for (int x = std::max(0, -dx); x < std::min(640, s.width() - dx); ++x) {
                uint32_t& screen = s.pixels()[size_t(y + dy) * s.width() + x + dx];
                uint32_t& window = t.pixels()[size_t(y) * 640 + x];
                if (back)
                    screen = window;
                else
                    window = screen;
            }
    };
    copy(false);
    draw(t);
    copy(true);
}

// Effekte und Oberfläche: was sich von der reinen Szene (plain) unterscheidet, vergrößert über hd (ganzzahlig, ohne
// Filter). Ist plain leer (schwarz), kommt das ganze Bild low hinein.
void merge_changed(Surface& hd, const Surface& low, const Surface& plain) {
    std::vector<int> columns;
    columns.reserve(size_t(hd.width()));
    for (int column = 0; column < hd.width(); ++column) columns.push_back(column * low.width() / hd.width());
    for (int y = 0; y < hd.height(); ++y) {
        const size_t row = size_t(y * low.height() / hd.height()) * low.width();
        if (std::equal(low.pixels() + row, low.pixels() + row + low.width(), plain.pixels() + row)) continue;
        for (int column = 0; column < hd.width(); ++column) {
            const size_t i = row + size_t(columns[size_t(column)]);
            if (low.pixels()[i] != plain.pixels()[i]) hd.pixels()[size_t(y) * hd.width() + column] = low.pixels()[i];
        }
    }
}

}  // namespace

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
    const WideSwap wide(g, s.width());
    m.renderer->draw(s, g, &m.items_ui);
    m.items_ui.set_room_white(m.renderer->brightest());
    if (!overlay) return;
    const bool inventory = m.items_ui.inventory_open();
    if (!inventory) draw_combat_overlay(s, g);  // Lebensbalken über Gegnern im Kampf (app/game_combat.h)
    const ui::PartyView pv = m.party(energy_always_);
    const bool paused = m.guest && !m.guest->host_running();
    auto draw_ui = [&](Surface& ui) {
        if (!inventory && g.combat()) ui::draw_level_up(ui, m.assets, g.combat()->level_up_left());
        if (!inventory) m.hud.draw(ui, pv, in.ui.time);
        if (m.mods)
            draw_mod_texts(ui, m.assets, m.mods->texts());  // ui.text der Mods: über Szene und HUD, unter den Fenstern
        m.items_ui.draw(ui, g, pv);
        if (paused || g.waiting_exit() >= 0)
            draw_notice(ui, m.assets, m.assets.own(paused ? ui::Own::CoopPaused : ui::Own::CoopWaiting));
    };
    // Breitbild: die für 640x480 gesetzte Oberfläche mittig. Die 360 Zeilen der Aufnahme (draw_hd) bleiben, wie sie
    // sind, sonst fiele die Leiste oben heraus.
    if (s.width() > 640 && s.height() == 480)
        draw_anchored(s, draw_ui);
    else
        draw_ui(s);
    if (g.dialog().blocks_input() || g.dialog().hint())
        draw_anchored(s, [&](Surface& window) { m.dialog_view.draw(window, g); });
    m.draw_pointer(s, in);
}

int GameView::draw_hd(Surface& hd, const InputFrame& in) {
    Impl& m = *impl_;
    GameSession& g = m.session;
    hd.clear(0);
    if (!g.has_room()) return 0;
    const auto& room = g.room();
    const WideView size = wide_view(room.width, room.height);
    float x = 0, feet = -1, depth = 0;
    if (const Actor* hero = g.primary_actor()) room.projection.project(hero->position, x, feet, depth);
    const float want = float(wide_scroll_y(g.scroll_y(), room.height, size.height, feet));
    // Weich nachführen, im neuen Raum sofort.
    m.wide_y = m.wide_room == room.name ? m.wide_y + (want - m.wide_y) * 0.1f : want;
    m.wide_room = room.name;
    Viewport view;
    view.width = size.width, view.height = size.height;
    int sx = wide_scroll_x(g.scroll_x(), room.width, size.width);
    int sy = std::max(0, std::min(int(std::lround(m.wide_y)), room.height - size.height));
    Surface low(size.width, size.height), plain(size.width, size.height);
    g.swap_view(view, sx, sy);
    m.renderer->set_targets(&hd, &plain);
    draw(low, in);
    m.renderer->set_targets(nullptr, nullptr);
    g.swap_view(view, sx, sy);
    merge_changed(hd, low, plain);
    return size.width;
}

void GameView::draw_sharp(Surface& hd, int factor, const InputFrame& in) {
    const Impl& m = *impl_;
    const int w = hd.width() / factor, h = hd.height() / factor;
    Surface low(w, h), plain(w, h);
    m.renderer->set_targets(&hd, &plain);
    draw(low, in);
    const bool scene = m.renderer->hd_drawn();
    m.renderer->set_targets(nullptr, nullptr);
    if (scene)
        merge_changed(hd, low, plain);
    else {  // Weltkarte, kein Raum: das ganze Bild vergrößert
        hd.clear(0);
        merge_changed(hd, low, Surface(w, h));
    }
}

}  // namespace silver

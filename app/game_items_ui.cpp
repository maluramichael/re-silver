#include "game_items_ui.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "core/file.h"
#include "core/log.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/items_view.h"
#include "game/story.h"
#include "gamedata/game_database.h"
#include "gfx/model_draw.h"
#include "gfx/surface.h"
#include "scene/room_scene.h"
#include "ui/cursor.h"
#include "ui/font.h"

namespace silver {

using namespace silver::game;

struct GameItemsUi::ModelFile {
    std::vector<uint8_t> bytes;
    Model model;
};

namespace {

// Handelsfenster (eigene Lage; Handbuch S. 16 beschreibt nur Preis oben, Zahl unten rechts, Haken und Kreuz).
const ui::Rect kTradeFrame{70, 60, 500, 330};
constexpr int kTradeCols = 6, kTradeCell = 72, kTradeX = 100, kTradeY = 118;
const ui::Rect kTradeYes{kTradeFrame.x + kTradeFrame.w - 110, kTradeFrame.y + kTradeFrame.h - 46, 36, 32};
const ui::Rect kTradeNo{kTradeFrame.x + kTradeFrame.w - 62, kTradeFrame.y + kTradeFrame.h - 46, 36, 32};

ui::Rect trade_cell(int i) {
    return {kTradeX + (i % kTradeCols) * kTradeCell, kTradeY + (i / kTradeCols) * (kTradeCell + 8), kTradeCell,
            kTradeCell};
}

// Bildpunkt eines Raumpunkts im Ausgabebild (Ausgabe = Sicht, 640 x 480, wie app/game_view.cpp).
bool screen_of(const GameSession& g, const Vec3& p, int& x, int& y, float& depth) {
    float px = 0, py = 0;
    if (!g.room().projection.project(p, px, py, depth)) return false;
    x = int(std::lround(px)) - g.scroll_x();
    y = int(std::lround(py)) - g.scroll_y();
    return true;
}

// Knoten zum Anhängen: Wort 6 der Gegenstandstabelle (19 Waffen, 23 Bögen und Schilde; vermutet Anhängepunkt). Im
// Skelett der Helden (46 Knoten, alle gleich gebaut) sind 19 und 23 die beiden Hände, 39 und 41 Knoten ohne Netz
// an denselben Stellen (Erhebung über die Heldenmodelle, docs/module-gegenstaende.md).
int attach_node(const ItemInfo* i, const Model& m) {
    int n = i && i->hand_node > 0 ? i->hand_node : 19;
    if (n >= int(m.nodes.size())) n = int(m.nodes.size()) - 1;
    return n;
}

}  // namespace

GameItemsUi::GameItemsUi(const GameData& data, const ui::UiAssets& assets, ItemSystem& items)
    : data_(data), assets_(assets), items_(items), pie_(assets), inventory_(assets), hud_(assets) {}

GameItemsUi::~GameItemsUi() = default;

bool GameItemsUi::is_option(const std::string& a) {
    return a == "-item" || a == "-equip" || a == "-gold" || a == "-drop";
}

void GameItemsUi::apply_options(const std::vector<std::string>& args, GameSession& g) {
    const Actor* p = g.primary_actor();
    if (!p) return;
    const std::string hero = ItemSystem::hero_key(*p);
    for (size_t i = 0; i + 1 < args.size(); i += 2) {
        const int v = std::atoi(args[i + 1].c_str());
        if (args[i] == "-item")
            items_.give(hero, v);
        else if (args[i] == "-equip" && v == ItemSystem::kGolemScroll)
            items_.use(g, p->handle, items_.give(hero, v));  // read, not worn
        else if (args[i] == "-equip")
            items_.give(hero, v, 1, true);
        else if (args[i] == "-gold")
            items_.give(hero, ItemSystem::kGold, v);
        else if (args[i] == "-drop") {
            // Bodenpunkt in 250 Einheiten Abstand (erster mit Boden in ähnlicher Höhe, Reihenfolge fest).
            Vec3 spot = p->position;
            const float d = 250;
            const Vec3 tries[] = {{d, 0, 0}, {-d, 0, 0}, {0, 0, d}, {0, 0, -d}, {d, 0, d}, {-d, 0, -d}};
            for (const Vec3& o : tries) {
                FloorHit h = g.room().mesh.raycast(Vec3{p->position.x + o.x, p->position.y + 500, p->position.z + o.z},
                                                   Vec3{0, -1, 0});
                if (h.hit && std::fabs(h.point.y - p->position.y) < 40) {
                    spot = h.point;
                    break;
                }
            }
            items_.drop(g, items_.give(hero, v), spot);
        }
    }
    log_room(g);
}

std::string GameItemsUi::item_name(int type) const {
    const ItemInfo* i = items_.info(type);
    if (!i) return std::to_string(type);
    return !i->key.empty() && assets_.strings().has(i->key) ? assets_.strings().get(i->key) : i->model_name;
}

int GameItemsUi::current_hero(const GameSession& g) const {
    if (remote_) return g.primary();  // a guest carries his own things only
    const int n = int(g.own_heroes());
    if (n == 0) return 0;
    return ((current_ % n) + n) % n;
}

int32_t GameItemsUi::hero_handle(const GameSession& g, int index) const {
    if (index < 0 || size_t(index) >= g.party().size()) return 0;
    return g.party()[size_t(index)].handle;
}

void GameItemsUi::log_room(const GameSession& g) {
    if (!g.has_room()) return;
    for (const ItemInstance* it : items_.ground_items(g.room().name)) {
        int x = 0, y = 0;
        float d = 0;
        screen_of(g, it->pos, x, y, d);
        log_line("  Gegenstand %d %s am Boden bei %.0f %.0f %.0f, im Bild %d,%d", it->type,
                 items_.info(it->type) ? items_.info(it->type)->key.c_str() : "?", it->pos.x, it->pos.y, it->pos.z, x,
                 y);
    }
    for (const auto& kv : g.actors()) {
        const std::vector<const ItemInstance*> v = items_.actor_items(kv.first);
        if (v.empty()) continue;
        std::string list;
        for (const ItemInstance* it : v) list += " " + std::to_string(it->type) + (it->equipped ? "*" : "");
        log_line("  Figur %s trägt:%s", kv.second.id.c_str(), list.c_str());
    }
}

void GameItemsUi::open_trade(const GameSession& g, int32_t trader) {
    trade_ = items_.trade_request(g, trader);
    cart_.clear();
    pie_open_ = inventory_open_ = false;
    log_line("Handel mit %s: %zu Waren, %d Gold", trade_.trader_id.c_str(), trade_.offers.size(), trade_.gold);
}

void GameItemsUi::fill(const GameSession& g, ui::PartyView& pv) const {
    const int cur = (pie_open_ || inventory_open_) ? current_hero(g) : g.primary();
    fill_item_view(g, items_, cur, pv);
    if (!pie_open_) return;
    if (const ui::ItemView* it = pie_.hovered(pv)) {  // Exe 0x5053f0: marked item at the top right, with its name
        pv.picked_up = it->icon;
        pv.picked_up_name = assets_.strings().get(it->name_key);
    }
}

// ---------------------------------------------------------------------------------------------------------
// Eingabe

bool GameItemsUi::update(InputFrame& in, GameSession& g) {
    cursor_ = -1;
    hover_key_ = -1;
    if (!g.has_room()) return false;
    if (last_room_changes_ != g.room_changes()) {
        last_room_changes_ = g.room_changes();
        log_room(g);
        pie_open_ = inventory_open_ = false;
        trade_ = TradeRequest();
    }
    if (trade_.valid()) return update_trade(in, g);
    if (inventory_open_) return update_inventory(in, g);
    if (pie_open_) return update_pie(in, g);
    return update_world(in, g);
}

void GameItemsUi::play(GameSession& g, ui::PieSound sound) {
    if (sound != ui::PieSound::None) g.audio_sink().play_sound(0, 0, int32_t(sound), false, false, Vec3());
}

void GameItemsUi::submit(GameSession& g, const Command& c) const {
    if (remote_)
        remote_(c);
    else
        g.submit(c);
}

bool GameItemsUi::order(GameSession& g, int32_t hero, const Command& c) {
    if (!remote_) return items_.order(g, hero, c);
    remote_(c);
    return true;  // the host decides, the next state shows it
}

bool GameItemsUi::take_pointer(int& x, int& y) {
    if (!move_pointer_) return false;
    move_pointer_ = false;
    x = pie_.center_x(), y = pie_.center_y();
    return true;
}

bool GameItemsUi::update_pie(const InputFrame& in, GameSession& g) {
    cursor_ = ui::MouseCursor::Arrow;
    int shots = 0;
    if (shots_key(in.ui, keys_, shots)) submit(g, Command::set_shots(shots));  // also with the menu open (0x4f4d90)
    ui::PartyView pv;
    pv.heroes.resize(g.party().size());
    fill_item_view(g, items_, current_hero(g), pv);
    const ui::PieAction a = pie_.update(in.ui, pv);
    if (pie_.over_center()) cursor_ = ui::MouseCursor::Hero;
    ui::PieSound sound = a.sound;
    switch (a.kind) {
        case ui::PieAction::Close:
            pie_open_ = false;
            break;
        case ui::PieAction::CycleHero:
            current_ = current_hero(g) + 1;
            break;
        case ui::PieAction::OpenInventory:
            pie_open_ = false;
            inventory_open_ = true;
            break;
        case ui::PieAction::Use: {
            const int32_t h = hero_handle(g, current_hero(g));
            const ItemInstance* it = items_.state().find(a.item_id);
            const int type = it ? it->type : -1;
            const bool ok = order(g, h, Command::about_item(Command::Kind::UseItem, a.item_id));
            const Actor* who = g.actor(h);
            log_line("Kreismenü: %s benutzt %s: %s", who ? who->id.c_str() : "?", item_name(type).c_str(),
                     ok ? "ja" : "nichts geschieht");
            if (!ok) sound = ui::PieSound::Refused;
            if (ok && auto_close_) pie_open_ = false;
            break;
        }
        default:
            break;
    }
    play(g, sound);
    return true;
}

bool GameItemsUi::update_inventory(const InputFrame& in, GameSession& g) {
    cursor_ = ui::MouseCursor::Arrow;
    ui::PartyView pv;
    pv.heroes.resize(g.party().size());
    fill_item_view(g, items_, current_hero(g), pv);
    const int cell = inventory_.item_at(in.ui.mouse_x, in.ui.mouse_y, pv);
    // Eigene Bedienung (das Original zeigt hier nur): Druck auf einen Gegenstand merkt ihn; Loslassen am selben Ort
    // benutzt ihn (ausrüsten, essen), auf einem Porträt (erscheinen beim Ziehen oben links) gibt ihn dem Helden,
    // sonst oberhalb der Spalten legt ihn vor dem Helden ab.
    if (in.ui.left_pressed && cell >= 0) {
        drag_index_ = cell;
        drag_uid_ = pv.inventory[size_t(cell)].id;
        drag_x_ = drag_mx_ = in.ui.mouse_x;
        drag_y_ = drag_my_ = in.ui.mouse_y;
        dragging_ = false;
        return true;
    }
    if (drag_uid_) {
        drag_mx_ = in.ui.mouse_x, drag_my_ = in.ui.mouse_y;
        if (std::abs(drag_mx_ - drag_x_) > 6 || std::abs(drag_my_ - drag_y_) > 6) dragging_ = true;
        if (!in.ui.left_down || in.ui.left_released) {
            const int32_t uid = drag_uid_;
            drag_uid_ = 0;
            drag_index_ = -1;
            const int32_t me = hero_handle(g, current_hero(g));
            const ItemInstance* it = items_.state().find(uid);
            const int type = it ? it->type : -1;
            if (!dragging_) {
                const bool ok = order(g, me, Command::about_item(Command::Kind::UseItem, uid));
                log_line("Inventar: benutzt %s: %s", item_name(type).c_str(), ok ? "ja" : "nichts geschieht");
                return true;
            }
            for (int i = 0; i < int(g.party().size()); ++i) {
                if (!hud_.portrait_rect(i).contains(in.ui.mouse_x, in.ui.mouse_y)) continue;
                const Actor* to = g.actor(hero_handle(g, i));
                if (to && order(g, me, Command::about_item(Command::Kind::GiveItem, uid, to->handle)))
                    log_line("Inventar: %s an %s gegeben", item_name(type).c_str(), to->id.c_str());
                return true;
            }
            if (in.ui.mouse_y < ui::InventoryWindow::kItemsFrame.y &&
                order(g, me, Command::about_item(Command::Kind::DropItem, uid)))
                log_line("Inventar: %s abgelegt", item_name(type).c_str());
            return true;
        }
        return true;
    }
    const ui::InventoryAction a = inventory_.update(in.ui, pv);
    cursor_ = inventory_.cursor_kind();
    if (a.kind == ui::InventoryAction::OpenMap && !remote_) g.story().request_map();
    if (a.kind == ui::InventoryAction::Close || a.kind == ui::InventoryAction::OpenMap) inventory_open_ = false;
    if (a.kind == ui::InventoryAction::CycleHero) current_ = current_hero(g) + 1;
    return true;
}

bool GameItemsUi::update_trade(const InputFrame& in, GameSession& g) {
    cursor_ = ui::MouseCursor::Arrow;
    int spent = 0;
    for (int t : cart_) spent += items_.price(t);
    if (in.ui.key(ui::kKeyEscape) || (in.ui.left_pressed && kTradeNo.contains(in.ui.mouse_x, in.ui.mouse_y))) {
        log_line("Handel: abgebrochen, nichts gekauft");
        trade_ = TradeRequest();
        cart_.clear();
        return true;
    }
    if (in.ui.left_pressed && kTradeYes.contains(in.ui.mouse_x, in.ui.mouse_y)) {
        const Actor* p = g.primary_actor();
        const std::string hero = p ? ItemSystem::hero_key(*p) : std::string("david");
        int n = 0;
        for (int t : cart_) n += items_.buy(g, trade_.trader, t, hero) ? 1 : 0;
        log_line("Handel: %d Waren gekauft, %d Gold übrig", n, items_.state().gold);
        trade_ = TradeRequest();
        cart_.clear();
        return true;
    }
    if (in.ui.right_pressed && !cart_.empty()) {  // Handbuch S. 16: rechte Taste nimmt den Kauf zurück
        cart_.pop_back();
        return true;
    }
    if (in.ui.left_pressed) {
        for (size_t i = 0; i < trade_.offers.size(); ++i) {
            if (!trade_cell(int(i)).contains(in.ui.mouse_x, in.ui.mouse_y)) continue;
            const TradeOffer& o = trade_.offers[i];
            if (o.price > 0 && spent + o.price <= items_.state().gold) cart_.push_back(o.item);
        }
    }
    return true;
}

bool GameItemsUi::update_world(InputFrame& in, GameSession& g) {
    const ui::UiInput& u = in.ui;
    // Schnelltasten (Handbuch S. 14): 7 letzte Waffe, 8 letzte Magie, 9 letzte Fernwaffe in die Hand.
    if (const Actor* p = g.primary_actor()) {
        const std::pair<int, EquipSlot> keys[] = {{keys_[game::KeyAction::LastWeapon], EquipSlot::Weapon},
                                                  {keys_[game::KeyAction::LastMagic], EquipSlot::Orb},
                                                  {keys_[game::KeyAction::LastRanged], EquipSlot::Ranged}};
        for (const auto& k : keys)
            if (u.key(k.first)) order(g, p->handle, Command::about_item(Command::Kind::HoldSlot, int32_t(k.second)));
    }
    bool over_portrait = false;
    for (int i = 0; i < int(g.party().size()); ++i)
        over_portrait = over_portrait || hud_.portrait_rect(i).contains(u.mouse_x, u.mouse_y);
    if (u.right_pressed && !in.ctrl && !over_portrait) {  // Handbuch S. 10: rechte Taste öffnet das Kreismenü
        move_pointer_ = pie_.open(u.mouse_x, u.mouse_y);
        play(g, ui::PieSound::Open);
        pie_open_ = true;
        current_ = g.primary();
        return true;
    }
    int bx = 0, by = 0;
    output_to_background(g, in, u.mouse_x, u.mouse_y, bx, by);
    const float mx = float(bx), my = float(by);  // Hintergrundpixel
    // Gegenstand am Boden unter der Maus: Handzeiger (Handbuch S. 9).
    int32_t best = 0;
    float best_depth = 1e30f;
    for (const ItemInstance* it : items_.ground_items(g.room().name)) {
        float px = 0, py = 0, depth = 0;
        if (!g.room().projection.project(it->pos + Vec3{0, 20, 0}, px, py, depth)) continue;
        if (std::fabs(px - mx) <= 24 && std::fabs(py - my) <= 24 && depth < best_depth)
            best = it->uid, best_depth = depth;
    }
    int32_t chest = 0;
    if (!best) {
        for (const auto& kv : g.actors()) {
            const Actor& a = kv.second;
            if (a.hero || !a.prefix('b') || !items_.chest_closed(g, a.handle)) continue;
            float px = 0, py = 0, depth = 0;
            if (!g.room().projection.project(a.position + Vec3{0, 50, 0}, px, py, depth)) continue;
            if (std::fabs(px - mx) <= 40 && std::fabs(py - my) <= 45) chest = a.handle;
        }
    }
    const Actor* p = g.primary_actor();
    if (best) {
        cursor_ = ui::MouseCursor::Take;
        if (u.left_pressed && !in.ctrl && p) {
            const ItemInstance* it = items_.state().find(best);
            order(g, p->handle, Command::about_item(Command::Kind::PickUp, best));
            submit(g, Command::move_to(it->pos, false));
            log_line("Takt %lld: aufheben %s", (long long)g.ticks(), item_name(it->type).c_str());
            return true;
        }
        return false;
    }
    if (chest) {
        cursor_ = ui::MouseCursor::Take;          // Handbuch S. 9: auch über Truhen die Hand
        hover_key_ = items_.chest_key(g, chest);  // verschlossen: Schlüsselsymbol wie an Türen
        if (u.left_pressed && !in.ctrl && p) {
            if (order(g, p->handle, Command::about_item(Command::Kind::OpenChest, 0, chest))) {
                submit(g, Command::move_to(g.actor(chest)->position, false));
                log_line("Takt %lld: Truhe öffnen", (long long)g.ticks());
            }
            return true;
        }
        return false;
    }
    // Verschlossene Tür: Schlüsselsymbol; der Klick (Command::use_exit) schließt auf (Handbuch S. 9).
    const int e = exit_at(g, bx, by);
    if (e >= 0 && items_.exit_locked(g, e)) {
        const DoorKey* k = items_.lock_of(g, e);
        hover_key_ = k ? k->item : -1;
    }
    if (u.left_pressed && !in.ctrl && p)
        order(g, p->handle, Command::simple(Command::Kind::CancelPickUp));  // anderer Klick: Aufheben vergessen
    return false;
}

// ---------------------------------------------------------------------------------------------------------
// Darstellung

const Model* GameItemsUi::model(const std::string& rel) {
    auto it = models_.find(rel);
    if (it != models_.end()) return it->second ? &it->second->model : nullptr;
    std::unique_ptr<ModelFile> m(new ModelFile);
    try {
        m->bytes = read_file(data_.path(rel));
        m->model = parse_model({m->bytes.data(), m->bytes.size()});
    } catch (const std::exception& e) {
        log_line("Gegenstandsmodell %s: %s", rel.c_str(), e.what());
        m.reset();
    }
    const Model* r = m ? &m->model : nullptr;
    models_[rel] = std::move(m);
    return r;
}

const Animation* GameItemsUi::spin_anim() {
    if (spin_loaded_) return spin_.get();
    spin_loaded_ = true;
    try {
        std::vector<uint8_t> b = read_file(data_.path("chars/items/itemspin.anm"));
        spin_.reset(new Animation(parse_animation({b.data(), b.size()})));
    } catch (const std::exception& e) {
        log_line("itemspin.anm: %s", e.what());
    }
    return spin_.get();
}

void GameItemsUi::decorate(const GameSession& g, const Actor& a, SceneActor& sa) {
    if (!sa.model || a.look) return;  // the werewolf carries nothing
    std::vector<const ItemInstance*> held;
    if (a.hero) {
        const std::string hero = ItemSystem::hero_key(a);
        if (const ItemInstance* w = items_.in_hand(hero)) held.push_back(w);
        const ItemInstance* sh = items_.equipped(hero, EquipSlot::Shield);
        if (sh) held.push_back(sh);
    } else {
        for (const ItemInstance* it : items_.actor_items(a.handle))
            if (it->equipped && items_.slot_of(it->type) != EquipSlot::Count) held.push_back(it);
    }
    (void)g;
    for (const ItemInstance* it : held) {
        const ItemInfo* i = items_.info(it->type);
        if (!i || i->model.empty() || i->kind == ItemKind::MagicOrb) continue;
        const Model* m = model(i->model);
        if (!m) continue;
        SceneAttachment at;
        at.model = m;
        at.node = attach_node(i, *sa.model);
        sa.attachments.push_back(at);
    }
}

void GameItemsUi::add_ground(const GameSession& g, std::vector<SceneActor>& list) {
    if (!g.has_room()) return;
    const Animation* spin = spin_anim();
    for (const ItemInstance* it : items_.ground_items(g.room().name)) {
        const ItemInfo* i = items_.info(it->type);
        if (!i || i->model.empty()) continue;
        const Model* m = model(i->model);
        if (!m) continue;
        SceneActor sa;
        sa.model = m;
        sa.position = it->pos;
        // Am Boden dreht sich der Gegenstand: Wort 18 "itemspin" (chars/items/itemspin.anm, vermutet). Ohne
        // passende Spur dreht die Ansicht ihn selbst um die Hochachse.
        bool posed = false;
        if (spin && !spin->other_layout && spin->last_frame > 0) {
            const float f = float(g.ticks() % int64_t(spin->last_frame + 1));
            std::vector<AnimSample> s = sample_animation(*spin, m->nodes.size(), f);
            if (!s.empty() && s[0].has_rot) {
                sa.pose = model_anim_pose(*m, s);
                posed = true;
            }
        }
        if (!posed) {
            sa.pose = model_rest_pose(*m);
            sa.yaw_deg = float((g.ticks() * 9) % 360);
        }
        sa.shadow_diameter = 50;
        list.push_back(std::move(sa));
    }
}

void GameItemsUi::draw(Surface& s, const GameSession& g, const ui::PartyView& pv_in) {
    if (pie_open_ || inventory_open_) {
        ui::PartyView pv = pv_in;
        fill_item_view(g, items_, current_hero(g), pv);
        if (pie_open_) pie_.draw(s, pv);
        if (inventory_open_) {
            inventory_.draw(s, pv, room_white_);
            if (drag_uid_ && dragging_) {
                for (int i = 0; i < int(pv.heroes.size()); ++i) {  // Ziele zum Abgeben
                    const ui::Rect r = hud_.portrait_rect(i);
                    assets_.sprites("c_ports").draw(s, assets_.palette(), pv.heroes[size_t(i)].portrait,
                                                    r.x + r.w / 2 - 1, r.y + r.h / 2 - 1);
                }
                for (const ui::ItemView& v : pv.inventory)
                    if (v.id == drag_uid_ && v.icon.valid())
                        assets_.sprites(v.icon.sheet).draw(s, assets_.palette(), v.icon.frame, drag_mx_, drag_my_);
            }
        }
    }
    if (trade_.valid()) draw_trade(s, g);
}

void GameItemsUi::draw_trade(Surface& s, const GameSession& g) const {
    (void)g;
    const Palette& pal = assets_.palette();
    const ui::Font& big = assets_.font("font");
    const ui::Font& sys = assets_.font("systfont");
    const ui::Font& small = assets_.font("smalfont");
    const Palette& gold = assets_.text_palette(ui::TextColor::Brown);
    const Palette& grey = assets_.text_palette(ui::TextColor::Grey);
    ui::shade_rect(s, ui::Rect{0, 0, s.width(), s.height()}, 0, 100);
    ui::shade_rect(s, kTradeFrame, 0x1b140a, 215);
    ui::frame_rect(s, kTradeFrame, pal.color(47), 2);
    const std::string title = trade_.trader_id;
    big.draw(s, gold, kTradeFrame.x + (kTradeFrame.w - big.text_width(title)) / 2, kTradeFrame.y + 12, title);
    int spent = 0;
    std::map<int, int> in_cart;
    for (int t : cart_) spent += items_.price(t), in_cart[t] += 1;
    for (size_t i = 0; i < trade_.offers.size(); ++i) {
        const TradeOffer& o = trade_.offers[i];
        const ui::Rect c = trade_cell(int(i));
        ui::shade_rect(s, ui::Rect{c.x + 2, c.y + 12, c.w - 4, c.h - 12}, in_cart.count(o.item) ? 0x306020 : 0, 80);
        const ItemInfo* info = items_.info(o.item);
        if (info && !info->icon.sheet.empty())
            assets_.sprites(info->icon.sheet).draw(s, pal, info->icon.frame, c.x + c.w / 2, c.y + 12 + (c.h - 12) / 2);
        const std::string price = std::to_string(o.price);  // Handbuch S. 16: Preis über dem Gegenstand
        sys.draw(s, gold, c.x + (c.w - sys.text_width(price)) / 2, c.y - 4, price);
        const std::string owned = std::to_string(o.owned + (in_cart.count(o.item) ? in_cart[o.item] : 0));
        small.draw(s, pal, c.right() - 6 - small.text_width(owned), c.bottom() - 12, owned);  // so viele hat man
    }
    const int by = kTradeFrame.bottom() - 40;
    assets_.sprites("c_items").draw(s, pal, 2, kTradeFrame.x + 30, by + 10);
    sys.draw(s, grey, kTradeFrame.x + 52, by,
             assets_.strings().get("GOLD") + "  " + std::to_string(items_.state().gold - spent));
    big.draw_glyph(s, pal, 4, kTradeYes.x + kTradeYes.w / 2, kTradeYes.y + kTradeYes.h / 2);  // Haken: kaufen
    big.draw_glyph(s, pal, 3, kTradeNo.x + kTradeNo.w / 2, kTradeNo.y + kTradeNo.h / 2);      // Kreuz: gehen
}

void GameItemsUi::draw_cursor(Surface& s, int mx, int my) const {
    if (hover_key_ < 0) return;
    const ItemInfo* i = items_.info(hover_key_);
    if (i && !i->icon.sheet.empty())
        assets_.sprites(i->icon.sheet).draw(s, assets_.palette(), i->icon.frame, mx + 18, my + 18);
}

}  // namespace silver

#include "game_combat.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "assets/model.h"
#include "core/log.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "gfx/surface.h"

namespace silver {

using namespace silver::game;

namespace {
bool side_is_neutral(const CombatSystem& cs, const Actor& a) {
    return cs.side(a.handle) == Side::Neutral;
}
constexpr size_t kHumanNodes = 46;  // the skeleton whose nodes 19 and 23 are the hands
}  // namespace

int attach_node(const ItemInfo* item, size_t node_count) {
    const int node = item && item->hand_node > 0 ? item->hand_node : 19;
    return std::min(node, int(node_count) - 1);
}

void combat_attachments(const GameSession& g, const Actor& a, size_t node_count,
                        const std::function<const Model*(const std::string&)>& load,
                        std::vector<SceneAttachment>& out) {
    const CombatSystem* cs = g.combat();
    if (!cs) return;
    if (const ItemInfo* w = cs->weapon_item(a.handle)) {
        if (!w->model.empty() && node_count >= kHumanNodes)
            if (const Model* m = load(w->model)) out.push_back({m, attach_node(w, node_count), Mat4()});
    }
    if (const ItemInfo* sh = cs->shield_item(a.handle)) {
        if (!sh->model.empty() && node_count >= kHumanNodes)
            if (const Model* m = load(sh->model)) out.push_back({m, attach_node(sh, node_count), Mat4()});
    }
}

void draw_combat_overlay(Surface& s, const GameSession& g) {
    const CombatSystem* cs = g.combat();
    if (!cs || !g.has_room()) return;
    const CameraProjection& proj = g.room().projection;
    for (const auto& kv : g.actors()) {
        const Actor& a = kv.second;
        if (a.hero || a.dead || a.gone || !a.set || a.set->model.empty() || a.hp_max <= 0) continue;
        const Fighter* f = cs->fighter(a.handle);
        if (!f) continue;
        const bool fighting = a.engaged || f->forced || a.hp < a.hp_max;
        if (!fighting || side_is_neutral(*cs, a)) continue;
        const float h = a.set->info && a.set->info->height > 0 ? a.set->info->height : 230.0f;
        float x = 0, y = 0, d = 0;
        if (!proj.project(a.position + Vec3{0, h + 25, 0}, x, y, d)) continue;
        const int bx = int(x) - g.scroll_x() - 20, by = int(y) - g.scroll_y();
        const int w = 40 * std::max(0, a.hp) / std::max(1, a.hp_max);
        s.fill_rect(bx - 1, by - 1, 42, 6, 0x000000);
        s.fill_rect(bx, by, 40, 4, 0x501010);
        // Farbe wie die Heldenbalken (Handbuch S. 8): grün bei voller Gesundheit, rot schwer verletzt.
        const int pct = 100 * std::max(0, a.hp) / std::max(1, a.hp_max);
        const uint32_t c = pct > 60 ? 0x30c030 : pct > 30 ? 0xd0c020 : 0xd03020;
        if (w > 0) s.fill_rect(bx, by, w, 4, c);
    }
}

void install_combat_signals(GameSession& g, bool* party_dead) {
    CombatSystem* cs = g.combat();
    if (!cs) return;
    cs->on_hero_died = [&g](int32_t hero) {
        const Actor* a = g.actor(hero);
        log_line("Kampf: Held %s ist gefallen", a ? a->id.c_str() : "?");
    };
    cs->on_party_dead = [party_dead]() {
        log_line("Kampf: alle Helden tot, Spiel vorbei");
        if (party_dead) *party_dead = true;
    };
}

namespace {
std::string lower(std::string v) {
    for (char& c : v) c = char(std::tolower(static_cast<unsigned char>(c)));
    return v;
}
}  // namespace

// Ereignisnamen kommen in der Schreibung der ENG ("S_DVDHUR", "SYSTEM"), verglichen wird klein.
void CombatBot::dialog_started(const std::string& event, const std::string& trigger, const std::string& /*topic*/) {
    const std::string e = lower(event);
    if (e == "system")
        pending_ = lower(trigger);
    else if (e == "s_dvdhur")
        talked_ = true;
}

void CombatBot::update(GameSession& g, std::vector<Command>& out) {
    const Actor* d = g.primary_actor();
    CombatSystem* cs = g.combat();
    if (!d || !cs || !g.has_room()) return;
    const int64_t now = g.ticks();
    // Echte Dialoge (DialogRunner): jede Zeile nach einer Lesezeit weiterklicken, Fragen mit Ja beantworten. Solange
    // ein Dialog die Eingabe sperrt, nimmt der Kern keine Handlung an.
    const DialogRunner& dlg = g.dialog();
    if (dlg.phase() == DialogPhase::Line && now - dlg.line_start() >= kReadTicks)
        out.push_back(Command::simple(Command::Kind::DialogNext));
    else if (dlg.phase() == DialogPhase::Question)
        out.push_back(Command::dialog_answer(true));
    if (dlg.blocks_input()) return;
    if (g.room().name != room_) room_ = g.room().name, entered_at_ = now;
    const std::string house = "verdante/davhouse";
    // act1: nach dem Gespräch ins Haus (Ausgang 2), dort gleich wieder hinaus (Ausgang 0).
    if (room_ == house && talked_ && g.vars().scene_field(house, GameVars::kRoomState) == 1) {
        if (!talked_at_) talked_at_ = now;
        if (now == talked_at_ + 40) out.push_back(Command::use_exit(2, true));
        return;
    }
    // Nach dem Übungskampf (room_state 3, Ausgang 0 offen): hinaus nach barabott.
    if (room_ == house && g.vars().scene_field(house, GameVars::kRoomState) == 3) {
        if (!done_at_) done_at_ = now;
        if (now == done_at_ + 60) out.push_back(Command::use_exit(0, false));
        return;
    }
    if (room_ == "verdante/davinner" && talked_) {
        // Im Haus holt David sein Schwert: Kurzschwert (16) und Holzschild (48) aus dem Rucksack ausrüsten
        // (Kreismenü, Handbuch S. 10); davhouse act2 prüft get_char_item_if_equiped(HDAVID, 16).
        if (items_ && now == entered_at_ + 5) {
            // davhouse act1 nimmt beim Verlassen das Kurzschwert aus dem Rucksack (_on_exit, room_state 1:
            // remove_item_from_pie(create_item(16))); wie David es in davinner zurückbekommt (Truhe,
            // global_inventory_p), bildet der Gegenstände-Baustein noch nicht nach (offen). Der Autopilot gibt es ihm
            // dann selbst.
            const std::string key = ItemSystem::hero_key(*d);
            bool has_sword = false;
            for (const ItemInstance* it : items_->hero_items(key)) has_sword = has_sword || it->type == 16;
            if (!has_sword) {
                items_->give(key, 16);
                log_line("Autopilot: Kurzschwert fehlt im Rucksack, gegeben");
            }
            for (const ItemInstance* it : items_->hero_items(ItemSystem::hero_key(*d)))
                if ((it->type == 16 || it->type == 48) && !it->equipped) {
                    const bool ok = items_->equip(ItemSystem::hero_key(*d), it->uid);
                    log_line("Autopilot: Gegenstand %d ausrüsten: %s", it->type, ok ? "ja" : "nein");
                }
        }
        if (now == entered_at_ + 20) out.push_back(Command::use_exit(0, true));
        return;
    }
    const Fighter* f = cs->fighter(d->handle);
    if (!f) return;
    if (!pending_.empty() && f->phase == Phase::Idle) {
        Command::Action a = Command::Action::None;
        if (pending_ == "attack")
            a = Command::Action::Slash;
        else if (pending_ == "lunge")
            a = Command::Action::Lunge;
        else if (pending_ == "swipe_r")
            a = Command::Action::SwipeRight;
        else if (pending_ == "swipe_l")
            a = Command::Action::SwipeLeft;
        else if (pending_ == "turn")
            a = Command::Action::Backslash;
        else if (pending_ == "dodge")
            a = Command::Action::Dodge;
        else if (pending_ == "shield")
            shield_ = 20;
        if (a != Command::Action::None) out.push_back(Command::act(a, 0));
        pending_.clear();
    }
    if (shield_ > 0) {
        out.push_back(Command::act(Command::Action::Shield, 0));
        --shield_;
    }
    const int32_t foe = cs->nearest_hostile(d->handle, 3000, 0);
    // In Zwischenszenen (Eingabesystem 2) greift der Autopilot nicht an (wie ein Spieler, der zusieht).
    if (foe && pending_.empty() && f->phase == Phase::Idle && now % 4 == 0 && g.input_system() != 2)
        out.push_back(Command::act(Command::Action::Slash, foe));
}

std::string combat_summary(const GameSession& g) {
    const CombatSystem* cs = g.combat();
    if (!cs) return "Kampf: kein CombatSystem";
    int swings = 0, hits = 0, blocked = 0, dodged = 0, deaths = 0, damage = 0;
    for (const CombatEvent& e : cs->events()) {
        switch (e.kind) {
            case CombatEvent::Swing:
                ++swings;
                break;
            case CombatEvent::Hit:
                ++hits, damage += e.damage;
                break;
            case CombatEvent::Blocked:
            case CombatEvent::Parried:
                ++blocked;
                break;
            case CombatEvent::Dodged:
                ++dodged;
                break;
            case CombatEvent::Death:
                ++deaths;
                break;
            default:
                break;
        }
    }
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "Kampf: %d Angriffe, %d Treffer (%d Schaden), %d abgewehrt, %d ausgewichen, %d Tote%s", swings, hits,
                  damage, blocked, dodged, deaths, cs->party_dead() ? ", Gruppe tot" : "");
    return buf;
}

}  // namespace silver

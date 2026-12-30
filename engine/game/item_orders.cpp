// Orders of the players about items (game/command.h, UseItem to CancelPickUp): the inventory view calls them directly,
// in co-op the host gets them from a guest and trusts nothing in them (docs/coop.md).
#include <cmath>

#include "core/log.h"
#include "game/command.h"
#include "game/game_session.h"
#include "game/items_system.h"

namespace silver::game {

namespace {

float dist_xz_hypot(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

void stop_walking(GameSession& s, int32_t hero) {
    if (Actor* a = s.mutable_actor(hero)) {
        a->path.clear();
        a->path_index = 0;
    }
}

}  // namespace

bool ItemSystem::order(GameSession& s, int32_t hero, const Command& c) {
    const Actor* a = s.actor(hero);
    if (!a || !s.has_room()) return false;
    const std::string key = hero_key(*a);
    const ItemInstance* it = state_.find(c.item);
    // A guest has only his own bag, the host may exchange things between his heroes.
    const bool his = it && it->place == ItemPlace::Hero && (!a->player || it->owner == key);
    const bool stays_on = it && it->equipped && it->type == kLycanAmulet;  // until it is empty
    switch (c.kind) {
        case Command::Kind::UseItem:
            return his && use(s, hero, c.item);
        case Command::Kind::GiveItem: {
            const Actor* to = is_party_hero(s, c.target_actor) ? s.actor(c.target_actor) : nullptr;
            return his && !stays_on && to && transfer(c.item, hero_key(*to));
        }
        case Command::Kind::DropItem:
            return his && !stays_on && drop(s, c.item, a->position + Vec3{0, 0, 60}) != 0;
        case Command::Kind::HoldSlot:
            if (c.item < 0 || c.item >= int32_t(EquipSlot::Count) || hero_transformed(s, *a)) return false;
            if (!equipped(key, EquipSlot(c.item))) return false;
            state_.active[key] = int(c.item);
            return true;
        case Command::Kind::PickUp:
            if (!it || it->place != ItemPlace::Ground) return false;
            request_pickup(s, hero, c.item);
            return true;
        case Command::Kind::OpenChest:
            return request_loot(s, hero, c.target_actor);
        case Command::Kind::CancelPickUp:
            cancel_pickup(hero);
            return true;
        default:
            return false;
    }
}

void ItemSystem::hand_over(const std::string& from, const std::string& to) {
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Hero || it.owner != from) continue;
        it.equipped = false;
        add_to_hero(it, to);
    }
    state_.active.erase(from);
}

int32_t ItemSystem::pending_pickup(int32_t hero_actor) const {
    const auto it = pending_.find(hero_actor);
    return it == pending_.end() ? 0 : it->second.item;
}

bool ItemSystem::request_loot(GameSession& s, int32_t hero_actor, int32_t chest) {
    cancel_pickup(hero_actor);
    if (!may_open(s, hero_actor, chest)) return false;
    pending_[hero_actor].chest = chest;
    return true;
}

void ItemSystem::request_pickup(GameSession& s, int32_t hero_actor, int32_t uid) {
    // Belegt (0x49a4e0, 0x498e70): auch der Klick auf einen Gegenstand setzt clicked_character (0x6d39ec), anders als
    // CLICKED_DOOR bleibt es stehen. winter/ice_tomb holt die Kugel des Eises erst nach diesem Klick herab.
    s.vars().set_global(GameVars::kClickedCharacter, uid);
    pending_[hero_actor] = Errand{uid, 0};
}

// Aufheben und Öffnen nach dem Hinlaufen.
void ItemSystem::run_errands(GameSession& s) {
    const std::map<int32_t, Errand> errands = pending_;  // pick_up and loot change the list
    for (const auto& kv : errands) run_errand(s, kv.first, kv.second);
}

void ItemSystem::run_errand(GameSession& s, int32_t hero, Errand errand) {
    const Actor* a = s.actor(hero);
    const ItemInstance* it = state_.find(errand.item);
    const Actor* chest = s.actor(errand.chest);
    const bool item_there = it && it->place == ItemPlace::Ground && it->room == s.room().name;
    if (!a || (errand.item ? !item_there : !chest)) {
        cancel_pickup(hero);
        return;
    }
    const float reach = errand.item ? kPickupReach : kPickupReach + 80;  // Truhen sind breiter (eigene Wahl)
    if (dist_xz_hypot(a->position, errand.item ? it->pos : chest->position) <= reach) {
        stop_walking(s, hero);
        if (errand.item)
            pick_up(s, hero, errand.item);
        else
            loot(s, hero, errand.chest);
    } else if (!a->moving()) {
        cancel_pickup(hero);  // steht, aber nicht angekommen (Weg versperrt)
    }
}

}  // namespace silver::game

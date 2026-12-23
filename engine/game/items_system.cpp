#include "game/items_system.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "game/animation_set.h"
#include "game/char_history.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "game/magic_items.h"
#include "game/werewolf.h"
#include "gamedata/game_database.h"
#include "gamedata/rules.h"
#include "script/game_vars.h"

namespace silver::game {

namespace {

constexpr bool kLoop = false, kPlaced = true;  // of play_sound
constexpr int kMaxGolemLevel = 3;

int percent_per_shot(const ItemInfo& weapon) {
    return std::max(1, int(std::lround(weapon.drain_per_tick * 100)));
}

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

uint32_t global_var(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

// Mengenargument von add_item_to_char (drittes) und put_item_in_position (viertes): beim Gold steht die Menge im
// hohen Halbwort, das niedrige ist 0x0201 (belegt: 47 Aufrufe mit 5, 15, 25, 50, 100, 125, 200, 300 Gold,
// docs/module-gegenstaende.md). Sonst 0 oder 1.
int amount_of(int32_t packed) {
    const int hi = int((uint32_t(packed) >> 16) & 0xffff);
    return hi > 0 ? hi : 1;
}

}  // namespace

ItemSystem::ItemSystem(const GameDatabase& db, ItemsData data) : db_(db), data_(std::move(data)) {}

// ---------------------------------------------------------------------------------------------------------
// Abfragen

const ItemInfo* ItemSystem::info(int type) const {
    return db_.item(type);
}

std::string ItemSystem::hero_key_of(const std::string& id) {
    std::string s = lower_ascii(id);
    if (s.size() > 1 && std::strchr("hnfbi", s[0])) s.erase(0, 1);
    while (!s.empty() && !std::isalpha(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string ItemSystem::hero_key(const Actor& a) {
    if (a.set && !a.set->folder.empty()) return a.set->folder;
    return hero_key_of(a.id);
}

EquipSlot ItemSystem::slot_of(int type) const {
    const ItemInfo* it = info(type);
    if (!it) return EquipSlot::Count;
    if (it->type == kMagicWeaponType) return EquipSlot::Weapon;  // slot 0xf0 of the original, also the hammer 100
    switch (it->category) {
        case 2:
            return EquipSlot::Orb;
        case 3:
            return EquipSlot::Ranged;
        case 4:
            // The scroll is not worn (0x50fca0).
            return type == kGolemScroll ? EquipSlot::Count : EquipSlot::Magic;
        case 6:
            return EquipSlot::Shield;
        case 7:
            return EquipSlot::Weapon;
        case 8:
            return EquipSlot::Special;
        default:
            break;
    }
    if (it->kind == ItemKind::Vial) return EquipSlot::Ranged;        // Handbuch S. 16: Phiolen ausrüsten, werfen
    if (it->kind == ItemKind::HandWeapon) return EquipSlot::Weapon;  // Gegnerwaffen (rapier, cutlass, ...)
    if (it->kind == ItemKind::Shield) return EquipSlot::Shield;      // nemshld
    // Fackel, Horn, Ventil, Teddy: die Exe wählt den Platz nach Wort 5 (0x513ab0), 3 ist die Waffenhand.
    // haven/h_cavext fragt, ob David die Fackel ausgerüstet hat.
    if (it->kind == ItemKind::Story && it->hands == 3) return EquipSlot::Weapon;
    return EquipSlot::Count;
}

bool ItemSystem::two_handed(int type) const {
    const ItemInfo* it = info(type);
    return it && it->hands == 2;
}

bool ItemSystem::stacks(int type) const {
    const ItemInfo* it = info(type);
    if (!it) return false;
    return it->kind == ItemKind::Food || it->kind == ItemKind::Potion || it->kind == ItemKind::Vial ||
           type == kMagicOrb;
}

int ItemSystem::price(int type) const {
    const ItemInfo* it = info(type);
    return it ? it->raw[3] : 0;
}

std::vector<const ItemInstance*> ItemSystem::hero_items(const std::string& hero) const {
    std::vector<const ItemInstance*> out;
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Hero && it.owner == hero) out.push_back(&it);
    return out;
}

std::vector<const ItemInstance*> ItemSystem::party_items(const GameSession& s) const {
    std::vector<const ItemInstance*> out;
    for (const PartyMember& m : s.party()) {
        const Actor* a = s.actor(m.handle);
        if (!a) continue;
        for (const ItemInstance* it : hero_items(hero_key(*a))) out.push_back(it);
    }
    return out;
}

std::vector<const ItemInstance*> ItemSystem::actor_items(int32_t actor) const {
    std::vector<const ItemInstance*> out;
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Actor && it.actor == actor) out.push_back(&it);
    return out;
}

std::vector<const ItemInstance*> ItemSystem::ground_items(const std::string& room) const {
    std::vector<const ItemInstance*> out;
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Ground && it.room == room) out.push_back(&it);
    return out;
}

const ItemInstance* ItemSystem::equipped(const std::string& hero, EquipSlot slot) const {
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Hero && it.owner == hero && it.equipped && slot_of(it.type) == slot) return &it;
    return nullptr;
}

const ItemInstance* ItemSystem::in_hand(const std::string& hero) const {
    auto a = state_.active.find(hero);
    if (a != state_.active.end() && EquipSlot(a->second) != EquipSlot::Magic)  // older saves: a ring is not in the hand
        if (const ItemInstance* it = equipped(hero, EquipSlot(a->second))) return it;
    return equipped(hero, EquipSlot::Weapon);
}

bool ItemSystem::is_party_hero(const GameSession& s, int32_t handle) const {
    for (const PartyMember& m : s.party())
        if (m.handle == handle) return true;
    return false;
}

bool ItemSystem::actor_orb(int32_t actor, int& orb, int& level) const {
    const ItemInstance* found = nullptr;
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Actor && it.actor == actor && it.type >= 0 && it.type < kOrbCount &&
            (!found || it.equipped))
            found = &it;
    if (!found) return false;
    orb = found->type;
    level = found->level - 1;
    return true;
}

bool ItemSystem::hero_equipment(const GameSession& s, const Actor& hero, HeroEquipment& out) const {
    if (!hero.hero || !is_party_hero(s, hero.handle)) return false;
    const std::string key = hero_key(hero);
    // Ein Held mit leerem Rucksack (etwa ein Gefährte, dem noch nichts gegeben wurde) kämpft mit seiner Grundwaffe
    // aus dem Figurenskript (fn_84), bis er etwas trägt (eigene Regel, docs/module-kampf.md).
    bool any = false;
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Hero && it.owner == key) any = true;
    if (!any) return false;
    if (const ItemInstance* w = equipped(key, EquipSlot::Weapon)) out.weapon = w->type;
    if (const ItemInstance* r = equipped(key, EquipSlot::Ranged)) out.ranged = r->type;
    if (const ItemInstance* sh = equipped(key, EquipSlot::Shield)) {
        out.shield = sh->type;
        out.shield_strength = sh->strength;
    }
    return true;
}

bool ItemSystem::transformed(const std::string& hero) const {
    const ItemInstance* it = equipped(hero, EquipSlot::Magic);
    return it && it->type == kLycanAmulet;
}

bool ItemSystem::hero_transformed(const GameSession& s, const Actor& hero) const {
    if (!is_party_hero(s, hero.handle)) return false;
    return transformed(hero_key(hero)) || werewolf::phase(s, hero) != werewolf::Phase::Human;
}

bool ItemSystem::hero_changing(const GameSession& s, const Actor& hero) const {
    return is_party_hero(s, hero.handle) && werewolf::changing(s, hero);
}

// Own rule: the wolf has no animation for falling, so the hero turns back first and the amulet comes off.
void ItemSystem::hero_falls(GameSession& s, Actor& hero) {
    const std::string key = hero_key(hero);
    for (ItemInstance& it : state_.items)
        if (it.type == kLycanAmulet && it.place == ItemPlace::Hero && it.owner == key) it.equipped = false;
    werewolf::end(s, hero);
}

// Flag 0x400 of the charge record (golem and amulet): only with a full charge (0x4f2070).
bool ItemSystem::ready(const ItemInstance& it) const {
    const ItemInfo* i = info(it.type);
    return it.equipped || it.charge >= 100 || !i || !(i->charge_flags & ItemInfo::kChargeWhole);
}

ItemSink::WeaponCharge ItemSystem::weapon_charge(const GameSession& s, const Actor& hero) const {
    const ItemInstance* it = is_party_hero(s, hero.handle) ? in_hand(hero_key(hero)) : nullptr;
    const ItemInfo* i = it ? info(it->type) : nullptr;
    if (!i || i->type != kMagicWeaponType) return WeaponCharge::None;
    return it->charge >= percent_per_shot(*i) ? WeaponCharge::Ready : WeaponCharge::Empty;
}

void ItemSystem::shot_charge(GameSession& s, const Actor& hero, int item, ShotCharge what) {
    ItemInstance* it = is_party_hero(s, hero.handle) ? hero_item_of_type(hero_key(hero), item, false) : nullptr;
    if (!it || !info(item)) return;
    const int cost = percent_per_shot(*info(item));
    it->charge = std::max(0, std::min(100, it->charge + (what == ShotCharge::Take ? -cost : cost)));
}

// The whole charge for one golem, by the level of the scroll (0x50fca0).
bool ItemSystem::read_golem_scroll(GameSession& s, const Actor& hero, ItemInstance& it) {
    const int level = std::max(1, std::min(kMaxGolemLevel, it.level));
    if (!magic_items::summon_golem(s, hero, db_.golem_levels[level - 1])) return false;
    it.charge = 0;
    return true;
}

void ItemSystem::shield_worn(GameSession& s, const Actor& hero, int strength) {
    (void)s;
    const std::string key = hero_key(hero);
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Hero || it.owner != key || !it.equipped || slot_of(it.type) != EquipSlot::Shield)
            continue;
        it.strength = std::max(0, strength);
        // Handbuch S. 11: ein Schild ohne Stärke zerbricht; er verschwindet aus dem Rucksack (eigene Regel).
        if (it.strength <= 0) consume_one(it);
        return;
    }
}

bool ItemSystem::party_has(const GameSession& s, int type) const {
    return party_count(s, type) > 0;
}

int ItemSystem::party_count(const GameSession& s, int type) const {
    int n = 0;
    for (const ItemInstance* it : party_items(s))
        if (it->type == type) n += std::max(1, it->count);
    return n;
}

ItemInstance* ItemSystem::hero_item_of_type(const std::string& hero, int type, bool equipped_only) {
    for (ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Hero && it.owner == hero && it.type == type && (!equipped_only || it.equipped))
            return &it;
    return nullptr;
}

ItemInstance* ItemSystem::party_item_of_type(const GameSession& s, int type) {
    for (const PartyMember& m : s.party()) {
        const Actor* a = s.actor(m.handle);
        if (!a) continue;
        if (ItemInstance* it = hero_item_of_type(hero_key(*a), type, false)) return it;
    }
    return nullptr;
}

ItemInstance* ItemSystem::ground_item_of_type(const std::string& room, int type) {
    for (ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Ground && it.room == room && it.type == type) return &it;
    return nullptr;
}

std::string ItemSystem::taken_key(const std::string& room, int type, const Vec3& pos) const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "#%d#%d,%d,%d", type, int(std::lround(pos.x)), int(std::lround(pos.y)),
                  int(std::lround(pos.z)));
    return room + buf;
}

std::string ItemSystem::lock_room_key(const std::string& room, int exit) const {
    return lower_ascii(room) + "#" + std::to_string(exit);
}

// ---------------------------------------------------------------------------------------------------------
// Handlungen

void ItemSystem::new_game() {
    state_ = ItemsState();
    pending_uid_ = pending_actor_ = 0;
    last_room_changes_ = -1;
    actor_pos_.clear();
}

ItemInstance& ItemSystem::make(int type, int count) {
    ItemInstance it;
    it.uid = kItemBase + state_.next_uid++;
    it.type = type;
    it.count = std::max(1, count);
    if (const ItemInfo* i = info(type)) {
        if (i->kind == ItemKind::Shield) it.strength = i->value_a;
    }
    state_.items.push_back(it);
    return state_.items.back();
}

ItemInstance* ItemSystem::golem_scroll() {
    for (ItemInstance& it : state_.items)
        if (it.type == kGolemScroll && it.place == ItemPlace::Hero) return &it;
    return nullptr;
}

void ItemSystem::add_to_hero(ItemInstance& it, const std::string& hero) {
    if (stacks(it.type)) {
        for (ItemInstance& o : state_.items) {
            if (&o == &it || o.place != ItemPlace::Hero || o.owner != hero || o.type != it.type) continue;
            o.count += std::max(1, it.count);
            it.place = ItemPlace::Gone;
            it.count = 0;
            return;
        }
    }
    if (it.type == kGolemScroll && it.place != ItemPlace::Hero)
        if (ItemInstance* have = golem_scroll()) {
            have->level = std::min(kMaxGolemLevel, have->level + 1);
            it.place = ItemPlace::Gone;
            return;
        }
    it.place = ItemPlace::Hero;
    it.owner = hero;
    it.actor = 0;
    it.room.clear();
    it.equipped = false;
}

int32_t ItemSystem::give(const std::string& hero, int type, int count, bool equip_now) {
    if (!info(type)) return 0;
    count = std::max(1, count);
    // Gold und Köcher gehen in den Vorrat der Gruppe (Handbuch S. 12: Gold und Pfeile im Inventar).
    auto ammo_add = [&](const char* kind, int n) {
        const AmmoKind* k = data_.ammo_kind(kind);
        int& v = state_.ammo[kind];
        v += n;
        if (k && k->max > 0) v = std::min(v, k->max);
    };
    if (type == kGold) {
        const AmmoKind* k = data_.ammo_kind("Money");
        state_.gold = std::min(state_.gold + count, k && k->max > 0 ? k->max : 1000000);
        ItemInstance& it = make(type, count);
        return it.uid;  // bleibt Gone: die Kennung zählt nur für das Skript
    }
    if (type == kQuiver || type == kFireQuiver) {
        const AmmoKind* k = data_.ammo_kind(type == kQuiver ? "Arrows" : "Fire");
        const ItemInfo* i = info(type);
        const int per = i && i->value_a > 0 ? i->value_a : (k ? k->per_pickup : 15);
        ammo_add(type == kQuiver ? "Arrows" : "Fire", per * count);
        return make(type, count).uid;
    }
    if (const ItemInfo* i = info(type)) {
        if (i->kind == ItemKind::Thrown) {
            const char* kind = type == 9 ? "Knives" : type == 12 ? "Axes" : type == 13 ? "Bombs" : nullptr;
            if (kind) {
                const AmmoKind* k = data_.ammo_kind(kind);
                ammo_add(kind, (k ? k->per_pickup : 10) * count);
            }
            if (ItemInstance* have = hero_item_of_type(hero, type, false)) {
                if (equip_now) equip(hero, have->uid);
                return have->uid;
            }
        }
    }
    if (stacks(type)) {
        if (ItemInstance* have = hero_item_of_type(hero, type, false)) {
            have->count += count;
            return have->uid;
        }
    }
    const int32_t uid = make(type, count).uid;
    ItemInstance* it = state_.find(uid);
    add_to_hero(*it, hero);
    if (it->place == ItemPlace::Gone && type == kGolemScroll) return golem_scroll()->uid;
    if (equip_now) equip(hero, uid);
    return uid;
}

int32_t ItemSystem::give_actor(const GameSession& s, int32_t actor, int type, int count, bool equip_now, bool keep) {
    if (!info(type)) return 0;
    if (stacks(type) || type == kGold) {
        for (ItemInstance& o : state_.items)
            if (o.place == ItemPlace::Actor && o.actor == actor && o.type == type) {
                o.count += std::max(1, count);
                return o.uid;
            }
    }
    ItemInstance& it = make(type, count);
    it.place = ItemPlace::Actor;
    it.actor = actor;
    it.room = s.has_room() ? s.room().name : std::string();
    it.keep = keep;
    if (equip_now && slot_of(type) != EquipSlot::Count) {
        const EquipSlot slot = slot_of(type);
        for (ItemInstance& o : state_.items)
            if (o.place == ItemPlace::Actor && o.actor == actor && o.equipped && slot_of(o.type) == slot)
                o.equipped = false;
        state_.items.back().equipped = true;
    }
    if (const Actor* a = s.actor(actor)) actor_pos_[actor] = a->position;
    return state_.items.back().uid;
}

// Gegner bekommen die Gegenstände ihres Typs wie über add_item_to_char (belegt: 0x451900 -> 0x48cba0, drittes Wort sind
// die Merker). Hier nur die mit Fallmerker; die Kampfausrüstung führt CombatSystem.
void ItemSystem::enemy_created(const GameSession& s, int32_t actor, int32_t enemy_type) {
    if (const EnemyType* e = db_.enemy(enemy_type))
        for (const EnemyItem& it : e->items)
            if (it.flags & 1) give_actor(s, actor, it.item, 1, it.equipped != 0, false);
}

bool ItemSystem::equip(const std::string& hero, int32_t uid) {
    ItemInstance* it = state_.find(uid);
    if (!it || it->place != ItemPlace::Hero || it->owner != hero) return false;
    const EquipSlot slot = slot_of(it->type);
    if (slot == EquipSlot::Count) return false;
    const bool two = two_handed(it->type) || slot == EquipSlot::Ranged || slot == EquipSlot::Orb;
    for (ItemInstance& o : state_.items) {
        if (o.place != ItemPlace::Hero || o.owner != hero || !o.equipped || &o == it) continue;
        const EquipSlot os = slot_of(o.type);
        bool off = os == slot;
        // Handbuch S. 11: Schilde nicht zusammen mit Fernwaffen oder Kugeln, die brauchen beide Hände. Dazu
        // beidhändige Handwaffen (Wort 5 = 2, Doppelschwerter; vermutet).
        if (two && os == EquipSlot::Shield) off = true;
        if (slot == EquipSlot::Shield && (os == EquipSlot::Ranged || os == EquipSlot::Orb || two_handed(o.type)))
            off = true;
        // The amulet takes off everything (0x50f570). A script that equips something else ends its effect (assumed).
        if (it->type == kLycanAmulet || o.type == kLycanAmulet) off = true;
        if (off) o.equipped = false;
    }
    it->equipped = true;
    if (slot == EquipSlot::Weapon || slot == EquipSlot::Ranged || slot == EquipSlot::Orb)
        state_.active[hero] = int(slot);
    if (slot == EquipSlot::Shield) state_.active[hero] = int(EquipSlot::Weapon);
    return true;
}

bool ItemSystem::unequip(int32_t uid) {
    ItemInstance* it = state_.find(uid);
    if (!it || !it->equipped) return false;
    it->equipped = false;
    return true;
}

bool ItemSystem::transfer(int32_t uid, const std::string& to_hero) {
    ItemInstance* it = state_.find(uid);
    if (!it || it->place != ItemPlace::Hero || to_hero.empty()) return false;
    if (it->owner == to_hero) return true;
    if (it->count > 1) {
        // vom Stapel einen abgeben
        it->count -= 1;
        const int type = it->type;
        const int32_t n = make(type, 1).uid;
        add_to_hero(*state_.find(n), to_hero);
        return true;
    }
    it->equipped = false;
    add_to_hero(*it, to_hero);
    return true;
}

void ItemSystem::consume_one(ItemInstance& it) {
    if (--it.count <= 0) {
        it.count = 0;
        it.equipped = false;
        it.place = ItemPlace::Gone;
    }
}

void ItemSystem::play(GameSession& s, Actor& a, const char* anim) {
    const AnimInfo* info = s.char_anim(a, anim);
    if (info && !a.moving()) s.play_once(a, *info);
}

bool ItemSystem::consume(GameSession& s, Actor& hero, ItemInstance& it) {
    const ItemInfo* i = info(it.type);
    if (!i) return false;
    const std::string key = hero_key(hero);
    if (i->kind == ItemKind::Food) {
        // Handbuch S. 11: Nahrung heilt je nach Art (Wort 20, rules::heal_amount).
        hero.hp = std::min(std::max(hero.hp_max, hero.hp), hero.hp + rules::heal_amount(*i));
        // The wolf eats without an animation, only with a sound (0x50f000).
        if (hero_transformed(s, hero))
            s.audio_sink().play_sound(0, 0, kWolfEatsSound, kLoop, kPlaced, hero.position);
        else
            play(s, hero, "eat");
    } else if (i->kind == ItemKind::Potion) {
        // Handbuch S. 16: Tränke heilen oder schützen. Heiltrank: Wort 20 (rules::heal_amount); Magietrank: Wort 20
        // als Magiepunkte (eigene Regel nach dem Namen "Magietrank"); die übrigen wirken Wort 21 Takte lang (Stärke,
        // Schutz, Unverwundbarkeit; vermutet, die Wirkung selbst setzt der Kampf um).
        const int heal = rules::heal_amount(*i);
        if (heal > 0) {
            hero.hp = std::min(std::max(hero.hp_max, hero.hp), hero.hp + heal);
        } else if (i->key == "M_POTION") {
            hero.mp = std::min(std::max(hero.mp_max, hero.mp), hero.mp + i->value_a);
        } else {
            PotionEffect e;
            e.hero = key;
            e.type = it.type;
            e.until_tick = s.ticks() + std::max(1, i->value_b);
            state_.effects.push_back(e);
        }
        play(s, hero, "drink");
    } else {
        return false;
    }
    consume_one(it);
    return true;
}

bool ItemSystem::use(GameSession& s, int32_t hero_actor, int32_t uid) {
    Actor* hero = s.mutable_actor(hero_actor);
    ItemInstance* it = state_.find(uid);
    if (!hero || !it || it->place != ItemPlace::Hero) return false;
    const std::string key = hero_key(*hero);
    const ItemInfo* i = info(it->type);
    if (!i) return false;
    if (hero_transformed(s, *hero) && i->kind != ItemKind::Food) return false;
    if (it->type == kLycanAmulet && it->equipped) return false;  // worn by another
    if (!ready(*it)) return false;
    if (i->kind == ItemKind::Food || i->kind == ItemKind::Potion) return consume(s, *hero, *it);
    if (it->type == kGolemScroll) return read_golem_scroll(s, *hero, *it);
    if (slot_of(it->type) == EquipSlot::Count) return false;
    if (it->owner == key && it->equipped) return unequip(uid);
    if (it->owner != key) {
        // Tausch: der Gegenstand wechselt zum Helden, der ihn ausrüstet (Kugeln gibt es nur einmal, Handbuch S. 11).
        if (it->count > 1) {
            transfer(uid, key);
            ItemInstance* mine = hero_item_of_type(key, it->type, false);
            return mine && equip(key, mine->uid);
        }
        transfer(uid, key);
    }
    return equip(key, uid);
}

int32_t ItemSystem::drop(GameSession& s, int32_t uid, const Vec3& pos) {
    ItemInstance* it = state_.find(uid);
    if (!it || it->place == ItemPlace::Gone || !s.has_room()) return 0;
    int32_t target = uid;
    if (it->count > 1 && stacks(it->type)) {
        it->count -= 1;
        const int type = it->type;
        target = make(type, 1).uid;
    }
    ItemInstance* d = state_.find(target);
    d->place = ItemPlace::Ground;
    d->owner.clear();
    d->actor = 0;
    d->equipped = false;
    d->room = s.room().name;
    d->pos = pos;
    return target;
}

void ItemSystem::show_received(const GameSession& s, int type, int ticks) {
    state_.picked_up = type;
    state_.picked_up_until = s.ticks() + std::max(1, ticks);
}

void ItemSystem::picked_up(const GameSession& s, int type) {
    show_received(s, type, kPickedUpTicks);
}

bool ItemSystem::pick_up(GameSession& s, int32_t hero_actor, int32_t uid) {
    Actor* hero = s.mutable_actor(hero_actor);
    ItemInstance* it = state_.find(uid);
    if (!hero || !it || it->place != ItemPlace::Ground || !s.has_room() || it->room != s.room().name) return false;
    state_.taken.insert(taken_key(it->room, it->type, it->pos));
    const int type = it->type, count = it->count;
    const std::string key = hero_key(*hero);
    if (type == kGold || type == kQuiver || type == kFireQuiver) {
        it->place = ItemPlace::Gone;
        give(key, type, count);
    } else if (type == kMagicOrb) {
        // Handbuch S. 13: die blauen Kugeln der Gegner füllen die Magie. Menge: Wort 20 (10, vermutet).
        const ItemInfo* i = info(type);
        hero->mp = std::min(std::max(hero->mp_max, hero->mp), hero->mp + (i ? std::max(1, i->value_a) : 10) * count);
        it->place = ItemPlace::Gone;
    } else if (info(type) && info(type)->kind == ItemKind::Thrown) {
        it->place = ItemPlace::Gone;
        give(key, type, count);
    } else {
        add_to_hero(*it, key);
    }
    play(s, *hero, "duck");  // Aufheben: "Duck" (gen_anim.sct Platz 33), vermutet, eine eigene gibt es nicht
    picked_up(s, type);
    if (pending_uid_ == uid) cancel_pickup();
    return true;
}

bool ItemSystem::chest_closed(const GameSession& s, int32_t chest) const {
    const int32_t st = s.vars().object_field(chest, GameVars::kObject, GameVars::kObjectState);
    // Unsichtbare sind nicht anklickbar (0x48c598) und lassen sich nicht öffnen (0x50d168).
    return st != kChestOpening && st != kChestSpilling && st != kChestOpen && !s.hidden(chest) &&
           !actor_items(chest).empty();
}

int ItemSystem::chest_key(const GameSession& s, int32_t chest) const {
    if (!(s.vars().object_field(chest, GameVars::kObject, GameVars::kObjectFlags) & kChestLocked)) return -1;
    return s.vars().object_field(chest, GameVars::kCharacterMisc, 0);
}

// Verschlossene Truhe (belegt, 0x48c580): ohne den Schlüssel oder solange Gegner da sind, schüttelt der Held den Kopf
// (Animation 100 "no"). Den Schlüssel nimmt nicht die Engine, sondern das Raumskript (spires/entrance Skript 10).
bool ItemSystem::may_open(GameSession& s, int32_t hero_actor, int32_t chest) {
    Actor* hero = s.mutable_actor(hero_actor);
    if (!hero || !chest_closed(s, chest)) return false;
    const int key = chest_key(s, chest);
    if (key < 0) return true;
    bool enemies = false;
    for (const auto& kv : s.actors()) enemies = enemies || (kv.second.prefix('f') && !kv.second.dead);
    if (!enemies && party_item_of_type(s, key)) return true;
    hero->path.clear();
    hero->path_index = 0;
    play(s, *hero, "no");
    s.audio_sink().play_sound(0, 0, kChestLockedSound, false, false, Vec3());  // 0x5100c0: Ton 102 aus Satz 0
    log_line("Gegenstände: Truhe verschlossen (Schlüssel %d%s)", key, enemies ? ", Gegner im Raum" : "");
    return false;
}

bool ItemSystem::loot(GameSession& s, int32_t hero_actor, int32_t chest) {
    if (pending_chest_ == chest) cancel_pickup();
    if (!may_open(s, hero_actor, chest)) return false;
    s.vars().set_object_field(chest, GameVars::kObject, GameVars::kObjectState, kChestOpening);
    // Die Truhe klappt auf (Stehanimation flipopen des Figurenskripts, einmal) und bleibt offen (#3383).
    Actor* c = s.mutable_actor(chest);
    if (c && c->set && !c->set->stand_loop && !c->set->stand.empty() && !c->moving()) {
        c->anim = c->set->stand;
        c->anim_frames = c->set->stand_frames ? c->set->stand_frames : 1;
        c->frame = 0;
        c->one_shot = true;
        c->hold = true;
        c->state = ActorState::Action;
    }
    return true;
}

// Ein Gegenstand fliegt aus der Truhe (belegt, 0x50d230: einzeln, im Fächer vor der Truhe; 0x512620: Abwurf mit
// Anfangsgeschwindigkeit 3 vorwärts und 20 aufwärts, Fall 0,55 je Takt, daraus rund 220 Einheiten Weite). Ohne
// Flugbahn: er liegt gleich am Ziel (eigene Wahl).
void ItemSystem::spill_one(GameSession& s, const Actor& chest) {
    const int left = int(actor_items(chest.handle).size());
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Actor || it.actor != chest.handle) continue;
        // Reihenfolge der Winkel (eigene Wahl): der letzte gerade vor die Truhe, die anderen abwechselnd daneben.
        // NOLINTNEXTLINE(bugprone-integer-division): ganze Winkelschritte sind gewollt
        const float a = (chest.yaw + float(left / 2 * (left % 2 ? 1 : -1)) * 27.0f) * 3.14159265f / 180.0f;
        Vec3 p = chest.position + Vec3{std::sin(a) * 220.0f, 0, std::cos(a) * 220.0f};
        Vec3 g;
        p = s.room().mesh.ground(p, g) && std::fabs(g.y - chest.position.y) < 300 ? g : chest.position;
        it.place = ItemPlace::Ground;
        it.equipped = false;
        it.actor = 0;
        it.room = s.room().name;
        it.pos = p;
        return;
    }
}

void ItemSystem::tick_chests(GameSession& s) {
    for (const auto& kv : s.actors()) {
        const Actor& c = kv.second;
        if (!c.prefix('b')) continue;
        const int32_t st = s.vars().object_field(c.handle, GameVars::kObject, GameVars::kObjectState);
        auto next = [&](int32_t v) {
            s.vars().set_object_field(c.handle, GameVars::kObject, GameVars::kObjectState, v);
        };
        if (st == kChestOpening) {
            // Ohne laufendes Aufklappen (Raum mittendrin verlassen) geht es gleich weiter.
            if (!c.one_shot || c.frame >= std::min(14.0f, float(c.anim_frames) - 1.0f))
                next(kChestSpilling);  // belegt: ab Bild 14
        } else if (st == kChestSpilling) {
            if (actor_items(c.handle).empty())
                next(kChestOpen);
            else if (s.ticks() % 8 == 0)
                spill_one(s, c);  // Original: zufällig 0 bis 15 Takte Abstand
        } else if (st == kChestOpen && !c.hold && c.set && !c.set->walk.empty()) {
            // Schon offen angelegt (verdante/temple, Zustand 15): Animation "opened" (Platz Gehen, belegt 0x50d520).
            Actor* m = s.mutable_actor(c.handle);
            m->anim = c.set->walk;
            m->anim_frames = c.set->walk_frames ? c.set->walk_frames : 1;
            m->frame = float(m->anim_frames) - 1.0f;
            m->one_shot = true;
            m->hold = true;
            m->state = ActorState::Action;
        }
    }
}

// Ring der Sicht (belegt, 0x512e90 "maintain_equipped_ring", Wort 13 des Gegenstands = 56): solange ein Held ihn
// trägt, werden unsichtbare Truhen sichtbar. Das Original blendet sie ein, hier sofort.
void ItemSystem::reveal_hidden(GameSession& s) {
    bool sees = false;
    for (const ItemInstance* it : party_items(s))
        sees = sees || (it->equipped && info(it->type) && info(it->type)->raw[13] == kRingOfSight);
    if (!sees) return;
    GameVars& v = s.vars();
    for (const auto& kv : s.actors())
        if (kv.second.prefix('b') && s.hidden(kv.first))
            v.set_object_field(
                kv.first, GameVars::kObject, GameVars::kObjectMarks,
                v.object_field(kv.first, GameVars::kObject, GameVars::kObjectMarks) & ~GameVars::kObjectHidden);
}

bool ItemSystem::request_loot(GameSession& s, int32_t hero_actor, int32_t chest) {
    cancel_pickup();
    if (!may_open(s, hero_actor, chest)) return false;
    pending_actor_ = hero_actor;
    pending_chest_ = chest;
    return true;
}

void ItemSystem::request_pickup(GameSession& s, int32_t hero_actor, int32_t uid) {
    cancel_pickup();
    // Belegt (0x49a4e0, 0x498e70): auch der Klick auf einen Gegenstand setzt clicked_character (0x6d39ec), anders als
    // CLICKED_DOOR bleibt es stehen. winter/ice_tomb holt die Kugel des Eises erst nach diesem Klick herab.
    s.vars().set_global(GameVars::kClickedCharacter, uid);
    pending_actor_ = hero_actor;
    pending_uid_ = uid;
}

const DoorKey* ItemSystem::lock_of(const GameSession& s, int exit) const {
    if (!s.has_room()) return nullptr;
    return data_.door_key(s.room().name, exit);
}

// Belegt (0x4fe430): beim Start bekommt jede Tür aus door_key.sct das Merkerbit 0 ihres Raumfelds. Zu ist, was das Bit
// trägt, und auch ein Skript kann aufschließen (gno/middle Variante 1, rain/wiztower mit dem Horn).
void ItemSystem::lock_doors(GameVars& vars) const {
    for (const DoorKey& k : data_.door_keys) {
        const std::string room = lower_ascii(k.room_name());
        vars.set_scene_field(room, GameVars::door_field(k.exit),
                             vars.scene_field(room, GameVars::door_field(k.exit)) | GameVars::kDoorLocked);
    }
}

bool ItemSystem::exit_locked(const GameSession& s, int exit) const {
    if (!s.has_room() || exit < 0 || exit >= 8) return false;
    if (!(s.vars().scene_field(s.room().name, GameVars::door_field(exit)) & GameVars::kDoorLocked)) return false;
    return state_.unlocked.count(lock_room_key(s.room().name, exit)) == 0;
}

bool ItemSystem::unlock_point(GameSession& s, int exit, Vec3& at) {
    if (!exit_locked(s, exit)) return false;
    // Aufschließen nur an einem Ausgang, der führen darf (Merker 2 ohne 4, 0x4aa560): im Kampf nicht.
    const int32_t flags = s.door_flags(exit);
    if (!(flags & GameVars::kDoorOpen) || (flags & GameVars::kDoorBlocked)) return false;
    const DoorKey* k = lock_of(s, exit);
    // Merker 0 (rain/wiztower Zauberhorn): der Klick schließt nicht auf, das macht das Raumskript (belegt, 0x4fe110).
    if (!k || !(k->flag & 1) || !party_item_of_type(s, k->item)) return false;
    at = k->pos;
    return true;
}

// Belegt (0x4aa340): Merker 0 der Tür weg, der Schlüssel wird aus dem Inventar genommen und gelöscht (0x4f4d70),
// Leuchten an der Tür und Ton 227 aus Satz 0. gno/screen3 fragt create_item(57) nur, bis die Tür einmal offen war
// (Raumzustand 2), der verbrauchte Schlüssel fehlt dort also nicht.
void ItemSystem::unlock(GameSession& s, int32_t hero, int exit) {
    const DoorKey* k = lock_of(s, exit);
    ItemInstance* it = k && exit_locked(s, exit) ? party_item_of_type(s, k->item) : nullptr;
    if (!it) return;
    state_.unlocked.insert(lock_room_key(s.room().name, exit));
    const uint32_t field = GameVars::door_field(exit);
    s.vars().set_scene_field(s.room().name, field, s.vars().scene_field(s.room().name, field) & ~GameVars::kDoorLocked);
    consume_one(*it);
    s.magic().door_particles(exit, 4, 0, 20);  // 0x4fcb70; Aussehen wie der Türeffekt der Skripte (vermutet)
    if (const Actor* a = s.actor(hero)) s.audio_sink().play_sound(0, 0, kUnlockSound, false, true, a->position);
    log_line("Gegenstände: Ausgang %d in %s mit %s aufgeschlossen", exit, s.room().name.c_str(),
             info(k->item) ? info(k->item)->key.c_str() : "?");
}

int32_t ItemSystem::trader_near(const GameSession& s, float radius) const {
    const Actor* p = s.primary_actor();
    if (!p) return 0;
    int32_t best = 0;
    float best_d = radius;
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        if (a.hero || a.enemy || actor_items(a.handle).empty()) continue;
        const float d = dist_xz(a.position, p->position);
        if (d <= best_d) best_d = d, best = a.handle;
    }
    return best;
}

TradeRequest ItemSystem::trade_request(const GameSession& s, int32_t trader) const {
    TradeRequest r;
    if (trader == 0) trader = trader_near(s);
    const Actor* a = s.actor(trader);
    if (!a) return r;
    r.trader = trader;
    r.trader_id = a->id;
    r.gold = state_.gold;
    for (const ItemInstance* it : actor_items(trader)) {
        if (it->type == kGold) continue;
        auto o =
            std::find_if(r.offers.begin(), r.offers.end(), [&](const TradeOffer& x) { return x.item == it->type; });
        if (o != r.offers.end()) {
            o->stock += std::max(1, it->count);
            continue;
        }
        TradeOffer t;
        t.item = it->type;
        t.price = price(it->type);
        t.stock = std::max(1, it->count);
        t.owned = party_count(s, it->type);
        r.offers.push_back(t);
    }
    return r;
}

bool ItemSystem::buy(GameSession& s, int32_t trader, int type, const std::string& hero) {
    bool sells = false;
    for (const ItemInstance* it : actor_items(trader)) sells = sells || it->type == type;
    const int p = price(type);
    if (!sells || p <= 0 || state_.gold < p) return false;
    state_.gold -= p;
    give(hero, type);
    static const uint32_t bought = global_var("items_bought");
    s.vars().set_global(bought, s.vars().global(bought) + 1);  // exbarrac, h_orout prüfen if(items_bought)
    return true;
}

const char* ItemSystem::ammo_kind_of(int type) {
    switch (type) {
        case 10:
        case 11:
            return "Arrows";  // Kurzbogen, Langbogen
        case 14:
            return "Fire";  // Feuerbogen
        case 9:
            return "Knives";  // Messer
        case 12:
            return "Axes";
        case 13:
            return "Bombs";
        default:
            return "";
    }
}

// Spezialangriffe (Handbuch S. 12): Gegenstand 24 bis 31, Bit 8 bis 15 in Wort 4 gibt die Nummer; der Angriffssatz
// dazu hat den Code 0x30014 + Nummer (flash, fatal, cutter, dethspin, tumble, laters, 2hurrica, armaged in den
// Figurenskripten; Zuordnung belegt über die Namen: 0x4000 Hurrikan gleich 2hurrica, 0x8000 Armageddon gleich armaged).
int ItemSystem::special_code(const GameSession& s, const Actor& hero) const {
    if (!hero.hero || !is_party_hero(s, hero.handle)) return 0;
    const ItemInstance* sp = equipped(hero_key(hero), EquipSlot::Special);
    const ItemInfo* i = sp ? info(sp->type) : nullptr;
    if (!sp || !i || sp->charge < 100) return 0;
    for (int b = 8; b <= 15; ++b)
        if (i->element & (1u << b)) return 0x30014 + (b - 8);
    return 0;
}

void ItemSystem::special_fired(GameSession& s, const Actor& hero) {
    if (!is_party_hero(s, hero.handle)) return;
    const std::string key = hero_key(hero);
    for (ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Hero && it.owner == key && it.equipped && slot_of(it.type) == EquipSlot::Special)
            it.charge = 0;
}

// Ein Schuss kostet ein Stück Munition der Gruppe. Ist sie leer, wechselt der Held zur nächsten Fernwaffe mit Munition
// (Handbuch S. 5 "Auto Change Weapons"); der Schuss selbst fällt dann aus.
bool ItemSystem::consume_shot(GameSession& s, const Actor& hero, int ranged_item) {
    if (!is_party_hero(s, hero.handle)) return true;
    const char* kind = ammo_kind_of(ranged_item);
    if (!*kind) return true;
    if (consume_ammo(kind)) return true;
    const std::string key = hero_key(hero);
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Hero || it.owner != key || it.equipped) continue;
        const ItemInfo* i = info(it.type);
        if (!i || (i->kind != ItemKind::Launcher && i->kind != ItemKind::Thrown)) continue;
        const char* k = ammo_kind_of(it.type);
        if (*k && ammo(k) <= 0) continue;
        equip(key, it.uid);
        break;
    }
    return false;
}

// create_char("iapple", ...): Die Skripte legen Gegenstände am Boden mit Vorsilbe i an (silver-sct davinner, glade,
// adesew04, chain). Die Gegenstandsnummer ist der Eintrag der item_table, dessen Modellname (Wort 8) dem Namen
// ohne i entspricht (belegt: apple, cheese, pie, drumstik). Wie put_item_in_position: schon aufgehoben bleibt weg,
// erneutes Betreten legt nicht doppelt hin.
int32_t ItemSystem::spawn_ground_item(GameSession& s, const std::string& model_name, const Vec3& pos) {
    if (!s.has_room()) return 0;
    const std::string want = lower_ascii(model_name);
    int type = -1;
    for (const ItemInfo& i : db_.items)
        if (i.id >= 0 && lower_ascii(i.model_name) == want) {
            type = i.id;
            break;
        }
    if (type < 0) return 0;
    const std::string& room = s.room().name;
    for (const ItemInstance& it : state_.items)
        if (it.place == ItemPlace::Ground && it.room == room && it.type == type && dist_xz(it.pos, pos) < 1.0f &&
            std::fabs(it.pos.y - pos.y) < 1.0f)
            return it.uid;
    if (state_.taken.count(taken_key(room, type, pos))) return -1;  // schon aufgehoben: bleibt weg, keine Figur
    ItemInstance& it = make(type, 1);
    it.place = ItemPlace::Ground;
    it.room = room;
    it.pos = pos;
    return it.uid;
}

void ItemSystem::drop_all(GameSession& s, int32_t actor, const Vec3& pos) {
    float off = 0;
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Actor || it.actor != actor || it.keep) continue;
        it.place = ItemPlace::Ground;
        it.equipped = false;
        it.actor = 0;
        it.room = s.has_room() ? s.room().name : it.room;
        it.pos = pos;
        it.pos.x += off;  // mehrere Gegenstände nebeneinander (eigene Wahl)
        off += 40;
    }
}

int ItemSystem::ammo(const std::string& kind) const {
    auto it = state_.ammo.find(kind);
    return it == state_.ammo.end() ? 0 : it->second;
}

bool ItemSystem::consume_ammo(const std::string& kind, int n) {
    auto it = state_.ammo.find(kind);
    if (it == state_.ammo.end() || it->second < n) return false;
    it->second -= n;
    return true;
}

// ---------------------------------------------------------------------------------------------------------
// Takt

void ItemSystem::tick(GameSession& s) {
    if (!s.has_room()) return;
    if (last_room_changes_ != s.room_changes()) {
        // Neuer Raum: die Figuren des alten sind fort, ihre Gegenstände mit ihnen (Händlerwaren legt das Skript
        // beim Betreten wieder an).
        for (ItemInstance& it : state_.items)
            if (it.place == ItemPlace::Actor && it.room != s.room().name && !s.history().holds(it.actor))
                it.place = ItemPlace::Gone;
        actor_pos_.clear();
        last_room_changes_ = s.room_changes();
        room_ = s.room().name;
    }
    for (ItemInstance& it : state_.items) {
        if (it.move_ticks <= 0) continue;
        it.pos = it.pos + (it.move_to - it.pos) * (1.0f / float(it.move_ticks));
        --it.move_ticks;
    }
    // Wer stirbt, lässt die Gegenstände mit Fallmerker sofort fallen (belegt: 0x47e490 -> 0x50ee10); ebenso, wer mit
    // ihnen aus dem Raum verschwindet (vermutet: remove_char).
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Actor || s.history().holds(it.actor)) continue;
        const Actor* a = s.actor(it.actor);
        if (a) {
            actor_pos_[it.actor] = a->position;
            if (!a->dead || a->hero || it.keep) continue;
        }
        auto p = actor_pos_.find(it.actor);
        if (p == actor_pos_.end() || it.keep) {
            it.place = ItemPlace::Gone;
            continue;
        }
        drop_all(s, it.actor, p->second);
    }
    reveal_hidden(s);
    tick_chests(s);
    // Aufheben nach dem Hinlaufen.
    if (pending_uid_) {
        const ItemInstance* it = state_.find(pending_uid_);
        const Actor* a = s.actor(pending_actor_);
        if (!it || !a || it->place != ItemPlace::Ground || it->room != s.room().name) {
            cancel_pickup();
        } else if (dist_xz(a->position, it->pos) <= kPickupReach) {
            if (Actor* m = s.mutable_actor(pending_actor_)) {
                m->path.clear();
                m->path_index = 0;
            }
            pick_up(s, pending_actor_, pending_uid_);
        } else if (!a->moving()) {
            cancel_pickup();  // steht, aber nicht angekommen (Weg versperrt)
        }
    }
    if (pending_chest_) {
        const Actor* a = s.actor(pending_actor_);
        const Actor* c = s.actor(pending_chest_);
        if (!a || !c) {
            cancel_pickup();
        } else if (dist_xz(a->position, c->position) <= kPickupReach + 80) {  // Truhen sind breiter (eigene Wahl)
            if (Actor* m = s.mutable_actor(pending_actor_)) {
                m->path.clear();
                m->path_index = 0;
            }
            loot(s, pending_actor_, pending_chest_);
        } else if (!a->moving()) {
            cancel_pickup();
        }
    }
    // Ablauf der Trankwirkungen.
    state_.effects.erase(std::remove_if(state_.effects.begin(), state_.effects.end(),
                                        [&](const PotionEffect& e) { return e.until_tick <= s.ticks(); }),
                         state_.effects.end());
    charge_items(s);
    for (const PartyMember& m : s.party()) {
        Actor* a = s.mutable_actor(m.handle);
        const ItemInfo* lycan = info(kLycanAmulet);
        if (a && lycan) werewolf::tick(s, *a, transformed(hero_key(*a)), lycan->raw[23]);
        const ItemInstance* ring = a ? equipped(hero_key(*a), EquipSlot::Magic) : nullptr;
        if (a) magic_items::wear_ring(s, *a, ring && info(ring->type) ? info(ring->type)->icon_value : 0);
    }
    if (state_.picked_up >= 0 && s.ticks() >= state_.picked_up_until) state_.picked_up = -1;
}

// Charge of the magic items (records of the item table, 0x4d2470) and of the special attacks (rules.h, own rule).
void ItemSystem::charge_items(GameSession& s) {
    const int special_every = std::max(1, int(rules::kSpecialChargeSeconds * rules::kAnimFps / 100));
    for (ItemInstance& it : state_.items) {
        if (it.place != ItemPlace::Hero) continue;
        // Die acht Zauberkugeln sind die Gegenstände 0 bis 7: wer sie im Rucksack hat, kann zaubern.
        if (it.type >= 0 && it.type < kOrbCount) s.magic().give_orb(it.type);
        const EquipSlot slot = slot_of(it.type);
        if (slot == EquipSlot::Special && it.charge < 100 && s.ticks() % special_every == 0) ++it.charge;
        const ItemInfo* i = info(it.type);
        if (i && slot != EquipSlot::Special && (i->charge_flags & ItemInfo::kChargeKept)) charge_item(s, it, *i);
    }
}

// Rings, golem and amulet drain while worn and come off empty (0x512e90, 0x513370), everything else only fills. In
// cutscenes and dialogs the charge stands still.
void ItemSystem::charge_item(GameSession& s, ItemInstance& it, const ItemInfo& i) {
    if (s.enemies_paused()) return;
    const bool whole = (i.charge_flags & ItemInfo::kChargeWhole) != 0;
    const bool drains = it.equipped && (whole || i.type == kRingType);
    const double step = drains ? i.drain_per_tick : i.charge_per_tick;
    if (step <= 0 || (!drains && it.charge >= 100)) return;
    // Whole percent: one at a time, or several at once where a tick takes more than that.
    if (s.ticks() % std::max(1, int(std::lround(0.01 / step))) != 0) return;
    const int percent = std::max(1, int(std::lround(step * 100)));
    it.charge = std::max(0, std::min(100, it.charge + (drains ? -percent : percent)));
    if (drains && it.charge == 0) it.equipped = false;
    if (drains || it.charge < 100 || !whole) return;
    s.audio_sink().play_sound(0, 0, kChargedSound, false, false, Vec3());
    show_received(s, it.type, kChargedTicks);
}

// ---------------------------------------------------------------------------------------------------------
// Skriptfunktionen. Namen nach silver-sct docs/catalog/functions.md, Bedeutung aus den Aufrufen in out/*.tsct
// erschlossen (nur gelesen); Belege je Funktion in docs/module-gegenstaende.md.

bool ItemSystem::item_call(GameSession& s, const GameApiImpl& api, uint32_t fn, const int32_t* a, size_t n,
                           int32_t& result) {
    auto arg = [&](size_t i) { return i < n ? a[i] : 0; };
    auto actor_of = [&](int32_t ptr) -> const Actor* {
        if (const Actor* x = s.actor(ptr)) return x;
        return ptr == 0 ? s.primary_actor() : nullptr;  // control_char_p ohne Wert: gesteuerter Held (eigene Wahl)
    };
    auto owner_matches = [&](const ItemInstance& it, const Actor& c) {
        if (is_party_hero(s, c.handle)) return it.place == ItemPlace::Hero && it.owner == hero_key(c);
        return it.place == ItemPlace::Actor && it.actor == c.handle;
    };
    ++calls_[fn];
    result = 0;
    switch (fn) {
        case 20: {  // char_drop_item(Figur, Nummer): den Gegenstand an der Figur auf den Boden werfen, 0x50ea00
            const Actor* c = actor_of(arg(0));
            if (!c) return true;
            for (const ItemInstance& it : state_.items)
                if (it.type == arg(1) && owner_matches(it, *c)) {
                    result = drop(s, it.uid, c->position);
                    break;
                }
            return true;
        }
        case 6: {  // add_item_to_char(Figur, Nummer, Menge << 16 | Merker (1 fällt beim Tod), ausrüsten), 0x48daa0
            const Actor* c = actor_of(arg(0));
            if (!c || !info(arg(1))) return true;
            const int count = amount_of(arg(2));
            const bool drops = (arg(2) & 1) != 0, eq = arg(3) != 0;
            if (is_party_hero(s, c->handle))
                result = give(hero_key(*c), arg(1), count, eq && arg(1) != kGold);
            else
                result = give_actor(s, c->handle, arg(1), count, eq, !drops);
            return true;
        }
        // 66(Figur, Nummer): wie oft der Gegenstand im Rucksack ist (Exe 0x4f22f0). Die Skripte zählen so die acht
        // Kugeln zusammen (rain/ratunder Skript 18). Die Exe sucht bei der Figur, hier zählt die Gruppe (vermutet
        // gleichwertig).
        case 66:
            result = party_item_of_type(s, arg(1)) ? 1 : 0;
            return true;
        case 48: {  // create_item(Nummer): Gegenstand dieser Art im Rucksack der Gruppe, sonst 0
            if (ItemInstance* it = party_item_of_type(s, arg(0))) result = it->uid;
            return true;
        }
        case 96: {  // fn_96(Figur, Gegenstand): ablegen (gnolast, moss: vor dem Abgeben)
            ItemInstance* it = state_.find(arg(1));
            if (it) it->equipped = false;
            return true;
        }
        case 142:  // Inventar der Gruppe leeren (Exe 0x4f39a0), Gold und Pfeile bleiben
            for (ItemInstance& x : state_.items)
                if (x.place == ItemPlace::Hero) x.place = ItemPlace::Gone, x.equipped = false;
            for (const PartyMember& m : s.party()) s.magic().equip(m.handle, -1);
            return true;
        case 97: {  // char_remove_magic_and_weapons(Figur): Waffen, Fernwaffen, Kugeln, magische Gegenstände ablegen
            const Actor* c = actor_of(arg(0));
            if (!c) return true;
            for (ItemInstance& it : state_.items) {
                const EquipSlot sl = slot_of(it.type);
                if (it.equipped && owner_matches(it, *c) &&
                    (sl == EquipSlot::Weapon || sl == EquipSlot::Ranged || sl == EquipSlot::Orb ||
                     sl == EquipSlot::Magic))
                    it.equipped = false;
            }
            return true;
        }
        case 104: {  // store_char_equipment(Figur): merkt Waffe, Fernwaffe, Kugel, magischen Gegenstand (Exe 0x5135d0)
            const Actor* c = actor_of(arg(0));
            if (!c) return true;
            std::vector<int32_t>& kept = state_.stored[c->handle];
            kept.clear();
            for (const ItemInstance& it : state_.items)
                if (it.equipped && owner_matches(it, *c)) kept.push_back(it.uid);
            return true;
        }
        case 125: {  // restore_char_equipment(Figur): das Gemerkte wieder anlegen (Exe 0x5136c0)
            const Actor* c = actor_of(arg(0));
            if (!c) return true;
            for (int32_t uid : state_.stored[c->handle]) {
                ItemInstance* it = state_.find(uid);
                if (it && owner_matches(*it, *c)) it->equipped = true;
            }
            state_.stored.erase(c->handle);
            return true;
        }
        case 154: {  // put_item_in_position(Lage, Nummer, a, Menge): Gegenstand in den Raum legen, Rückgabe Kennung
            Vec3 p;
            if (!api.resolve_pos(arg(0), p) || !info(arg(1)) || !s.has_room()) return true;
            const std::string& room = s.room().name;
            if (state_.taken.count(taken_key(room, arg(1), p))) return true;  // schon aufgehoben: bleibt weg
            for (const ItemInstance& it : state_.items)
                if (it.place == ItemPlace::Ground && it.room == room && it.type == arg(1) &&
                    dist_xz(it.pos, p) < 1.0f && std::fabs(it.pos.y - p.y) < 1.0f) {
                    result = it.uid;  // liegt schon da (Raum erneut betreten)
                    return true;
                }
            // Eine Menge haben nur stapelbare Dinge. winter/palace34 gibt als viertes Argument die Adresse eines
            // Datenworts mit (Bedeutung offen): die Kugel der Erde lag sonst 3488-mal da.
            ItemInstance& it = make(arg(1), stacks(arg(1)) ? amount_of(arg(3)) : 1);
            it.place = ItemPlace::Ground;
            it.room = room;
            it.pos = p;
            it.flags = arg(2);
            result = it.uid;
            return true;
        }
        case 174:    // get_char_item_if_equiped(Figur, Nummer)
        case 176: {  // get_char_item_if_exists(Figur, Nummer); bei Helden: Rucksack der Gruppe (vermutet)
            const Actor* c = actor_of(arg(0));
            if (!c) return true;
            const bool hero = is_party_hero(s, c->handle);
            if (fn == 176 && hero) {
                if (ItemInstance* it = party_item_of_type(s, arg(1))) result = it->uid;
                return true;
            }
            for (const ItemInstance& it : state_.items)
                if (it.type == arg(1) && owner_matches(it, *c) && (fn == 176 || it.equipped)) {
                    result = it.uid;
                    break;
                }
            return true;
        }
        case 175: {  // fn_175(Nummer): Gegenstand dieser Art liegt im Raum (swamp2, screen7, mill1), sonst 0
            if (!s.has_room()) return true;
            if (ItemInstance* it = ground_item_of_type(s.room().name, arg(0))) result = it->uid;
            return true;
        }
        case 181: {  // remove_item_from_pie(Gegenstand): aus dem Rucksack nehmen (verbraucht, abgegeben)
            if (ItemInstance* it = state_.find(arg(0)))
                if (it->place == ItemPlace::Hero) consume_one(*it);
            return true;
        }
        case 182: {  // fn_182(Figur, Gegenstand): der Figur abnehmen (gnolast, river, cld_rd_3; vermutet)
            if (ItemInstance* it = state_.find(arg(1)))
                if (it->place == ItemPlace::Hero || it->place == ItemPlace::Actor) consume_one(*it);
            return true;
        }
        case 155: {  // move_item_to_pos(Gegenstand, Lage, Tempo je Takt als float), 0x4d1660 (haven/h_oracle: das Horn)
            ItemInstance* it = state_.find(arg(0));
            Vec3 to;
            float speed = 0;
            const int32_t bits = arg(2);
            std::memcpy(&speed, &bits, sizeof(speed));
            if (!it || speed <= 0 || !api.resolve_pos(arg(1), to)) return true;
            const Vec3 d = to - it->pos;
            it->move_to = to;
            it->move_ticks = std::max(1, int(std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) / speed));
            return true;
        }
        case 56: {  // is_object_move_finished(Gegenstand, Zustand): 0 = steht, 1 = schwebt (0x49ced0)
            const ItemInstance* it = state_.find(arg(0));
            result = (it && it->move_ticks > 0 ? 1 : 0) == arg(1) ? 1 : 0;
            return true;
        }
        case 184:  // load_item(Nummer): Modell vorladen; die Darstellung lädt bei Bedarf
            return true;
        case 202: {  // fn_202(Figur, Gegenstand, 0): Figur nimmt den Gegenstand vom Boden (h_oracle, ice_tomb, secret)
            const Actor* c = actor_of(arg(0));
            ItemInstance* it = state_.find(arg(1));
            if (!c || !it || it->place != ItemPlace::Ground) return true;
            if (is_party_hero(s, c->handle)) {
                pick_up(s, c->handle, it->uid);
            } else {
                state_.taken.insert(taken_key(it->room, it->type, it->pos));
                it->place = ItemPlace::Actor;
                it->actor = c->handle;
            }
            result = arg(1);
            return true;
        }
        case 229: {  // toggle_or_use_char_item(Figur, Gegenstand): ausrüsten/ablegen oder benutzen
            const Actor* c = actor_of(arg(0));
            ItemInstance* it = state_.find(arg(1));
            if (!c || !it) return true;
            if (is_party_hero(s, c->handle)) {
                use(s, c->handle, it->uid);
            } else if (it->place == ItemPlace::Actor) {
                it->equipped = !it->equipped;
            }
            return true;
        }
        case 247: {  // fn_247(Kugel, Stufe): Stufe einer Kugel setzen (Blitz 1 und 2 in s_throne, teleroom; vermutet)
            if (ItemInstance* it = state_.find(arg(0))) it->level = std::max(1, std::min(3, arg(1)));
            return true;
        }
        case 248:  // show_item_received(Gegenstandsnummer, Takte), Exe 0x505270: Ring, Bild und Name oben rechts
            if (info(arg(0))) show_received(s, arg(0), arg(1));
            return true;
        case 249: {  // fn_249(Gegenstand, Takte), Exe 0x5052f0: dasselbe für einen Gegenstand
            if (const ItemInstance* it = state_.find(arg(0))) show_received(s, it->type, arg(1));
            return true;
        }
        case 134:  // get_party_gold(): Gold der Gruppe (belegt an dockside: kleiner als 300 gleich kein Geld)
            result = state_.gold;
            return true;
        case 272:  // set_party_gold(Gold): Argument ist immer get_party_gold() minus Preis (dockside, tavern01,
                   // rayalley)
            state_.gold = std::max(0, arg(0));
            return true;
        case 253: {  // char_unequip_item(Figur, Gegenstand): ausgerüsteten Gegenstand ablegen (s_throne: Blitz nach dem
                     // Schuss auf William, teleroom, h_camptp: Sekune vor dem Pfeilholen; belegt am Warten auf
                     // !get_char_item_if_equiped, Wirkung vermutet nach dem Namen)
            if (ItemInstance* it = state_.find(arg(1))) {
                if (it->place == ItemPlace::Hero || it->place == ItemPlace::Actor) it->equipped = false;
            }
            return true;
        }
        default:
            return false;  // übrige: offen, Platzhalter
    }
}

}  // namespace silver::game

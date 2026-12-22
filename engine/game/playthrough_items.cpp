// What the playthrough driver does with the hero's bag: eat, equip, use (docs/durchspielen.md).
#include "game/combat.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "game/playthrough.h"

namespace silver::game {

namespace {

std::string num(long long n) {
    return std::to_string(n);
}

}  // namespace

bool Playthrough::eat(const Actor& a) {
    for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(a))) {
        const ItemInfo* i = items_.info(it->type);
        if (i && i->kind == ItemKind::Food && items_.use(s, a.handle, it->uid)) return true;
    }
    return false;
}

// Das Essen, das die Leiste von `a` füllt, ohne mehr als die Hälfte zu verschwenden: das größte, das ganz hineinpasst.
const ItemInstance* Playthrough::best_food(const Actor& a) const {
    const int missing = a.hp_max - a.hp;
    const ItemInstance* best = nullptr;
    int best_heal = 0;
    for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(a))) {
        const ItemInfo* i = items_.info(it->type);
        const int heal = i && i->kind == ItemKind::Food ? i->value_a : 0;
        if (heal <= 0 || heal / 2 > missing) continue;
        if (!best || (heal <= missing && (best_heal > missing || heal > best_heal))) best = it, best_heal = heal;
    }
    return best;
}

// Wie ein Spieler vor einem schweren Kampf: essen, was die Leiste füllt. Das Essen ist Davids eigenes (gefunden oder
// gekauft), nichts wird geschenkt.
bool Playthrough::eat_up() {
    for (const PartyMember& m : s.party())
        for (int round = 0; round < 30; ++round) {
            const Actor* a = s.actor(m.handle);
            const ItemInstance* food = a && !a->dead ? best_food(*a) : nullptr;
            if (!food || !items_.use(s, a->handle, food->uid)) break;
            if (!until_free()) return false;
        }
    return true;
}

const ItemInstance* Playthrough::party_item(int type, int32_t* hero) const {
    for (const PartyMember& m : s.party()) {
        const Actor* a = s.actor(m.handle);
        if (!a) continue;
        for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(*a)))
            if (it->type == type) {
                if (hero) *hero = m.handle;
                return it;
            }
    }
    return nullptr;
}

bool Playthrough::equip(int type) {
    int32_t hero = 0;
    const ItemInstance* it = party_item(type, &hero);
    if (!it) return fail("Gegenstand " + num(type) + " nicht im Rucksack");
    if (!it->equipped && !items_.use(s, hero, it->uid)) return fail("Gegenstand " + num(type) + " nicht ausrüstbar");
    return true;
}

// The melee weapon in the hero's bag that strikes hardest at their level. Every weapon has a level limit (word 21), the
// short sword stops at 1, so a player changes swords as David grows.
int Playthrough::best_weapon() const {
    const Actor* p = s.primary_actor();
    if (!p || !s.combat()) return -1;
    int best = -1, most = 0, limit = 0;
    for (const ItemInstance* it : items_.hero_items(ItemSystem::hero_key(*p))) {
        const ItemInfo* w = items_.info(it->type);
        if (!w || w->type != 1 || !w->has_damage) continue;
        const int d = s.combat()->swing_damage(p->handle, *w);
        if (d > most || (d == most && w->raw[21] > limit)) best = it->type, most = d, limit = w->raw[21];
    }
    return best;
}

bool Playthrough::use(int type) {
    int32_t hero = 0;
    const ItemInstance* it = party_item(type, &hero);
    if (!it) return fail("Gegenstand " + num(type) + " nicht im Rucksack");
    return items_.use(s, hero, it->uid) || fail("Gegenstand " + num(type) + " nicht benutzbar");
}

}  // namespace silver::game

#include "game/items_view.h"

#include <algorithm>
#include <map>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/story.h"
#include "gamedata/game_database.h"

namespace silver::game {

namespace {

ui::Icon icon_of(const ItemInfo* i) {
    ui::Icon c;
    if (i && !i->icon.sheet.empty()) c.sheet = i->icon.sheet, c.frame = i->icon.frame;
    return c;
}

// Zweite Zeile unter dem Namen im Inventar (Exe 0x4f3be0).
// melee_damage: what the shown hero does with it (silver.exe 0x496410), only melee weapons show it.
void info_of(const ItemInfo& i, int orb_level, int melee_damage, ui::ItemView& v) {
    switch (i.type) {
        case 6:
            v.info_key = "LEVEL", v.info_value = orb_level;
            break;
        case 1:
        case 7:
            v.info_damage = melee_damage;
            if (i.value_b > 0) v.info_key = "LEVEL", v.info_value = i.value_b;
            break;
        case 2:
        case 11:
            if (i.value_b > 0) v.info_key = "LEVEL", v.info_value = i.value_b;
            break;
        case 3:
            v.info_key = "DEFENCE", v.info_value = i.value_a;
            break;
        case 8:
            v.info_value = i.value_a;
            break;
        default:
            break;
    }
}

}  // namespace

bool inventory_place(const ItemInfo& item, int* column, int* slot) {
    constexpr int kStory = -2, kKeys = -3, kFirstColumn = 2;  // Untermenü 2 (Kugeln) bis 11 (Schlüssel)
    *slot = 0;
    if (item.category == kStory)
        *column = 3;
    else if (item.category == kKeys)
        *column = ui::kInventoryColumns - 1;
    else if (item.category >= kFirstColumn && item.category < kFirstColumn + ui::kInventoryColumns)
        *column = item.category - kFirstColumn, *slot = item.sub_index & 7;
    else
        return false;
    return true;
}

int pie_category_of(const ItemSystem& items, int type) {
    const ItemInfo* i = items.info(type);
    if (!i || !i->icon.sheet.size()) return -1;
    if (type == ItemSystem::kGold || type == ItemSystem::kQuiver || type == ItemSystem::kFireQuiver) return -1;
    if (type == ItemSystem::kLycanAmulet) return int(ui::PieCategory::MagicItems);  // the only one of type 16
    if (i->category == 4) return int(ui::PieCategory::MagicItems);  // also the magic weapons and the golem scroll
    if (i->kind == ItemKind::Story) return int(ui::PieCategory::Backpack);  // auch wenn in die Hand nehmbar
    switch (items.slot_of(type)) {
        case EquipSlot::Weapon:
            return int(ui::PieCategory::HandWeapons);
        case EquipSlot::Ranged:
            return i->kind == ItemKind::Vial ? int(ui::PieCategory::Backpack) : int(ui::PieCategory::Ranged);
        case EquipSlot::Orb:
            return int(ui::PieCategory::MagicOrbs);
        case EquipSlot::Magic:
            return int(ui::PieCategory::MagicItems);
        case EquipSlot::Shield:
            return int(ui::PieCategory::Shields);
        case EquipSlot::Special:
            return int(ui::PieCategory::Specials);
        default:
            break;
    }
    if (i->kind == ItemKind::Food) return int(ui::PieCategory::Food);
    return int(ui::PieCategory::Backpack);
}

namespace {

// Je Art: Zahl in der Gruppe, Vertreter (bevorzugt beim Helden current), ausgerüstet beim Helden current.
struct ItemGroup {
    int count = 0;
    const ItemInstance* rep = nullptr;
    bool rep_current = false;
    bool equipped = false;
    bool free = false;  // ein Stück, das kein anderer Held trägt
};

// Nach Gegenstandsnummer wie in item_table; die Stücke in der Reihenfolge ihrer Kennung, also deterministisch.
std::map<int, ItemGroup> group_items(const GameSession& s, const ItemSystem& items, const std::string& cur_key) {
    std::vector<const ItemInstance*> all = items.party_items(s);
    std::sort(all.begin(), all.end(), [](const ItemInstance* a, const ItemInstance* b) { return a->uid < b->uid; });
    std::map<int, ItemGroup> groups;
    for (const ItemInstance* it : all) {
        ItemGroup& g = groups[it->type];
        g.count += std::max(1, it->count);
        const bool mine = it->owner == cur_key;
        if (!g.rep || (mine && !g.rep_current) || (mine && it->equipped)) g.rep = it, g.rep_current = mine;
        if (mine && it->equipped) g.equipped = true;
        if (mine || !it->equipped) g.free = true;
    }
    return groups;
}

void show_ammo(const ItemSystem& items, int type, bool equipped, ui::ItemView& v) {
    // The ring counts arrows for the sling (type 8) too, a guess; shooting it takes none.
    const char* k = type == 8 ? "Arrows" : ItemSystem::ammo_kind_of(type);
    if (!*k) return;
    const AmmoKind* ak = items.data().ammo_kind(k);
    if (ak && ak->max > 0) {
        v.charge = std::max(0, items.ammo(k));
        v.charge_max = ak->max;
    }
    // Exe 0x511f00: ohne Munition nur noch für den, der sie schon trägt
    if (items.ammo(k) <= 0 && !equipped) v.available = false;
}

// One kind of item the party holds: its number, its table entry and the group of its pieces.
struct HeldKind {
    int type = 0;
    const ItemInfo& info;
    const ItemGroup& group;
};

ui::ItemView item_view(const ItemSystem& items, const HeldKind& held, bool transformed) {
    const int type = held.type;
    const ItemInfo& i = held.info;
    const ItemGroup& g = held.group;
    ui::ItemView v;
    v.id = g.rep->uid;
    v.icon = icon_of(&i);
    v.name_key = i.key;
    constexpr int kSingle = 0x2000;  // Wurfwaffen und Spezialangriffe: keine Zahl (Exe 0x4f2240)
    v.count = g.count > 1 && !(i.flags & kSingle) ? g.count : -1;
    v.equipped = g.equipped;
    v.available = g.free;
    const EquipSlot slot = items.slot_of(type);
    const bool last_orb = slot == EquipSlot::Orb && i.sub_index % 16 == 7;  // achte Kugel: ohne Stufe und Schüsse
    if (slot == EquipSlot::Orb) {
        v.level = last_orb ? 0 : std::max(1, g.rep->level);
        v.glow = i.raw[23];
    }
    // Exe 0x4f28a0: Bild 0x2e hat keine Schusszahl
    v.shows_shots = i.icon_value != 0x2e && !last_orb && (i.type == 2 || i.type == 11 || i.type == 6);
    if (slot == EquipSlot::Special || (i.charge_flags & ItemInfo::kChargeKept))
        v.charge = std::max(0, std::min(100, g.rep->charge));
    if (slot == EquipSlot::Shield && i.value_a > 0) {
        const int str = g.rep->strength < 0 ? i.value_a : g.rep->strength;
        v.charge = std::max(0, str);
        v.charge_max = i.value_a;
    }
    show_ammo(items, type, g.equipped, v);
    // Exe 0x4f2070: golem and amulet only with a full charge; the werewolf can use nothing but food.
    if (transformed ? i.kind != ItemKind::Food : !items.ready(*g.rep)) v.available = false;
    return v;
}

void put_on_ring(const ItemSystem& items, const HeldKind& held, const ui::ItemView& v, ui::PartyView& out) {
    const ItemInfo& i = held.info;
    const int cat = pie_category_of(items, held.type);
    if (cat < 0) return;
    if (cat != int(ui::PieCategory::Backpack))
        out.items[size_t(cat)].push_back(v);
    else if (i.kind == ItemKind::Potion || i.kind == ItemKind::Vial)
        out.potions.push_back(v);
    else if (i.kind == ItemKind::Key && i.category == -3)
        out.keys.push_back(v);
    else
        out.story.push_back(v);
}

void show_shield(const ItemSystem& items, const std::string& key, ui::HeroView& hv) {
    const ItemInstance* sh = items.equipped(key, EquipSlot::Shield);
    if (!sh) {
        hv.shield = hv.shield_max = 0;
        return;
    }
    const ItemInfo* i = items.info(sh->type);
    hv.shield_max = i ? std::max(1, i->value_a) : 1;
    hv.shield = sh->strength < 0 ? hv.shield_max : sh->strength;
}

void show_character(const CharacterInfo& c, ui::HeroView& hv) {
    if (c.has_stats) {
        hv.level = std::max(1, c.stats.level);
        hv.strength = c.stats.strength;
        hv.dexterity = c.stats.dexterity;
        hv.ranged_skill = c.stats.ranged;
        hv.constitution = c.stats.constitution;
        hv.wisdom = c.stats.wisdom;
        hv.armour = c.stats.armour;
    }
    if (!c.display_name.empty()) hv.name = c.display_name;
}

// Je Held: Schild (Balken), Kugel (neben dem Porträt), Werte aus der GameDatabase.
void fill_hero_views(const GameSession& s, const ItemSystem& items, const std::vector<std::string>& keys,
                     ui::PartyView& out) {
    for (size_t h = 0; h < out.heroes.size() && h < keys.size(); ++h) {
        ui::HeroView& hv = out.heroes[h];
        const Fighter* f = s.combat() ? s.combat()->fighter(s.party()[h].handle) : nullptr;
        hv.shots = f ? f->shot_limit : -1;
        show_shield(items, keys[h], hv);
        const ItemInstance* orb = items.equipped(keys[h], EquipSlot::Orb);
        hv.orb = orb && orb->type >= 0 && orb->type < 8 ? orb->type : -1;
        if (const CharacterInfo* c = items.db().character(keys[h])) show_character(*c, hv);
    }
}

}  // namespace

void fill_item_view(const GameSession& s, const ItemSystem& items, int current, ui::PartyView& out) {
    const ItemsState& st = items.state();
    std::string cur_key;
    std::vector<std::string> keys;
    for (size_t i = 0; i < s.party().size(); ++i) {
        const Actor* a = s.actor(s.party()[i].handle);
        keys.push_back(a ? ItemSystem::hero_key(*a) : std::string());
    }
    if (current >= 0 && size_t(current) < keys.size()) cur_key = keys[size_t(current)];
    out.current = current;
    const Actor* hero =
        current >= 0 && size_t(current) < s.party().size() ? s.actor(s.party()[size_t(current)].handle) : nullptr;
    const bool transformed = hero && items.hero_transformed(s, *hero);
    out.food_only = transformed;

    const std::map<int, ItemGroup> groups = group_items(s, items, cur_key);
    for (auto& v : out.items) v.clear();
    out.potions.clear(), out.keys.clear(), out.story.clear(), out.inventory.clear();
    for (const auto& kv : groups) {
        const ItemInfo* i = items.info(kv.first);
        if (!i) continue;
        const HeldKind held{kv.first, *i, kv.second};
        ui::ItemView v = item_view(items, held, transformed);
        if (v.icon.valid() && inventory_place(*i, &v.column, &v.slot)) {
            const int damage = hero && s.combat() ? s.combat()->shown_damage(hero->handle, *i) : 0;
            info_of(*i, std::max(1, kv.second.rep->level), damage, v);
            out.inventory.push_back(v);
        }
        put_on_ring(items, held, v, out);
    }
    out.gold = st.gold;
    out.arrows = items.ammo("Arrows");
    out.fire_arrows = items.ammo("Fire");
    out.map = s.story().map_available();
    const ItemInfo* shown = st.picked_up >= 0 ? items.info(st.picked_up) : nullptr;
    out.picked_up = shown ? icon_of(shown) : ui::Icon();
    out.picked_up_name = shown ? shown->text : std::string();
    fill_hero_views(s, items, keys, out);
}

}  // namespace silver::game

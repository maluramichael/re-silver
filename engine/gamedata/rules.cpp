#include "gamedata/rules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace silver::rules {

float walk_speed(const CharacterInfo& c) {
    if (c.walk_frames > 0 && c.walk_distance > 0) return float(c.walk_distance / c.walk_frames * kAnimFps);
    return float(kWalkCycleDistance / kWalkCycleFrames * kAnimFps);
}

float run_speed(const CharacterInfo& c) {
    if (c.run_frames > 0 && c.run_distance > 0) return float(c.run_distance / c.run_frames * kAnimFps);
    return walk_speed(c) * kRunFallback;
}

namespace {
int vary(int damage, double roll) {
    roll = std::max(0.0, std::min(0.999999, roll));
    const int pct = kVarianceMin + int(roll * (kVarianceMax - kVarianceMin + 1));
    return std::max(1, damage * pct / 100);
}
}  // namespace

int ranged_damage(const CharStats& a, int base_damage, double roll) {
    return vary(std::max(1, base_damage) + a.ranged / kRangedDivisor, roll);
}

namespace {

// Stufe 1 bis 16 und ihr Teiler (Exe 0x6baad8). Das Begrenzen ist eigene Vorsicht, die Exe liest ohne Prüfung.
int damage_level(int level) {
    return std::max(1, std::min(16, level));
}
constexpr float kDamageDivisor[17] = {40,  40,  52,  68,  88,  114,  149,  193, 251,
                                      326, 424, 551, 717, 932, 1212, 1575, 2047};

// 80 % fest, dazu 1 bis 40 % (mindestens 1) gewürfelt, gerundet.
float spread_damage(float v, double roll) {
    const int n = int(std::max(1.0f, v * 0.4f));
    return v * 0.8f + float(int(roll * n) + 1) + 0.5f;
}

}  // namespace

int shot_damage(const std::vector<int32_t>& rec, bool magic, const CharStats& s, bool foe, double roll, int base_ranged,
                int weapon_cap) {
    if (rec.size() < 12 || rec[1] <= 0) return 0;
    int n = damage_level(s.level);
    float stat = 0, base = float(rec[1]);
    if (magic) {
        stat = float(rec[3] ? s.strength : s.wisdom);
        for (int i = 1; i < n; ++i) base = float(base * 0.15 + base);
    } else {
        stat = float(s.ranged);
        if (weapon_cap > 0 && weapon_cap < n) {
            n = weapon_cap;
            stat = float(base_ranged);
            for (int i = 1; i < n; ++i) stat = float(stat * 0.2 + stat);
        }
        for (int i = 1; i < n; ++i) base = float(base * 0.2 + base + i);
    }
    float v = stat / kDamageDivisor[n] * base;
    if (foe && n < rec[0]) v = std::max(1.0f, v * (float(n) / float(rec[0])));
    float d = spread_damage(v, roll);
    if (rec[4] > 0) d = std::min(d, float(rec[4]));
    return int(d);
}

int area_damage(const std::vector<int32_t>& rec, const CharStats& s, double roll) {
    if (rec.size() < 12 || rec[2] <= 0 || ((rec[11] & 4) && !(rec[11] & 0x80))) return 0;
    const int n = damage_level(s.level);
    float base = float(rec[2]);
    for (int i = 1; i < n; ++i) base = float(base * 0.2 + base);
    float v = float(rec[3] ? s.strength : s.wisdom) / kDamageDivisor[n] * base;
    if (n < rec[0]) v = std::max(1.0f, v * (float(n) / float(rec[0])));
    return int(spread_damage(v, roll));
}

namespace {

// v x (1 + rate)^(level - 1), in float wie die Exe.
float grown(float v, int level, double rate) {
    for (int i = 1; i < level; ++i) v = float(double(v) * rate + double(v));
    return v;
}

bool is_melee_weapon(const ItemInfo& w) {
    return w.type == 1 || w.type == 7;
}

// Waffenklasse der Figur (0x48dfa0): sie muss zur Lieblingsklasse passen (+ 0xd8).
int32_t weapon_class(const ItemInfo& w) {
    if (w.raw[5] == 2 && w.type != 6 && w.type != 16) return w.raw[7] ? 0x40000 : 0x20000;
    return is_melee_weapon(w) ? 0x30000 : 0x10000;
}

// Welche der vier Zahlen der Waffe ein Angriffscode nimmt (Sprungtabelle 0x496e3c).
int melee_slot(int code) {
    if (code == 10 || code == 11 || code == 29) return 3;
    if ((code >= 12 && code <= 15) || code == 30 || code == 31) return 1;
    return code == 16 || code == 17 ? 2 : 0;
}

// Blow of a melee weapon with the given damage number, without rolls.
float weapon_swing(const CharStats& a, const ItemInfo& w, const MeleeHit& h, float value) {
    int level = a.level;
    float str = float(a.strength);
    // Über der Grenze der Waffe (Wort 21) zählt die Grenze, mit der Grundstärke; außer die Waffe trifft eine Schwäche.
    if (!(w.element & h.victim_weak) && w.raw[21] < a.level)
        level = w.raw[21], str = grown(float(h.base_strength), damage_level(level), 0.3);
    level = damage_level(level);
    float d = str / kDamageDivisor[level] * grown(value, level, 0.2) * 0.5f;
    if (weapon_class(w) == h.pref_class && w.id == h.pref_item) d = float(double(d) * 1.7);
    return d;
}

// Hieb mit Nahkampfwaffe (Typ 1 und 7) vor den gemeinsamen Schritten.
float armed_swing(const CharStats& a, const ItemInfo& w, const MeleeHit& h) {
    float value = float(w.damage[melee_slot(h.code)]);
    int need = 0;
    if (h.code >= 20 && h.code <= 27) {  // Spezialangriffe: feste Werte mit Mindeststufe
        static constexpr float kValue[8] = {10, 20, 30, 40, 50, 60, 70, 100};
        static constexpr int kNeed[8] = {1, 2, 3, 6, 7, 9, 10, 10};
        value = kValue[h.code - 20], need = kNeed[h.code - 20];
    }
    float d = weapon_swing(a, w, h, value);
    if (h.foe && need > a.level) d = std::max(1.0f, float(a.level) / float(need) * d);
    return d;
}

float bare_swing(const CharStats& a, const MeleeHit& h) {
    double share = 0.04;
    if (h.pref_class == 0x10000 && h.pref_item == -1) {  // Faustkämpfer, z. B. Golems
        const int c = h.code;
        share = c == 10 || c == 11 || c == 29 ? 0.5 : (c >= 12 && c <= 17) || c == 30 || c == 31 ? 0.25 : 0.3;
    }
    const int level = damage_level(a.level);
    return float(a.strength) / kDamageDivisor[level] * grown(float(h.base_strength * share), level, 0.2);
}

}  // namespace

int hit_chance(const CharStats& attacker, const CharStats& victim, int shield) {
    const int a = attacker.strength + attacker.dexterity, d = victim.dexterity + victim.armour;
    if (a <= 0 && d <= 0) return 100;  // own caution: the exe would divide by zero
    const double chance = a < d ? double(float(a) / float(d)) * 50.0 : 50.0 - double(float(d) / float(a)) * 50.0 + 50.0;
    return int(chance) - shield;
}

int melee_damage(const CharStats& a, const ItemInfo* w, const MeleeHit& h, MeleeRolls dice) {
    const float swing = w && is_melee_weapon(*w) ? armed_swing(a, *w, h) : bare_swing(a, h);
    // Die Streuung ist 40 % des Hiebs (mindestens 1), der feste Anteil 80 % des vollen Hiebs (0x496da2).
    const int spread = int(std::max(1.0f, float(double(swing) * 0.4)));
    const double roll = std::max(0.0, std::min(0.999999, dice.roll));
    float dmg = float(double(1 + int(roll * spread)) + double(swing) * 0.8);
    const int r = 1 + int(std::max(0.0, std::min(0.999999, dice.crit)) * 100);
    if (r <= (h.foe ? 3 : 5)) dmg = float(double(dmg) * (h.foe ? 1.72 : 1.85));
    return int(std::lround(dmg));
}

int shown_damage(const CharStats& a, const ItemInfo& w, const MeleeHit& h) {
    if (!is_melee_weapon(w)) return 0;
    const int best = std::max(w.damage[0], std::max(w.damage[3], w.damage[1]));  // the exe leaves out damage[2]
    return int(std::lround(weapon_swing(a, w, h, float(best))));
}

int apply_armour(int damage, const CharStats& d) {
    if (damage <= 0) return 0;
    return std::max(1, damage * kArmourScale / (kArmourScale + std::max(0, d.armour)));
}

int element_damage(const ElementMasks& m, uint32_t element, int damage, bool physical, bool special) {
    if (damage <= 0) return 0;
    if (m.heal & element) return -damage;
    if (m.immune & element) return 0;
    if ((m.weak & element) || (special && (m.weak & 0xff00u))) damage = int(double(damage) * 1.81);
    if ((m.resist & element) || (physical && (m.resist & 0xff00u))) damage = std::max(1, int(double(damage) * 0.22));
    return damage;
}

int shield_left(int points, int damage) {
    return std::max(0, points - std::max(0, damage));
}

double magic_regen(const CharStats& s) {
    return kMagicRegenPerSecond + kMagicRegenPerWisdom * s.wisdom;
}

int spell_cost(const SpellInfo& s, int level, bool area) {
    level = std::max(0, std::min(2, level));
    return area ? s.cost_area[level] : s.cost_ranged[level];
}

int heal_amount(const ItemInfo& item) {
    if (item.kind == ItemKind::Food || (item.kind == ItemKind::Potion && item.value_b == 0)) return item.value_a;
    return 0;
}

int xp_for_kill(const CharStats& e) {
    return kXpPerEnemyLevel * std::max(1, e.level);
}

int xp_for_level(int level) {
    if (level <= 1) return 0;
    return 100 * (level - 1) * level;  // 200, 600, 1200, ...
}

CharStats stats_at_level(const CharStats& base, int level, float hp_growth) {
    CharStats n = base;
    n.level = std::min(level, 16);
    if (hp_growth <= 0) return n;
    float str = float(base.strength), dex = float(base.dexterity), rng = float(base.ranged), wis = float(base.wisdom),
          con = float(base.constitution), hp = float(base.hp), mag = float(base.magic), arm = float(base.armour);
    for (int i = 1; i < n.level; ++i) {
        str += str * 0.3f, dex += dex * 0.3f, rng += rng * 0.2f, wis += wis * 0.3f, con += con * 0.2f;
        hp += hp * hp_growth;
        mag += mag * 0.1f + wis * 0.125f;
        arm += arm * 0.6f;
    }
    auto whole = [](float v) { return int(std::lround(v)); };
    n.strength = whole(str), n.dexterity = whole(dex), n.ranged = whole(rng), n.wisdom = whole(wis);
    n.constitution = whole(con), n.hp = whole(hp), n.magic = whole(mag), n.armour = whole(arm);
    return n;
}

int orb_level(int uses) {
    if (uses >= kOrbUsesPerLevel[1]) return 2;
    if (uses >= kOrbUsesPerLevel[0]) return 1;
    return 0;
}

std::vector<std::string> describe(const GameDatabase& db) {
    std::vector<std::string> out;
    char buf[512];
    const CharacterInfo* david = db.character("david");
    if (david) {
        std::snprintf(buf, sizeof(buf),
                      "David: gehen %.0f in %d Bildern = %.0f Einheiten/s, laufen %.0f in %d Bildern = %.0f/s",
                      david->walk_distance, david->walk_frames, walk_speed(*david), david->run_distance,
                      david->run_frames, run_speed(*david));
        out.push_back(buf);
        const CharacterInfo* grunt = db.character("sgrunt");
        const ItemInfo* sword = db.item(16);
        if (grunt && sword) {
            MeleeHit h;
            h.code = 10, h.base_strength = david->stats.strength;  // Ausfall
            std::snprintf(buf, sizeof(buf), "Beispiel David (STR %d) mit %s: Ausfall %d bis %d Schaden (sgrunt HP %d)",
                          david->stats.strength, sword->model_name.c_str(),
                          melee_damage(david->stats, sword, h, {0.0, 0.99}),
                          melee_damage(david->stats, sword, h, {0.999, 0.99}), grunt->stats.hp);
            out.push_back(buf);
        }
        std::snprintf(buf, sizeof(buf), "David: Magie %d, Erholung %.2f Punkte/s", david->stats.magic,
                      magic_regen(david->stats));
        out.push_back(buf);
    }
    for (const SpellInfo& s : db.spells) {
        std::snprintf(buf, sizeof(buf),
                      "Zauber %s: Kosten fern %d/%d/%d, Fläche %d/%d/%d, Schaden fern %d/%d/%d, Fläche %d/%d/%d",
                      s.name.c_str(), s.cost_ranged[0], s.cost_ranged[1], s.cost_ranged[2], s.cost_area[0],
                      s.cost_area[1], s.cost_area[2], s.record_ranged[0], s.record_ranged[1], s.record_ranged[2],
                      s.record_area[0], s.record_area[1], s.record_area[2]);
        out.push_back(buf);
    }
    for (int l = 2; l <= 5; ++l) {
        std::snprintf(buf, sizeof(buf), "Stufe %d ab %d Erfahrung", l, xp_for_level(l));
        out.push_back(buf);
    }
    return out;
}

}  // namespace silver::rules

namespace silver {
std::vector<std::string> describe_rules(const GameDatabase& db) {
    return rules::describe(db);
}
}  // namespace silver

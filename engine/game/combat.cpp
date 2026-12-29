#include "game/combat.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "assets/game_data.h"
#include "assets/script.h"
#include "core/file.h"
#include "core/log.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/generators.h"
#include "game/items_system.h"
#include "game/magic.h"
#include "game/magic_items.h"
#include "script/null_api.h"
#include "script/vm.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / kPi;
}

float wrap180(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

// Platz in der Angriffstabelle zu einem Angriffscode (gen_anim.sct, belegt: Wort 0 der Sätze auf diesen Plätzen).
int slot_for_code(int32_t code) {
    switch (code) {
        case attack_code::kQuick:
            return 0;
        case attack_code::kLunge:
            return 10;
        case attack_code::kSwipeLeft:
            return 12;
        case attack_code::kSwipeRight:
            return 14;
        case attack_code::kTurnA:
            return 16;
        case attack_code::kTurnC:
            return 17;
        case attack_code::kUp:
            return 18;
        default:
            break;
    }
    if ((code >> 16) == 3) return code & 0xffff;  // Spezialangriffe (3 << 16) | Platz 20 bis 27
    if (code >= 0 && code < 28) return code;      // Platznummer (6 bis 9)
    return -1;
}

rules::AttackKind kind_for_code(int32_t code) {
    switch (code) {
        case attack_code::kLunge:
            return rules::AttackKind::Lunge;
        case attack_code::kSwipeLeft:
            return rules::AttackKind::SwipeLeft;
        case attack_code::kSwipeRight:
            return rules::AttackKind::SwipeRight;
        case attack_code::kTurnA:
        case attack_code::kTurnC:
            return rules::AttackKind::Back;
        case attack_code::kUp:
            return rules::AttackKind::Overhead;
        default:
            break;
    }
    if ((code >> 16) == 3) return rules::AttackKind::Special;
    return rules::AttackKind::Quick;
}

// Treffergeometrie je Angriff (eigene Regel, nach den Namen der Animationen und Handbuch S. 6, 7): Winkelbereich
// relativ zur Blickrichtung (+ = links, +x bei Blick nach +z; David hat LFoot bei +x, docs/module-szene.md) und
// Faktor auf die Reichweite. arc_min > arc_max heißt "außerhalb": Hieb nach hinten (Drehung um 180 Grad).
void geometry_for_code(int32_t code, float& arc_min, float& arc_max, float& reach_mult) {
    reach_mult = 1.0f;
    switch (code) {
        case attack_code::kLunge:
            arc_min = -30, arc_max = 30, reach_mult = 1.35f;
            break;  // Stoß, Schritt nach vorn
        case attack_code::kSwipeLeft:
            arc_min = -30, arc_max = 110;
            break;
        case attack_code::kSwipeRight:
            arc_min = -110, arc_max = 30;
            break;
        case attack_code::kTurnA:
        case attack_code::kTurnC:
            arc_min = 100, arc_max = -100;
            break;
        case attack_code::kUp:
            arc_min = -45, arc_max = 45;
            break;
        default:
            if ((code >> 16) == 3)
                arc_min = -180, arc_max = 180, reach_mult = 1.2f;  // Spezial: rundum
            else
                arc_min = -50, arc_max = 50;  // schneller Hieb
            break;
    }
}

bool in_arc(float rel, float arc_min, float arc_max) {
    if (arc_min <= arc_max) return rel >= arc_min && rel <= arc_max;
    return rel >= arc_min || rel <= arc_max;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------
// Verwaltung

void CombatSystem::attach(GameSession& session) {
    s_ = &session;
    db_ = session.characters().database();
    fighters_.clear();
    events_.clear();
    rng_ = 0x51a7e5u ^ session.seed_salt();
    party_dead_ = false;
    boss_ = {};
    demon_ = {};
    rend_ = {};
    drake_ = {};
    apoc_ = {};
    dragade_ = {};
    impboss_ = {};
    plague_ = {};
    shaman_ = {};
    tarra_ = {};
    firel_ = {};
    sweep_ = 0;
    level_up_until_ = 0;
}

int CombatSystem::level_up_left() const {
    const int64_t left = s_ ? level_up_until_ - s_->ticks() : 0;
    return left > 0 && left <= kLevelUpTicks ? int(left) : 0;  // oberhalb: ein älterer Stand ist geladen
}

Fighter* CombatSystem::get(int32_t handle) {
    auto it = fighters_.find(handle);
    return it == fighters_.end() ? nullptr : &it->second;
}

const Fighter* CombatSystem::fighter(int32_t handle) const {
    auto it = fighters_.find(handle);
    return it == fighters_.end() ? nullptr : &it->second;
}

Actor* CombatSystem::actor(int32_t handle) {
    return s_ ? s_->find(handle) : nullptr;
}
const Actor* CombatSystem::actor(int32_t handle) const {
    return s_ ? s_->actor(handle) : nullptr;
}

double CombatSystem::roll() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return double(rng_ >> 8) / double(1u << 24);
}

int CombatSystem::stat(const Actor& a, uint32_t offset) const {
    return s_->vars_.object_field(a.handle, GameVars::kCharacterStats, offset);
}

void CombatSystem::set_stat(const Actor& a, uint32_t offset, int v) {
    s_->vars_.set_object_field(a.handle, GameVars::kCharacterStats, offset, v);
}

// Werte aus den Objektfeldern (character_stats_p, Versätze wie in engine/gamedata): so wirken Zuweisungen der
// Raumskripte ("gamevar HP = int 8" in aftastep) auf den Kampf.
CharStats CombatSystem::stats(const Actor& a) const {
    CharStats s;
    s.level = stat(a, 4);
    s.strength = stat(a, 8);
    s.dexterity = stat(a, 12);
    s.ranged = stat(a, 16);
    s.wisdom = stat(a, 20);
    s.constitution = stat(a, 24);
    s.hp = stat(a, 28);
    s.magic = stat(a, 32);
    s.armour = stat(a, 44);
    return s;
}

bool CombatSystem::is_primary(int32_t handle) const {
    return s_->led_by_player(handle);
}

void CombatSystem::event(CombatEvent::Kind k, int32_t attacker, int32_t target, int32_t code, int damage) {
    CombatEvent e;
    e.kind = k;
    e.tick = s_->tick_;
    e.attacker = attacker;
    e.target = target;
    e.code = code;
    e.damage = damage;
    if (events_.size() > 4096) events_.erase(events_.begin(), events_.begin() + 1024);
    events_.push_back(e);
}

// Grundwaffe aus dem Figurenskript: Skript 0 ruft fn_84(script_object, n) (david, grandad, sekune, vivienne: 16
// Kurzschwert, jug: 20; Erhebung über silver-sct out/*.tsct). Vermutet: die Waffe, die die Figur von Haus aus führt,
// solange es keine Ausrüstung über das Kreismenü gibt (Gegenstände-Baustein).
int CombatSystem::default_weapon(const CharacterInfo& c) {
    auto it = default_weapons_.find(c.name);
    if (it != default_weapons_.end()) return it->second;
    int item = -1;
    if (!c.script.empty()) {
        try {
            std::vector<uint8_t> bytes = read_file(s_->data_.path(c.script));
            ScriptFile file = parse_script({bytes.data(), bytes.size()});
            NullApi api;
            GameVars vars;
            ScriptVm vm(api, vars);
            vm.set_trace([&](const ScriptVm::CallTrace& t) {
                if (t.function == 84 && t.argc >= 2 && item < 0) item = t.args[1];
            });
            vm.load(file, "chars/" + c.name, "chars");
            vars.set_global(GameVars::kScriptObject, 1);
            if (!file.scripts.empty()) vm.run(0);
        } catch (const std::exception& e) {
            log_line("Kampf: Figurenskript %s: %s", c.script.c_str(), e.what());
        }
    }
    default_weapons_[c.name] = item;
    return item;
}

void CombatSystem::equip(int32_t handle, int item) {
    Fighter* f = get(handle);
    Actor* a = actor(handle);
    const ItemInfo* it = db_ ? db_->item(item) : nullptr;
    if (!f || !a || !it) return;
    switch (it->kind) {
        case ItemKind::HandWeapon:
        case ItemKind::MagicWeapon:
            f->weapon = item;
            break;
        case ItemKind::Shield:
            f->shield = item;
            a->shield = a->shield_max = std::max(1, it->value_a);
            break;
        case ItemKind::Launcher:
        case ItemKind::Thrown:
            f->ranged = item;
            break;
        default:
            if (it->type == ItemSystem::kMagicWeaponType) f->weapon = item;  // the hammer 100, a story item
            break;
    }
}

void CombatSystem::unequip(int32_t handle, int item) {
    Fighter* f = get(handle);
    Actor* a = actor(handle);
    if (!f || !a) return;
    if (f->weapon == item) f->weapon = -1;
    if (f->ranged == item) f->ranged = -1;
    if (f->shield == item) f->shield = -1, a->shield = a->shield_max = 0;
}

int32_t CombatSystem::spawn_enemy(int32_t enemy_type, int32_t id, const Vec3& pos, float yaw) {
    if (!s_ || !s_->room_) return 0;
    const std::string who = enemy_character(enemy_type);
    if (who.empty()) return 0;
    Actor& a = s_->create_actor(who, pos, yaw, enemy_type);
    a.enemy = true;
    if (a.set && a.set->char_handle > 0) a.handle_id = a.set->char_handle + id;
    Vec3 g;
    if (s_->room_->mesh.ground(pos, g)) a.position = g;
    return a.handle;
}

std::string CombatSystem::enemy_character(int32_t enemy_type) {
    const EnemyType* e = db_ ? db_->enemy(enemy_type) : nullptr;
    if (!e || e->folder.empty()) return std::string();
    return e->template_name;  // "fsgrunt", "hgrandad.": Ordner über die Vorsilbenregel (animation_set.h)
}

void CombatSystem::actor_created(int32_t handle, int32_t enemy_type) {
    Actor* a = actor(handle);
    if (!a) return;
    Fighter f;
    f.handle = handle;
    f.enemy_type = enemy_type;
    f.info = a->set ? a->set->info : nullptr;
    if (const EnemyType* e = db_ && enemy_type >= 0 ? db_->enemy(enemy_type) : nullptr) {
        f.prefix = e->prefix;
        if (shaman_kind(f) && shaman_.handle != handle) shaman_ = {handle};
        if (tarra_kind(f) && tarra_.handle != handle) tarra_ = {handle};
        // Zustand 1: verdante/arena wartet mit 101 darauf, ehe das Skript die Plätze schickt.
        if (firel_kind(f) && firel_.handle != handle) firel_ = {}, firel_.handle = handle, firel_.state = 1;
        if (e->ai_level >= 0) f.ai_level = e->ai_level;
        if (!f.info && e->character >= 0 && size_t(e->character) < db_->characters.size())
            f.info = &db_->characters[size_t(e->character)];
    }
    fighters_[handle] = f;
    init_fighter(fighters_[handle], *a);
    const EnemyType* type = db_ && enemy_type >= 0 ? db_->enemy(enemy_type) : nullptr;
    if (type && type->ai_kind == 18) rend_bind(fighters_[handle], *a);
    impboss_bind(fighters_[handle], *a);
}

void CombatSystem::init_fighter(Fighter& f, Actor& a) {
    // Werte als Objektfelder (Versätze wie CharStats). Heldenwerte überleben Raumwechsel in den Spielvariablen.
    if (stat(a, 28) == 0 && stat(a, 8) == 0) {
        CharStats s;
        if (f.info && f.info->has_stats)
            s = f.info->stats;
        else
            s.level = 1, s.strength = 20, s.dexterity = 20, s.ranged = 20, s.wisdom = 10, s.constitution = 20,
            s.hp = std::max(10, a.hp), s.magic = a.mp, s.armour = 5;
        set_stat(a, 4, s.level);
        set_stat(a, 8, s.strength);
        set_stat(a, 12, s.dexterity);
        set_stat(a, 16, s.ranged);
        set_stat(a, 20, s.wisdom);
        set_stat(a, 24, s.constitution);
        set_stat(a, 28, s.hp);
        set_stat(a, 32, s.magic);
        set_stat(a, 44, s.armour);
        // Element-Masken aus Skript 0 der Figur (rules::ElementMasks).
        // + 0xd8 und + 0xdc: Lieblings-Waffenklasse und Lieblingswaffe (Nahkampf, 0x4967e0).
        for (uint32_t offset : {108u, 112u, 116u, 168u, 216u, 220u}) {
            int32_t mask = 0;
            if (f.info)
                for (const ObjectField& field : f.info->fields)
                    if (field.ptr == GameVars::kCharacterStats && field.offset == offset) mask = field.value;
            set_stat(a, offset, mask);
        }
        // Tode und "liegt" gelten der neuen Figur nicht (Kennungen wiederholen sich, game/combat_shaman.cpp).
        set_stat(a, 68, 0);
        s_->vars_.set_object_field(a.handle, GameVars::kObject, GameVars::kObjectFlags, 0);
        take_marks(f, a);
    }
    // Lebenspunkte: Actor::hp/hp_max sind die Quelle, das Objektfeld + 28 der Spiegel für die Skripte.
    a.hp = std::max(0, stat(a, 28));
    a.hp_max = std::max(1, a.hp);
    f.hp_seen = a.hp;
    // Magie: Actor::mp/mp_max führt MagicSystem (Kosten, Erholung); hier nur der Anfangswert, wenn die Figur keinen
    // hat.
    if (a.mp_max <= 0 && stat(a, 32) > 0) a.mp = a.mp_max = stat(a, 32);
    // Ausrüstung: Gegner aus chartemp.sct (ausgerüstete Gegenstände), sonst die Grundwaffe des Figurenskripts.
    if (f.enemy_type >= 0 && db_) {
        if (const EnemyType* e = db_->enemy(f.enemy_type))
            for (const EnemyItem& it : e->items)
                if (it.equipped) equip(f.handle, it.item);
    }
    if (f.weapon < 0 && f.info) {
        const int w = default_weapon(*f.info);
        if (w >= 0) equip(f.handle, w);
    }
    sync_actor(f, a);
}

// Abgleich Actor::hp mit dem Objektfeld character_stats_p + 28: hat ein Skript das Feld seit dem letzten Abgleich
// gesetzt (aftastep "gamevar HP = int 8"), gilt der Wert des Skripts; sonst gilt Actor::hp (Magie, Gegenstände,
// Tests ändern dort) und wird ins Feld geschrieben.
void CombatSystem::sync_actor(Fighter& f, Actor& a) {
    const int field = stat(a, 28);
    if (f.hp_seen >= 0 && field != f.hp_seen) a.hp = field;
    if (a.hp < 0) a.hp = 0;
    // Das Maximum ist in der Exe ein eigenes Feld (+36, 0x48bea0): rain/tavern01 setzt die Lebenspunkte während der
    // Schlägerei auf 100000 und danach zurück, die Leiste bleibt.
    if (field != a.hp) set_stat(a, 28, a.hp);
    f.hp_seen = a.hp;
}

void CombatSystem::set_hp(Actor& a, int hp) {
    a.hp = std::max(0, hp);
    set_stat(a, 28, a.hp);
    if (Fighter* f = get(a.handle)) f->hp_seen = a.hp;
}

// Ausrüstung der Helden aus dem Rucksack (ItemSink::hero_equipment, Gegenstände-Baustein): in jedem Takt abgleichen,
// damit Schaden, Reichweite und Schildstärke dem Kreismenü folgen. Ohne Gegenstände-Baustein bleibt die eigene
// Ausrüstung (Grundwaffe aus fn_84). Gegner behalten immer ihre Kampfausrüstung aus chartemp.sct.
void CombatSystem::sync_equipment(Fighter& f, Actor& a) {
    if (!a.hero || !s_->sinks_.items) return;
    ItemSink::HeroEquipment eq;
    if (!s_->sinks_.items->hero_equipment(*s_, a, eq)) return;
    if (f.weapon != eq.weapon) {
        if (f.weapon >= 0) unequip(a.handle, f.weapon);
        if (eq.weapon >= 0) equip(a.handle, eq.weapon);
        f.weapon = eq.weapon;
    }
    if (f.ranged != eq.ranged) {
        if (f.ranged >= 0) unequip(a.handle, f.ranged);
        if (eq.ranged >= 0) equip(a.handle, eq.ranged);
        f.ranged = eq.ranged;
    }
    if (f.shield != eq.shield) {
        if (f.shield >= 0) unequip(a.handle, f.shield);
        if (eq.shield >= 0) equip(a.handle, eq.shield);
        f.shield = eq.shield;
    }
    if (f.shield >= 0) {
        const int strength = eq.shield_strength < 0 ? a.shield_max : eq.shield_strength;
        a.shield = std::min(a.shield_max, std::max(0, strength));
    }
}

void CombatSystem::room_entered() {
    if (rend_.handle && !actor(rend_.handle)) rend_ = {};
    if (drake_.handle && !actor(drake_.handle)) drake_ = {}, thaw();
    if (apoc_.handle && !actor(apoc_.handle)) apoc_ = {};
    if (dragade_.handle && !actor(dragade_.handle)) dragade_ = {};
    if (impboss_.handle && !actor(impboss_.handle)) impboss_ = {};
    if (plague_.handle && !actor(plague_.handle)) plague_ = {};
    if (shaman_.handle && !actor(shaman_.handle)) shaman_ = {};
    if (tarra_.handle && !actor(tarra_.handle)) tarra_ = {};
    if (firel_.handle && !actor(firel_.handle)) firel_ = {};
    sweep_ = 0;
    shots_.clear();
    for (auto it = fighters_.begin(); it != fighters_.end();) {
        Actor* a = actor(it->first);
        if (!a) {
            it = fighters_.erase(it);
            continue;
        }
        Fighter& f = it->second;
        f.forced = f.target = 0;
        f.pending_action = 0;
        f.alarmed = false;
        if (!a->dead) f.phase = Phase::Idle;
        a->engaged = 0;
        ++it;
    }
}

const ItemInfo* CombatSystem::weapon_item(int32_t handle) const {
    const Fighter* f = fighter(handle);
    if (!f || !db_) return nullptr;
    if (f->weapon >= 0) return db_->item(f->weapon);
    return nullptr;
}

const ItemInfo* CombatSystem::shield_item(int32_t handle) const {
    const Fighter* f = fighter(handle);
    return f && db_ && f->shield >= 0 ? db_->item(f->shield) : nullptr;
}

// ---------------------------------------------------------------------------------------------------------
// Seiten

Side CombatSystem::side(int32_t handle) const {
    const Actor* a = actor(handle);
    const Fighter* f = fighter(handle);
    if (!a) return Side::Neutral;
    const int32_t t = f ? f->type : 0;
    if (t) {
        if (t & kTypeFoe) return Side::Foe;
        if ((t & kTypeHero) || is_golem(handle)) return Side::Hero;
        return Side::Neutral;
    }
    if (a->hero) return Side::Hero;
    if (a->prefix('f') || (f && f->prefix == 'f')) return Side::Foe;
    return Side::Neutral;
}

bool CombatSystem::hostile(int32_t a, int32_t b) const {
    if (a == b) return false;
    const Side sa = side(a), sb = side(b);
    return (sa == Side::Foe && sb == Side::Hero) || (sa == Side::Hero && sb == Side::Foe);
}

char CombatSystem::list_of(int32_t handle) const {
    const Actor* a = actor(handle);
    const Fighter* f = fighter(handle);
    if (!a) return 0;
    const int32_t t = f ? f->type : 0;
    if (t & kTypeHero) return 'h';
    if (t & kTypeFoe) return 'f';
    if (t & kTypeNeutral) return 'n';
    if (a->hero) return 'h';
    if (f && f->prefix) return f->prefix;
    return a->id.empty() ? 0 : char(std::tolower(static_cast<unsigned char>(a->id[0])));
}

bool CombatSystem::strikes(int32_t a, int32_t b) const {
    if (a == b) return false;
    // Angreifer nach side(): im Übungskampf ist der Großvater 0x04000008 (Gegner).
    if (side(a) != Side::Foe) return side(b) == Side::Foe;
    const char target = list_of(b);
    return target == 'h' || target == 'n';
}

int32_t CombatSystem::enemies_alive() const {
    int32_t n = 0;
    for (const auto& kv : s_->actors_) {
        const Actor& a = kv.second;
        if (!a.dead && !a.gone && list_of(a.handle) == 'f') ++n;
    }
    return n;
}

float CombatSystem::melee_reach(int32_t handle) const {
    const Fighter* f = fighter(handle);
    float arm = kArmReach;
    const CharacterInfo* body = f ? body_info(*f) : nullptr;
    if (body && body->width > 143) arm *= body->width / 143.0f;  // große Figuren reichen weiter
    const ItemInfo* w = weapon_item(handle);
    if (!w) return arm + kUnarmedReach;
    return arm + (w->reach > 0 ? float(w->reach) : kDefaultWeaponReach);
}

namespace {
float body_radius(const Fighter* f) {
    if (f && f->info && f->info->width > 0) return std::max(30.0f, std::max(f->info->width, f->info->depth) * 0.5f);
    return 50.0f;
}
}  // namespace

int32_t CombatSystem::nearest_hostile(int32_t from, float max_dist, float cone_deg, bool active_only) const {
    const Actor* a = actor(from);
    if (!a) return 0;
    int32_t best = 0;
    float best_d = max_dist;
    for (const auto& kv : fighters_) {
        const Actor* t = actor(kv.first);
        if (!t || t->dead || t->gone || !hostile(from, kv.first) || s_->hidden(kv.first) || lying(kv.first)) continue;
        if (magic_items::unseen(*s_, kv.first)) continue;
        if (active_only && !kv.second.ai && !kv.second.forced && !kv.second.alarmed) continue;
        const float d = dist_xz(a->position, t->position) - body_radius(&kv.second);
        if (d > best_d) continue;
        if (cone_deg > 0) {
            const float rel = wrap180(yaw_to(a->position, t->position, a->yaw) - a->yaw);
            if (std::fabs(rel) > cone_deg) continue;
        }
        best_d = d;
        best = kv.first;
    }
    return best;
}

bool CombatSystem::in_reach(const Fighter& f, const Actor& a, const Actor& t, float reach, float arc_min,
                            float arc_max) const {
    (void)f;
    if (!height_overlap(a, t)) return false;
    const float r = body_radius(fighter(t.handle));
    const float d = dist_xz(a.position, t.position);
    if (d - r > reach) return false;
    if (d < r + 20) return true;  // Körper an Körper: jeder Hieb trifft
    const float rel = wrap180(yaw_to(a.position, t.position, a.yaw) - a.yaw);
    return in_arc(rel, arc_min, arc_max);
}

void CombatSystem::face(Actor& a, const Vec3& p) {
    a.yaw = yaw_to(a.position, p, a.yaw);
}

// Das Original (0x493720) verlangt, dass die Hüfte des Angreifers oder ein Punkt des Waffenschwungs in der Höhe des
// Ziels liegt (Ziel plus minus halbe Körperhöhe). Den Schwung nähert hier die Körperhöhe des Angreifers an.
bool CombatSystem::height_overlap(const Actor& a, const Actor& t) const {
    auto height = [this](int32_t h) {
        const Fighter* f = fighter(h);
        return f && f->info && f->info->stats.body_height > 0 ? float(f->info->stats.body_height) : kDefaultHeight;
    };
    return t.position.y <= a.position.y + height(a.handle) && a.position.y <= t.position.y + height(t.handle);
}

float CombatSystem::gap(const Actor& a, const Actor& t) {
    const Vec3 d = t.position - a.position;
    return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}

// ---------------------------------------------------------------------------------------------------------
// Animationen

// The shape somebody else lent him (Actor::look) brings its own attacks and movements, the stats stay his.
const CharacterInfo* CombatSystem::body_info(const Fighter& f) const {
    const Actor* a = actor(f.handle);
    return a && a->look && a->look->info ? a->look->info : f.info;
}

const AnimEntry* CombatSystem::attack_entry(const Fighter& f, int slot) const {
    const CharacterInfo* body = body_info(f);
    if (!body || slot < 0) return nullptr;
    const std::vector<AnimEntry>& list = body->anims.attack;
    // Eigene Angriffe der Figur (Überschreibung, Gruppe -1, Code (1 << 16) | Platz bei Gegnern): genauer Platz,
    // sonst der erste eigene Angriff (Tiere und Ungeheuer kennen nur ihre eigenen, docs/module-spieldaten.md).
    const AnimEntry* first_own = nullptr;
    for (const AnimEntry& e : list) {
        if (e.group != -1 || e.file.empty()) continue;
        if (!first_own) first_own = &e;
        if (e.slot == slot) return &e;
    }
    if (first_own && slot < 20) return first_own;
    // Allgemeine Tabelle: Gruppe nach Waffe (offen, welche Gruppe das Original wählt; eigene Wahl: 0 Fäuste,
    // 3 zweihändige Handwaffen mit Wort 5 = 2, sonst 2 Schwert).
    int group = 0;
    if (f.weapon >= 0 && db_) {
        const ItemInfo* w = db_->item(f.weapon);
        group = w && w->hands == 2 ? 3 : 2;
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (const AnimEntry& e : list)
            if (e.group == group && e.slot == slot && !e.file.empty()) return &e;
        group = 0;  // ohne Satz in der Waffengruppe: Fäuste
    }
    return nullptr;
}

const AnimEntry* CombatSystem::move_entry(const Fighter& f, int slot) const {
    const CharacterInfo* body = body_info(f);
    if (!body || slot < 0 || slot >= int(body->anims.move.size())) return nullptr;
    const AnimEntry& e = body->anims.move[size_t(slot)];
    if (e.file.empty()) return nullptr;
    // Tiere und Ungeheuer (eigene Angriffe in der Überschreibung) bekommen keine allgemeinen Menschenanimationen
    // für Treffer, Tod, Ausweichen und Schild: am Bild verbiegen sie das Skelett (docs/module-spieldaten.md), und das
    // Original nutzt diese Plätze für solche Figuren vermutet nie.
    if (e.source.compare(0, 8, "gen_anim") == 0) {
        for (const AnimEntry& at : body->anims.attack)
            if (at.group == -1) return nullptr;
    }
    return &e;
}

void CombatSystem::play_combat_anim(Fighter& f, Actor& a, const std::string& path, uint32_t frames, Phase phase,
                                    bool hold) {
    a.path.clear();
    a.path_index = 0;
    a.pending_exit = -1;
    s_->set_anim(a, path, frames, true);
    a.hold = hold;
    a.state = ActorState::Action;
    f.phase = phase;
    f.phase_start = s_->tick_;
    f.phase_frames = int(std::max<uint32_t>(1, frames));
}

// ---------------------------------------------------------------------------------------------------------
// Handlungen

int32_t CombatSystem::code_for_action(const Fighter& f, const Actor& a, int action, int32_t target, bool has_point,
                                      const Vec3& point) const {
    (void)f;
    switch (Command::Action(action)) {
        case Command::Action::Slash:
            return attack_code::kQuick;
        case Command::Action::Lunge:
            return attack_code::kLunge;
        case Command::Action::SwipeLeft:
            return attack_code::kSwipeLeft;
        case Command::Action::SwipeRight:
            return attack_code::kSwipeRight;
        case Command::Action::Backslash: {
            // Drehung zur Seite des Ziels: a gegen den Uhrzeigersinn (links), c im Uhrzeigersinn (vermutet nach den
            // Namen wie Stan90a/Stan90c, docs/module-spieldaten.md).
            Vec3 p;
            bool has = false;
            if (const Actor* t = target ? actor(target) : nullptr)
                p = t->position, has = true;
            else if (has_point)
                p = point, has = true;
            const float rel = has ? wrap180(yaw_to(a.position, p, a.yaw) - a.yaw) : -1.0f;
            return rel > 0 ? attack_code::kTurnA : attack_code::kTurnC;
        }
        case Command::Action::Special:  // braucht einen ausgerüsteten, aufgeladenen Spezialangriff
                                        // (Gegenstände-Baustein)
            return s_->sinks_.items ? s_->sinks_.items->special_code(*s_, a) : 0;
        default:
            return 0;
    }
}

bool CombatSystem::start_attack(Fighter& f, Actor& a, int32_t code, int32_t target, bool has_point, const Vec3& point) {
    if (a.dead || !a.set || s_->held(a)) return false;
    const int slot = slot_for_code(code);
    const AnimEntry* e = attack_entry(f, slot);
    if (!e) {
        log_line("Kampf: %s hat keinen Angriff für Code %d (Platz %d)", a.id.c_str(), code, slot);
        return false;
    }
    const AnimInfo* info = s_->chars_.anim_file(e->file);
    if (!info) return false;
    if (const Actor* t = target ? actor(target) : nullptr)
        face(a, t->position);
    else if (has_point)
        face(a, point);
    play_combat_anim(f, a, info->path, info->frames, Phase::Attack, false);
    f.code = code;
    f.kind = kind_for_code(code);
    if (f.kind == rules::AttackKind::Special && a.hero && s_->sinks_.items) s_->sinks_.items->special_fired(*s_, a);
    // Trefferzeitpunkt: erstes Bild des Fensters aus Wort 5 und 6 des Angriffssatzes (vermutet Trefferfenster, alle
    // liegen in der Animation, docs/module-spieldaten.md; Test combat_hit_frame prüft, dass die Hand dort weit
    // vorn ist). Ohne Fenster: 45 % der Animation (eigene Wahl).
    int hit = e->attack.hit_from;
    if (hit <= 0 || hit >= int(info->frames)) hit = int(info->frames) * 45 / 100;
    f.hit_frame = std::max(1, hit);
    f.hit_done = false;
    f.contact_frame = e->attack.raw[3];
    f.rolled.clear();
    float mult = 1;
    geometry_for_code(code, f.arc_min, f.arc_max, mult);
    f.reach = melee_reach(a.handle) * mult;
    f.victim = target;
    // character_combat_p+44: Code des letzten Angriffs (belegt über davhouse act2, siehe combat.h).
    s_->vars_.set_object_field(a.handle, 4, 44, code);
    sound_swing(f, a);
    event(CombatEvent::Swing, a.handle, target, code, 0);
    return true;
}

bool CombatSystem::start_ranged(Fighter& f, Actor& a, int32_t target) {
    if (a.dead || !a.set || s_->held(a)) return false;
    if (weapon_charge(a) == ItemSink::WeaponCharge::Ready) return start_charged(f, a, target);
    if (f.ranged < 0) return false;
    // Ein Schuss kostet Munition der Gruppe (Karte 3294); leer: der Held wechselt die Fernwaffe, der Schuss fällt aus.
    if (a.hero && s_->sinks_.items && !s_->sinks_.items->consume_shot(*s_, a, f.ranged)) {
        log_line("Kampf: %s hat keine Munition für Gegenstand %d", a.id.c_str(), f.ranged);
        return false;
    }
    if (!target) target = nearest_hostile(a.handle, kRangedReach, kAutoTargetCone);
    const AnimEntry* e = move_entry(f, 47);  // BowShoot
    if (!e) e = move_entry(f, 127);          // throw
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (!info) return false;
    if (const Actor* t = target ? actor(target) : nullptr) face(a, t->position);
    f.has_aim = false;
    play_combat_anim(f, a, info->path, info->frames, Phase::Ranged, false);
    f.code = 0;
    f.hit_frame = std::max(1, int(info->frames) * 6 / 10);  // eigene Wahl: Schuss bei 60 % der Animation
    f.hit_done = false;
    f.victim = target;
    play("bow", a);
    event(CombatEvent::Swing, a.handle, target, 0, 0);
    return true;
}

void CombatSystem::set_auto_shots(int32_t hero, int shots) {
    if (Fighter* f = get(hero)) f->shot_limit = f->auto_shots = shots;
}

bool CombatSystem::can_dodge(int32_t handle) const {
    const Fighter* f = fighter(handle);
    const AnimEntry* e = f ? move_entry(*f, 13) : nullptr;
    return e && s_->chars_.anim_file(e->file);
}

void CombatSystem::start_dodge(Fighter& f, Actor& a, int slot) {
    if (a.dead || !a.set || s_->held(a)) return;
    if (f.phase != Phase::Idle && f.phase != Phase::Shield) return;
    const AnimEntry* e = move_entry(f, slot);
    if (!e) e = move_entry(f, 13);
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (!info) return;
    play_combat_anim(f, a, info->path, info->frames, Phase::Dodge, false);
    f.evading = false;
    play("whoosh2", a);
}

void CombatSystem::raise_shield(Fighter& f, Actor& a, int ticks) {
    if (a.dead || !a.set || s_->held(a)) return;
    if (f.phase == Phase::Shield) {
        f.shield_until = std::max(f.shield_until, s_->tick_ + ticks);
        return;
    }
    if (f.phase != Phase::Idle) return;
    const AnimEntry* e = move_entry(f, 106);  // shldup; danach steht die Figur mit erhobenem Schild (hold)
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (!info) return;
    play_combat_anim(f, a, info->path, info->frames, Phase::Shield, true);
    f.shield_until = s_->tick_ + ticks;
}

void CombatSystem::attack(int32_t attacker, int32_t target, int action) {
    if (action == 0) {
        // char_attack (199): angreifen, bis fn_214 es beendet. Auch ohne eigene KI (fn_1(x, -1)) und gegen
        // nicht feindliche Ziele (davhouse: Großvater gegen David im Übungskampf).
        Fighter* f = get(attacker);
        Actor* a = actor(attacker);
        if (!f || !a) return;
        f->forced = actor(target) ? target : 0;
        f->alarmed = true;
        a->engaged = f->forced;
        return;
    }
    attack_at(attacker, target, action, Vec3());
}

void CombatSystem::attack_at(int32_t attacker, int32_t target, int action, const Vec3& point) {
    Fighter* f = get(attacker);
    Actor* a = actor(attacker);
    if (!f || !a || a->dead) return;
    if (a->hero) f->auto_shots = f->shot_limit;  // an order starts the count again (exe 0x499600)
    const bool has_point = !(point.x == 0 && point.y == 0 && point.z == 0);
    switch (Command::Action(action)) {
        case Command::Action::Dodge:
            start_dodge(*f, *a, 13);
            return;
        case Command::Action::Shield:
            if (f->shield >= 0) raise_shield(*f, *a, kShieldHoldTicks);
            return;
        case Command::Action::Ranged:
            // An empty magic weapon still strikes (0x499600 falls back to the blow).
            if (!can_shoot(attacker) && weapon_charge(*a) == ItemSink::WeaponCharge::Empty) {
                attack_at(attacker, target, int(Command::Action::Slash), point);
                return;
            }
            // Schuss auf einen Punkt (Klickfläche): das Geschoss zielt dorthin.
            if (start_ranged(*f, *a, target) && has_point) {
                f->has_aim = true;
                f->aim = point;
                face(*a, point);
            }
            return;
        case Command::Action::Cast:
        case Command::Action::None:
            return;  // Zauber: Magie-Baustein
        default:
            break;
    }
    if (f->phase != Phase::Idle && f->phase != Phase::Shield) return;  // noch im Angriff oder getroffen
    if (target && (!actor(target) || actor(target)->dead || target == attacker)) target = 0;
    if (!target) target = nearest_hostile(attacker, melee_reach(attacker) * 1.6f, kAutoTargetCone);
    const Actor* t = target ? actor(target) : nullptr;
    if (t && hostile(attacker, target)) {
        if (gap(*a, *t) - body_radius(fighter(target)) > melee_reach(attacker) ||
            !height_overlap(*a, *t)) {  // wie update_player
            // Klick auf einen Gegner außer Reichweite: hinlaufen, dann zuschlagen (Handbuch S. 7: "the selected
            // heroes will move to attack").
            f->pending_action = action;
            f->pending_target = target;
            f->pending_until = s_->tick_ + kApproachTicks;
            approach(*f, *a, *t, melee_reach(attacker) * 0.8f);
            return;
        }
    }
    const int32_t code = code_for_action(*f, *a, action, target, has_point, point);
    if (!code) return;
    start_attack(*f, *a, code, t ? target : 0, has_point || t, t ? t->position : point);
}

// ---------------------------------------------------------------------------------------------------------
// Treffer

rules::MeleeHit CombatSystem::melee_hit(const Fighter& f, const Actor& a, const Actor& victim) const {
    rules::MeleeHit m;
    m.code = f.code;
    m.base_strength = f.info && f.info->has_stats ? f.info->stats.strength : stat(a, 8);
    // Ohne Feld gilt die Vorgabe der Exe, -1 (0x488800).
    if (const int32_t c = stat(a, 216)) m.pref_class = c;
    if (const int32_t i = stat(a, 220)) m.pref_item = i;
    m.victim_weak = uint32_t(stat(victim, 116));
    m.foe = side(a.handle) == Side::Foe;
    return m;
}

// Stats of a level from the base stats, life and magic full (exe 0x48bea0).
void CombatSystem::set_level(int32_t handle, int level) {
    const Fighter* f = fighter(handle);
    Actor* a = actor(handle);
    if (!f || !a) return;
    const CharStats base = f->info && f->info->has_stats ? f->info->stats : stats(*a);
    float growth = 0.0f;
    if (a->hero || a->prefix('h'))
        growth = 0.42f;
    else if (a->prefix('f') || a->prefix('n'))
        growth = 0.352f;
    const CharStats s = rules::stats_at_level(base, level, growth);
    set_stat(*a, 4, s.level);
    set_stat(*a, 8, s.strength);
    set_stat(*a, 12, s.dexterity);
    set_stat(*a, 16, s.ranged);
    set_stat(*a, 20, s.wisdom);
    set_stat(*a, 24, s.constitution);
    set_stat(*a, 32, s.magic);
    set_stat(*a, 44, s.armour);
    a->hp_max = std::max(1, s.hp);
    if (!a->dead) set_hp(*a, a->hp_max);
    a->mp = a->mp_max = s.magic;
}

int CombatSystem::swing_damage(int32_t handle, const ItemInfo& w) const {
    const Fighter* f = fighter(handle);
    const Actor* a = actor(handle);
    if (!f || !a) return 0;
    rules::MeleeHit m = melee_hit(*f, *a, *a);
    m.code = attack_code::kQuick;
    m.victim_weak = 0;
    return rules::melee_damage(stats(*a), &w, m, {0.5, 0.99});
}

void CombatSystem::resolve_hit(Fighter& f, Actor& a) {
    f.hit_done = true;
    if (f.phase == Phase::Ranged) {
        release_shot(f, a);  // ob und wen es trifft, entscheidet der Flug (combat_shots.cpp)
        return;
    }
    // Nahkampf: alle Gegner im Bereich, nach Kennung geordnet (deterministisch).
    std::vector<int32_t> hit;
    for (auto& kv : fighters_) {
        if (kv.first == a.handle) continue;
        const Actor* t = actor(kv.first);
        if (!t || t->dead || t->gone || !t->set) continue;
        if (!strikes(a.handle, kv.first) && f.forced != kv.first) continue;
        if (in_reach(f, a, *t, f.reach, f.arc_min, f.arc_max)) hit.push_back(kv.first);
    }
    const ItemInfo* w = weapon_item(a.handle);
    for (int32_t h : hit) {
        Fighter* v = get(h);
        Actor* va = actor(h);
        if (!v || !va || in_special(*v)) continue;
        if (parrying(*v)) {
            sound_block(*va);
            event(CombatEvent::Parried, a.handle, h, f.code, 0);
            continue;
        }
        // Wie die Exe (0x4bb3a0): jeder Hieb in Reichweite trifft, ohne Würfel und ohne Rüstung.
        const rules::MeleeHit m = melee_hit(f, a, *va);
        const double r = fixed_rolls_ ? 0.5 : roll(), crit = fixed_rolls_ ? 0.99 : roll();
        apply_hit(*v, *va, a.handle, a.position, rules::melee_damage(stats(a), w, m, {r, crit}), f.code,
                  // Zucken wie die Exe (0x4bc59f): nicht beim schnellen Hieb (28) und nicht bei Codes bis 5.
                  f.code != attack_code::kQuick && f.code > 5, false, w ? w->element : rules::kElementFist, false);
    }
}

void CombatSystem::apply_hit(Fighter& v, Actor& va, int32_t source, const Vec3& from_pos, int damage, int32_t code,
                             bool animate, bool armoured, uint32_t element, bool physical) {
    if (v.phase == Phase::Dodge && v.evading) {
        damage = std::max(1, damage / 2);  // 0x4bbf66
    } else if (v.phase == Phase::Dodge) {
        // Handbuch S. 7: Ausweichen; eigene Regel: kein Schaden während der ganzen Ausweichanimation.
        event(CombatEvent::Dodged, source, va.handle, code, 0);
        return;
    }
    const float from = wrap180(yaw_to(va.position, from_pos, va.yaw) - va.yaw);  // Angreifer aus Sicht des Opfers
    if (demon_guards(va.handle, from)) {
        sound_block(va);
        event(CombatEvent::Blocked, source, va.handle, code, damage);
        return;
    }
    if (v.phase == Phase::Shield && va.shield > 0 && std::fabs(from) <= kShieldArc) {
        shield_blocks(v, va, damage);
        event(CombatEvent::Blocked, source, va.handle, code, damage);
        return;
    }
    book_damage(v, va, source, armoured ? rules::apply_armour(damage, stats(va)) : damage, code, animate, element,
                physical);
}

DamageResult CombatSystem::book_damage(Fighter& v, Actor& va, int32_t source, int amount, int32_t code, bool animate,
                                       uint32_t element, bool physical) {
    DamageResult r;
    // Jeder Treffer zählt für das offene Fenster des Eisdrachen, auch ein wirkungsloser.
    if (va.handle == drake_.handle && va.handle != boss_.handle) drake_.hit = true;
    if (va.dead || va.gone || va.handle == boss_.handle || demon_untouchable(va.handle) || teleporting(v) ||
        frozen(v) || plague_untouchable(va.handle) || lying(va.handle) || firel_untouchable(va.handle))
        return r;
    if (is_golem(va.handle)) {
        r.valid = true;
        return r;
    }
    if (va.handle == apoc_.handle) apoc_.hit = true;  // bricht den laufenden Angriff ab
    if (va.handle == dragade_.handle) dragade_.hit = true;
    r.valid = true;
    // Figuren ohne Werte (unsichtbare Gegner) bekommen 1 Lebenspunkt, damit sie besiegbar sind (eigene Regel aus
    // game/damage.h).
    if (va.hp_max <= 0 && va.hp <= 0) va.hp_max = 1, set_hp(va, 1);
    amount = std::max(0, amount);
    // Element-Masken des Ziels (0x4bb3a0). Heilen und Immunität lassen das Ziel nicht zucken.
    const rules::ElementMasks masks{uint32_t(stat(va, 108)), uint32_t(stat(va, 112)), uint32_t(stat(va, 116)),
                                    uint32_t(stat(va, 168))};
    const bool special = (code >> 16) == 3 && (code & 0xffff) >= 20 && (code & 0xffff) <= 27;
    if (element || physical || special) {
        const bool any = amount > 0;
        amount = rules::element_damage(masks, element, amount, physical, special);
        if (any && amount <= 0) animate = false;
    }
    if (amount < 0) amount = -std::min(-amount, std::max(0, va.hp_max - va.hp));
    int hp = va.hp - amount;
    Fighter* att = source ? get(source) : nullptr;
    Actor* aa = source ? actor(source) : nullptr;
    // Übungskampf: wer mit 0x04000000 getroffen wird, verliert nichts (Exe 0x4bb3a0, Prüfung von Figur + 0x20).
    if (v.type & kTypeSparring) hp = va.hp;
    // Helden und Neutrale sterben nicht am tödlichen Treffer: 1 Lebenspunkt (Exe 0x4bb3a0, Merker 0x20004).
    const bool spare = hp <= 0 && spared(v, va);
    hp = std::max(spare ? 1 : 0, hp);
    r.dealt = va.hp - hp;
    set_hp(va, hp);
    s_->vars_.set_object_field(va.handle, 4, 60, 1);  // character_combat_p+60: getroffen (belegt, combat.h)
    if (att) ++att->hits_dealt;
    ++v.hits_taken;
    event(CombatEvent::Hit, source, va.handle, code, r.dealt);
    log_line("Takt %lld: %s trifft %s (Code %d, %d Schaden, noch %d)", (long long)s_->tick_, aa ? aa->id.c_str() : "?",
             va.id.c_str(), code, r.dealt, hp);
    sound_hit(v, va);
    v.alarmed = true;
    // Eigene Regel: ein angehaltener Feind (freeze_enemy, fn_1) wacht auf, wenn er getroffen wird; ausgenommen der
    // Übungskampf und Figuren mit festem Ziel (char_attack), die das Skript führt. Gilt für Hiebe, Pfeile und Zauber.
    // Endgegner nicht: ihr Auftritt beginnt erst mit fn_2 (combat_boss.cpp).
    const bool rend = va.handle == rend_.handle;
    if (!v.ai && !v.forced && !(v.type & kTypeSparring) && side(va.handle) == Side::Foe && !boss_kind(v) && !rend &&
        va.handle != drake_.handle && va.handle != apoc_.handle && !plague_busy(va.handle) && !shaman_busy(va.handle) &&
        !tarra_busy(va.handle) && va.handle != firel_.handle && va.handle != impboss_.handle && v.enemy_type != 212)
        v.ai = true;
    if (v.ai && !v.forced && !v.target && aa && !magic_items::unseen(*s_, source)) v.target = source;
    if (spare && !s_->foes().empty()) {
        knock_out(v, va);
        return r;
    }
    if (hp <= 0) {
        kill(v, va);
        r.killed = va.dead;
        return r;
    }
    if (va.handle == plague_.handle && code >= 20) return r;  // Merker 0x10000
    if (tarra_steady(va.handle) || firel_steady(va.handle) || dragade_steady(va.handle) || impboss_steady(va.handle))
        return r;
    if (rend) {
        if (!animate || !rend_stunned(va.handle) || code >= 20) return r;
        rend_.flinched = true;  // beendet die Betäubung
    }
    if (!animate || in_special(v)) return r;
    // Trefferanimation nach der Richtung des Angreifers: 21 HitFace (vorn), 65 HitBack, 66 HitL, 67 HitR
    // (gen_anim.sct, Aktion vermutet nach den Namen). Ohne Angreifer von vorn.
    const float from = aa ? wrap180(yaw_to(va.position, aa->position, va.yaw) - va.yaw) : 0.0f;
    int slot = 21;
    if (std::fabs(from) > 135)
        slot = 65;
    else if (from > 45)
        slot = 66;
    else if (from < -45)
        slot = 67;
    const AnimEntry* e = move_entry(v, slot);
    if (!e) e = move_entry(v, 21);
    if (!e) e = move_entry(v, 64);
    if (const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr)
        play_combat_anim(v, va, info->path, info->frames, Phase::Hit, false);
    struck_while_circling(v, source);
    return r;
}

DamageResult CombatSystem::take_damage(int32_t target, const DamageInfo& d) {
    Fighter* v = get(target);
    Actor* va = actor(target);
    if (!s_ || !v || !va) return DamageResult();
    if (d.kind == DamageKind::Magic && magic_items::spell_proof(*s_, target)) {
        DamageResult none;
        none.valid = !va->dead;
        return none;
    }
    // Zauber und Pfeile spielen die Trefferanimation wie ein Hieb; Schaden aus Skripten (Fallen) ebenso.
    return book_damage(*v, *va, d.source, d.amount, 0, true, d.element);
}

int CombatSystem::heal(int32_t target, int amount) {
    Actor* a = actor(target);
    if (!a || a->gone || a->dead || amount <= 0) return 0;
    const int before = a->hp;
    set_hp(*a, std::min(a->hp_max > 0 ? a->hp_max : a->hp + amount, a->hp + amount));
    return a->hp - before;
}

void CombatSystem::kill(Fighter& f, Actor& a) {
    if (a.dead || boss_survives(f, a) || falls_lying(f, a)) return;
    if (a.hero && s_->sinks_.items) s_->sinks_.items->hero_falls(*s_, a);
    a.dead = true;
    // Zustand 27 = tot (0x47e490); gno/screen6 wartet so auf den Dämon.
    s_->vars_.set_object_field(a.handle, GameVars::kObject, GameVars::kObjectState, GameVars::kStateDead);
    release(f, a);
    set_hp(a, 0);
    // Todesanimation: Platz 38 (DieTwist, Großvater diedrop, Bär Dogdead), sonst 85 DieBack, 23 KnockDwn.
    const AnimEntry* e = move_entry(f, 38);
    if (!e) e = move_entry(f, 85);
    if (!e) e = move_entry(f, 23);
    const AnimInfo* info = e && a.set ? s_->chars_.anim_file(e->file) : nullptr;
    if (info)
        play_combat_anim(f, a, info->path, info->frames, Phase::Dying, true);
    else
        f.phase = Phase::Dead, f.dead_at = s_->tick_, f.phase_start = s_->tick_, f.phase_frames = 1;
    sound_death(f, a);
    event(CombatEvent::Death, 0, a.handle, 0, 0);
    if (f.enemy_type == 212) mine_explodes(a);
    log_line("Takt %lld: %s stirbt", (long long)s_->tick_, a.id.c_str());

    if (!a.hero) return;
    event(CombatEvent::HeroDeath, 0, a.handle, 0, 0);
    if (on_hero_died) on_hero_died(a.handle);
    hero_fell(a);
}

// Niemand zielt mehr auf die Figur, und sie selbst tut nichts mehr.
void CombatSystem::release(Fighter& f, Actor& a) {
    a.engaged = 0;
    a.follow = 0;
    a.waypoints.clear();
    f.forced = f.target = 0;
    f.asked = f.guard = false;
    f.turn = 0;
    f.pending_action = 0;
    for (auto& kv : fighters_) {
        if (kv.second.forced == a.handle) kv.second.forced = 0;
        if (kv.second.target == a.handle) kv.second.target = 0;
        if (Actor* o = actor(kv.first))
            if (o->engaged == a.handle) o->engaged = 0;
    }
}

// Der Großvater (Figurnummer 393216) mit Merker 0x20000, wie ihn die Exe sucht (0x48a030).
bool CombatSystem::grandad(const Actor& a) const {
    const Fighter* f = fighter(a.handle);
    return (uint32_t(a.handle_id) & 0xffff0000U) == 0x60000U && f && (f->type & kTypeNeutral) != 0;
}

// Primärer Held tot oder bewusstlos: der nächste stehende wird primär (eigene Wahl). Steht keiner mehr, ist die
// Gruppe besiegt (Exe 0x48a030, 0x4bf190).
void CombatSystem::hero_fell(const Actor& a) {
    int alive = -1;
    for (size_t i = 0; i < s_->party_.size(); ++i) {
        const Actor* h = actor(s_->party_[i].handle);
        if (h && !h->player && !h->dead && !downed(h->handle)) {
            alive = int(i);
            break;
        }
    }
    // Exe 0x47f6a6: liegt ein Held bewusstlos, geht es weiter, solange der Großvater steht. Fällt er selbst, ist das
    // Spiel verloren, auch wenn David noch steht.
    bool stands = false;
    for (const auto& kv : fighters_) {
        const Actor* g = actor(kv.first);
        stands = stands || (g && grandad(*g) && !g->dead && !downed(g->handle));
    }
    if (a.player) return;  // the host plays on, the guest gets up again (coop/host.cpp)
    if (grandad(a) || (alive < 0 && (a.dead || !stands))) {
        if (!party_dead_) {
            party_dead_ = true;
            event(CombatEvent::PartyDead, 0, 0, 0, 0);
            log_line("Takt %lld: die Gruppe ist tot", (long long)s_->tick_);
            if (on_party_dead) on_party_dead();
        }
    } else if (alive >= 0 && a.handle == s_->hero_of(0)) {
        s_->primary_ = alive;
        s_->party_[size_t(alive)].selected = true;
    }
}

void CombatSystem::effect(uint32_t function, const int32_t* args, size_t argc) {
    if (function == 67 && argc >= 1) {  // kill_char
        Fighter* f = get(args[0]);
        Actor* a = actor(args[0]);
        if (f && a)
            kill(*f, *a);
        else if (a && !a->hero)
            a->gone = true;
    }
}

// ---------------------------------------------------------------------------------------------------------
// Takt

void CombatSystem::tick() {
    if (!s_) return;
    const int64_t now = s_->tick_;
    for (auto it = fighters_.begin(); it != fighters_.end();) {
        Actor* a = actor(it->first);
        if (!a) {
            it = fighters_.erase(it);
            continue;
        }
        Fighter& f = it->second;
        ++it;
        int64_t elapsed = now - f.phase_start;
        if (a->dead) {
            if (f.phase == Phase::Dying && elapsed >= f.phase_frames) f.phase = Phase::Dead, f.dead_at = now;
            if (f.phase == Phase::Dead && !a->hero && now >= f.dead_at + kCorpseTicks) a->gone = true;
            continue;
        }
        // Lebenspunkte und Ausrüstung abgleichen (Skripte, Gegenstände, Magie haben seit dem letzten Takt geändert).
        // Magie und ihre Erholung führt MagicSystem (Actor::mp), nicht der Kampf.
        const int32_t hp_before = f.hp_seen;
        sync_actor(f, *a);
        sync_equipment(f, *a);
        if (hp_before > 0 && a->hp <= 0) {
            // Auf 0 gesetzt ohne Treffer (Skript, Gegenstand): derselbe Tod wie nach einem Hieb.
            kill(f, *a);
            continue;
        }

        // Eine Skriptanimation (play_char_anim) oder ein Gehbefehl hat die Kampfanimation ersetzt.
        if (f.phase != Phase::Idle && f.phase != Phase::Shield && !a->one_shot && elapsed < f.phase_frames)
            f.phase = Phase::Idle;
        charged_tick(f, *a);
        if (is_golem(a->handle)) golem_tick(f, *a);
        if (a->dead) continue;
        parry_tick(f, *a);
        circle_tick(f, *a);
        elapsed = now - f.phase_start;  // a parry may have begun
        switch (f.phase) {
            case Phase::Attack:
            case Phase::Ranged:
                if (f.phase == Phase::Attack) parry_round(f, *a);
                if (!f.hit_done && elapsed >= f.hit_frame) resolve_hit(f, *a);
                if (a->dead) break;
                if (elapsed >= f.phase_frames) {
                    if (f.phase == Phase::Attack) end_turn(f);
                    f.phase = Phase::Idle;
                    // Hiebe mit Drehung um 180 Grad (rslc180a/c) enden mit dem Rücken zur alten Richtung (eigene Wahl
                    // nach den Namen; die Darstellung dreht Knoten 0 nicht mit, docs/module-kampf.md).
                    if (f.code == attack_code::kTurnA || f.code == attack_code::kTurnC) a->yaw = wrap180(a->yaw + 180);
                }
                break;
            case Phase::Dodge:
            case Phase::Parry:
            case Phase::Hit:
                if (elapsed >= f.phase_frames) f.phase = Phase::Idle;
                break;
            case Phase::Shield:
                if (now > f.shield_until) {
                    f.phase = Phase::Idle;
                    const AnimEntry* e = move_entry(f, 108);  // shlddown
                    if (const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr) {
                        s_->set_anim(*a, info->path, info->frames, true);
                    } else {
                        a->one_shot = false;
                        a->hold = false;
                    }
                }
                break;
            default:
                break;
        }
        if (frozen(f)) {
            // Vereist: kein Verhalten, kein Folgen.
            a->path.clear();
            a->path_index = 0;
            a->engaged = a->handle;
        } else if (is_primary(a->handle))
            update_player(f, *a);
        else if (s_->enemies_paused() && !f.forced) {
            // Zwischenszene und Dialog: auch die Gefährten kämpfen nicht (Exe 0x45fe60, 0x456e60) und geben die Figur
            // frei, damit Befehlslisten laufen.
            a->engaged = 0;
        } else {
            teleport_tick(f, *a);
            if (f.tele_state < 6 && !f.halted && a->handle != demon_.handle && !rend_busy(a->handle) &&
                !plague_busy(a->handle) && !shaman_busy(a->handle) && !tarra_busy(a->handle) &&
                a->handle != firel_.handle && !lying(a->handle) && (f.forced || f.ai) && now >= f.next_think) {
                think(f, *a);
                f.next_think = now + kThinkTicks;
            }
        }
        // Abstand im Kampf (eigene Regel): eine kämpfende KI-Figur steht nicht in ihrem Ziel, sie weicht bis auf
        // 70 % der Summe beider Körperradien zurück (Figuren haben sonst keine Kollision, docs/module-kampf.md).
        if (a->engaged && !is_primary(a->handle) && s_->room_) {
            if (const Actor* t = actor(a->engaged)) {
                const float min_d = 0.7f * (body_radius(&f) + body_radius(fighter(t->handle)));
                const float dx = a->position.x - t->position.x, dz = a->position.z - t->position.z;
                const float d = std::sqrt(dx * dx + dz * dz);
                if (d > 0.5f && d < min_d) {
                    Vec3 p = a->position + Vec3{dx / d * (min_d - d), 0, dz / d * (min_d - d)};
                    Vec3 g;
                    if (s_->room_->mesh.ground(p, g) && std::fabs(g.y - a->position.y) < 40) a->position = g;
                }
            }
        }
        sync_actor(f, *a);
    }
    shots_tick();
    demon_tick();
    rend_tick();
    ice_dragon_tick();
    drake_tick();
    apoc_tick();
    dragade_tick();
    impboss_tick();
    plague_tick();
    shaman_tick();
    downed_tick();
    tarra_tick();
    firel_tick();
    sweep_tick();
}

// ---------------------------------------------------------------------------------------------------------
// Skriptfunktionen (Nummern und Namen nach silver-sct docs/catalog/functions.md, Bedeutung wie angegeben)

void CombatSystem::set_modules(Fighter& f, Actor& a, uint32_t mask, bool on) {
    if (mask & (1u << 13)) f.list_off = !on;
    if (!(mask & 1u)) return;
    if (!on) {
        f.ai = false;
        f.alarmed = false;
        a.engaged = f.forced;
    } else if (!boss_released(f, a)) {
        f.ai = true;
        f.alarmed = true;
    }
}

bool CombatSystem::script_call(uint32_t function, const int32_t* args, size_t argc, int32_t& result) {
    if (!s_) return false;
    result = 0;
    auto fa = [&](Fighter*& f, Actor*& a) {
        f = argc >= 1 ? get(args[0]) : nullptr;
        a = argc >= 1 ? actor(args[0]) : nullptr;
        return f && a;
    };
    Fighter* f = nullptr;
    Actor* a = nullptr;
    switch (function) {
        case 101:  // get_char_state_value(Figur, Feld): nur der KI-Zustand der Endgegner (combat_boss.cpp)
            return fa(f, a) && argc >= 2 && args[1] == 2 && boss_state(*f, *a, result);
        case 13: {  // char_play_attack_anim(Figur, Angriffscode, Lage, ?): Vorführen (davhouse) oder echter Hieb
            if (!fa(f, a) || argc < 3) return true;
            Vec3 p;
            const bool has = s_->api_->resolve_pos(args[2], p);
            start_attack(*f, *a, args[1], 0, has, p);
            return true;
        }
        case 226:  // fn_226(Figur, Angriffscode, Länge): Hieb in Blickrichtung (0x4a17a0), Opcode 12 der Befehlslisten
            if (fa(f, a) && argc >= 2) start_attack(*f, *a, args[1], 0, false, Vec3());
            return true;
        // 179(Figur, Lage): Blitz an der Lage, dann stirbt sie wie bei 234 (0x49fa90); monarea/gallery2 lässt so
        // Reuben den Schlüssel 61 fallen. Der Effekt fehlt.
        case 179:
        case 234:  // fn_234(Figur): sie stirbt (0x4ca130: Lebenspunkte 0, Todesroutine), rain/temple erlöst so nmuscles
            if (fa(f, a) && !a->dead) {
                set_hp(*a, 0);
                kill(*f, *a);
            }
            return true;
        case 15:  // set_char_type(Figur, Typ)
            if (fa(f, a) && argc >= 2) {
                f->type = args[1];
                if (f->type & kTypeFoe) s_->close_doors();  // Exe 0x49c220
            }
            return true;
        case 19:  // fn_19 (silver-sct func_13): ausweichen (davhouse: der Großvater zeigt es vor dem Hinweis "dodge")
            if (fa(f, a)) start_dodge(*f, *a, 13);
            return true;
        case 47:  // fn_47 (func_2f): Schild heben (davhouse act1 Vorführung, vivinsid an David), 1,5 s
            if (fa(f, a)) raise_shield(*f, *a, 30);
            return true;
        case 55:  // fn_55 (func_37)(Figur, Zustand): 3 Angriff, 6 tot, 24 Schild, 26 Ausweichen (belegt), 13 normal
                  // (vermutet)
            if (fa(f, a) && argc >= 2) {
                const int32_t st = args[1];
                const bool atk = f->phase == Phase::Attack || f->phase == Phase::Ranged;
                if (st == combat_state::kAttack)
                    result = atk ? 1 : 0;
                else if (st == combat_state::kShield)
                    result = f->phase == Phase::Shield ? 1 : 0;
                else if (st == combat_state::kDodge)
                    result = f->phase == Phase::Dodge ? 1 : 0;
                else if (st == combat_state::kParry)
                    result = f->phase == Phase::Parry ? 1 : 0;
                else if (st == combat_state::kDead)
                    result = a->dead || downed(a->handle) ? 1 : 0;
                else if (st == combat_state::kNormal)
                    result = !a->dead && f->phase == Phase::Idle && !teleporting(*f) ? 1 : 0;
            }
            return true;
        case 92:  // fn_92 (func_5c)(Figur): Handlung beendet (keine Einmal-Animation, kein Kampfzug), vermutet
            if (argc >= 1) {
                const Actor* x = actor(args[0]);
                const Fighter* y = fighter(args[0]);
                result = !x || (!x->one_shot && (!y || y->phase == Phase::Idle || y->phase == Phase::Dead)) ? 1 : 0;
            }
            return true;
        case 214:  // fn_214 (func_d6)(Figur): Angriff beenden (davhouse: Ende des Übungskampfs, vor char_walk_to)
            if (fa(f, a)) {
                f->forced = f->target = 0;
                f->pending_action = 0;
                a->engaged = 0;
            }
            return true;
        case 1:  // fn_1(Figur, -1): nach create_enemy, Figur hält still bis fn_2 (davhouse: Großvater, Fuge, Grunts)
            // Das Argument ist eine Maske der Module; 4 ist die KI der Endgegner (spires/window).
            if (fa(f, a) && argc >= 2)
                set_modules(*f, *a, uint32_t(args[1]) | ((args[1] & 4) && boss_kind(*f) ? 1u : 0u), false);
            return true;
        case 2:  // fn_2(Figur): KI an, die Figur greift an (davhouse: die zwei übrigen Grunts nach Fuges Abgang)
            if (fa(f, a)) set_modules(*f, *a, (1u << 13) | 1u, true);
            return true;
        // 70(Figur, Modul) und 71(Figur, Maske) schalten aus, 79(Figur, Modul) und 80(Figur, Maske) an (Exe 0x451260,
        // 0x4512d0, 0x451390, 0x4513d0). rain/tavpass nimmt den Raufbolden so Modul 0, bis ihre Liste es mit 24
        // einschaltet.
        case 70:
        case 71:
        case 79:
        case 80:
            if (fa(f, a) && argc >= 2) {
                const bool single = function == 70 || function == 79;
                if (single && (args[1] < 0 || args[1] > 13)) return true;
                set_modules(*f, *a, single ? 1u << args[1] : uint32_t(args[1]), function >= 79);
            }
            return true;
        case 41:  // fn_41(Figur): Sprung (Exe 0x47eab0, Animation 34), mosslink und boneyrd2 über Befehlslisten
            if (fa(f, a))
                if (const AnimEntry* e = move_entry(*f, 34))
                    if (const AnimInfo* info = s_->chars_.anim_file(e->file))
                        s_->set_anim(*a, info->path, info->frames, true);
            return true;
        // 201 und 218 (Exe 0x451df0, 0x452020): alle Gegner (Liste der Vorsilbe f) anhalten und wieder loslassen; die
        // Exe schaltet dazu ihre Verhaltensmodule ab und merkt sich, welche liefen. havenadd rettet so David vor dem
        // Tod, während der Großvater spricht. Neu angelegte Gegner sind nicht angehalten.
        case 201:
        case 218:
            for (auto& kv : fighters_) {
                Actor* x = actor(kv.first);
                if (!x || !x->prefix('f')) continue;
                kv.second.halted = function == 201;
                if (function != 201) continue;
                x->path.clear();
                x->path_index = 0;
                if (kv.second.phase == Phase::Attack || kv.second.phase == Phase::Ranged) kv.second.phase = Phase::Idle;
            }
            return true;
        // 83(Figur, Art) gibt der Figur ihr Verhalten (0x4515c0, Tabelle 0x6b6e50). Art 2 ist der Feuerdämon
        // (combat_demon.cpp), 301 (0x458990) lässt ihn auftauchen; Art 6 ist fangus, 11 der Eisdrache
        // (combat_boss.cpp). Die anderen Arten (Hunde, Gefährten) bleiben bei der eigenen KI.
        case 83:
            if (!fa(f, a) || argc < 2 || (args[1] != 2 && args[1] != 6 && args[1] != 11)) return false;
            if (args[1] == 2)
                demon_bind(*a);
            else if (args[1] == 6)
                angus_start(*f, *a);
            else
                ice_dragon_start(*f, *a);
            return true;
        case 262:  // set_char_state_param(Figur, Modul, Feld, Wert), 0x4522f0
            if (!fa(f, a) || argc < 4) return false;
            // Modul 3, Feld 1: der eigene Gegnergenerator (0x466eb0), hier nur für den Schamanen.
            if (args[1] == 3 && args[2] == 1 && shaman_kind(*f)) {
                s_->generators().run_enemy(args[3], 0);
                return true;
            }
            return args[1] == 2 && (plague_param(*f, args[2], args[3]) || firel_param(*f, args[2], args[3]) ||
                                    teleport_param(*f, args[2], args[3]));
        case 301:
            if (argc >= 1) demon_appear(args[0]);
            return true;
        case 308:
            level_up_until_ = s_->ticks() + kLevelUpTicks;
            return true;
        case 133:
            sweep_ = kSweepIdle;
            sweep_wait_ = kSweepTicks;
            return true;
        case 72:  // freeze_enemy(Figur): alle Module aus (Exe 0x451350; aftastep: Leutnants warten auf das Skript)
            if (fa(f, a)) set_modules(*f, *a, ~0u, false);
            return true;
        case 81:  // set_char_template(Figur, Gegnertyp): swamp7 weckt so die angehaltenen Sumpfwesen (vermutet: neu
            if (fa(f, a)) f->ai = true, f->alarmed = true;  // aus der Vorlage, KI an)
            return true;
        case 174:  // get_char_item_if_equiped(Figur, Gegenstand): Platzhalter bis zum Gegenstände-Baustein
            if (fa(f, a) && argc >= 2)
                result = f->weapon == args[1] || f->shield == args[1] || f->ranged == args[1] ? 1 : 0;
            return true;
        case 266: {  // set_char_lvl(Figur, Stufe), belegt an der Exe (0x48bea0): Werte aus den Grundwerten, Leben und
                     // Magie voll
            if (fa(f, a) && argc >= 2) set_level(a->handle, args[1]);
            return true;
        }
        default:
            return false;
    }
}

}  // namespace silver::game

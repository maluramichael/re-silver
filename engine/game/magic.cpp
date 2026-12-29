#include "game/magic.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "game/damage.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/magic_items.h"
#include "gamedata/game_database.h"
#include "gamedata/rules.h"
#include "script/game_vars.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;
const char* const kOrbNames[kOrbCount] = {"Feuer", "Eis", "Leben", "Blitz", "Erde", "Säure", "Zeit", "Licht"};

// Aussehen und Töne je Kugel. Bilder am Bild gewählt (docs/module-magie.md, Tabelle "Bilder je Kugel"), Töne nach
// Dateinamen unter sound/ (vermutet; die Dateien gibt es alle, Test magic_assets), Effektskripte der Flächenzauber
// aus fxscrdef.sct (welches Skript einer Liste zu welchem Zauber gehört, ist offen; hier jeweils eines mit Ton
// und, wo es eines gibt, mit Lichtstufen).
struct OrbVisual {
    SpriteLook missile;
    SpriteLook impact;
    SpriteLook hand;  // Leuchten an der Hand beim Zaubern (equipfx)
    const char* cast_sound;
    const char* hit_sound;
    const char* area_sound;
    int area_table;  // FxTable oder -1
    int area_script;
};

SpriteLook look(const char* sheet, int anim, EffectBlend b, float scale, int alpha_map = -1) {
    SpriteLook l;
    l.sheet = sheet;
    l.anim = anim;
    l.blend = b;
    l.scale = scale;
    l.alpha_map = alpha_map;
    return l;
}

SpriteLook frames(const char* sheet, int first, int count, EffectBlend b, float scale) {
    SpriteLook l;
    l.sheet = sheet;
    l.first = first;
    l.count = count;
    l.blend = b;
    l.scale = scale;
    return l;
}

const OrbVisual& visual(int orb) {
    static const OrbVisual v[kOrbCount] = {
        // Feuer: Kugel aus alphaspr (Stufen über alpha_map 0, Rot nach Gelb), Einschlag xplode 0 bis 7.
        {look("alphaspr", 0, EffectBlend::AlphaMap, 6.6f, 0), look("xplode", 0, EffectBlend::Add, 6.0f),
         look("equipfx", 0, EffectBlend::Add, 6.0f), "fireball", "fireexp", "firarea1", int(FxTable::AreaFire), 0},
        // Eis: Splitter direct 40 bis 47, Einschlag Eisbrocken direct 56 bis 70.
        {look("direct", 6, EffectBlend::Mask, 4.8f), look("direct", 8, EffectBlend::Mask, 6.0f),
         look("equipfx", 1, EffectBlend::Add, 6.0f), "iblaunch", "iceplode", "icea1", int(FxTable::AreaIce), 0},
        // Leben: grünes Leuchten twinkle 8 bis 15, Einschlag "HEAL" (Teilchen).
        {frames("twinkle", 8, 8, EffectBlend::Add, 9.0f), frames("twinkle", 80, 8, EffectBlend::Add, 9.0f),
         look("equipfx", 5, EffectBlend::Add, 6.0f), "lifeheal", "lifeheal", "liferes", -1, 0},
        // Blitz: Strahl (Strich), Einschlag xplode 9 bis 12 (Funken), Kugel alpha_map 4 (Blau nach Weiß).
        {look("alphaspr", 0, EffectBlend::AlphaMap, 6.0f, 4), look("xplode", 3, EffectBlend::Add, 7.0f),
         look("equipfx", 4, EffectBlend::Add, 6.0f), "lcast", "lstrike1", "thunstrk", int(FxTable::AreaLightning), 4},
        // Erde: Felsbrocken direct 0 bis 7, Einschlag Brocken direct 119 bis 126.
        {look("direct", 0, EffectBlend::Mask, 5.4f), frames("direct", 119, 8, EffectBlend::Mask, 6.0f),
         look("equipfx", 2, EffectBlend::Add, 6.0f), "earth1", "earthh1", "eartha1", int(FxTable::AreaEarth), 0},
        // Säure: grüne Splitter direct 87 bis 94, Einschlag equipfx 60 bis 63.
        {look("direct", 11, EffectBlend::Mask, 5.4f), frames("equipfx", 60, 4, EffectBlend::Add, 9.0f),
         look("equipfx", 8, EffectBlend::Add, 6.0f), "acidl1", "acidhit1", "acida2", int(FxTable::AreaAcid), 0},
        // Zeit: blaue Kugel direct 111 bis 118, Einschlag twinkle 16 bis 23.
        {frames("direct", 111, 8, EffectBlend::Add, 7.5f), frames("twinkle", 16, 8, EffectBlend::Add, 9.0f),
         look("equipfx", 3, EffectBlend::Add, 6.0f), "time1", "slow", "time2a", -1, 0},
        // Licht: Lichtball direct 48 bis 55, Einschlag xplode 13/14 (Lichtblitz).
        {look("direct", 7, EffectBlend::Add, 9.0f), frames("xplode", 13, 2, EffectBlend::Add, 9.0f),
         look("equipfx", 6, EffectBlend::Add, 6.0f), "lightbeam", "lighthit", "lightpt1", int(FxTable::AreaLight), 0},
    };
    return v[std::max(0, std::min(kOrbCount - 1, orb))];
}

const GameDatabase& database(const GameData& data) {
    static std::map<std::string, std::unique_ptr<GameDatabase>> cache;
    std::unique_ptr<GameDatabase>& p = cache[data.root()];
    if (!p) p.reset(new GameDatabase(load_game_database(data)));
    return *p;
}

float dist(const Vec3& a, const Vec3& b) {
    const Vec3 d = a - b;
    return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}
float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

uint32_t global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

void fnv(uint64_t& h, int64_t v) {
    for (int i = 0; i < 8; ++i) {
        h ^= uint8_t(v >> (8 * i));
        h *= 1099511628211ull;
    }
}

// Logiktakte je Bild bei Effekten mit festen Bildfolgen (ohne Animationsprogramm): 60/20 = 3 Animationstakte je
// Logiktakt, Verzögerung 4 wie bei den meisten Programmen, also rund ein Bild je Logiktakt (eigene Wahl).
constexpr int kExplicitFrameTicks = 1;
// Animationstakte (60/s, ui::SpriteAnimPlayer) je Logiktakt (20/s).
constexpr int64_t kAnimTicksPerLogicTick = 3;

}  // namespace

const char* orb_name(int orb) {
    return orb >= 0 && orb < kOrbCount ? kOrbNames[orb] : "?";
}

MagicSystem::MagicSystem(GameSession& s) : s_(s) {}
MagicSystem::~MagicSystem() = default;

const GameDatabase& MagicSystem::db() const {
    return database(s_.data());
}

const SpellInfo* MagicSystem::spell(int orb) const {
    return db().spell(orb);
}

const CharStats* MagicSystem::stats(const Actor& a) const {
    if (!a.set || a.set->folder.empty()) return nullptr;
    const CharacterInfo* c = db().character(a.set->folder);
    return c && c->has_stats ? &c->stats : nullptr;
}

// Werte aus den Objektfeldern (character_stats_p) wie im Kampf, damit Stufenaufstiege (266) wirken.
CharStats MagicSystem::damage_stats(const Actor& a) const {
    auto field = [&](uint32_t o) { return s_.vars_.object_field(a.handle, GameVars::kCharacterStats, o); };
    CharStats s;
    s.level = field(4), s.strength = field(8), s.wisdom = field(20);
    return s;
}

int64_t MagicSystem::now() const {
    return s_.ticks();
}

double MagicSystem::roll() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 7;
    rng_ ^= rng_ << 17;
    return double(rng_ >> 11) / double(1ull << 53);
}

HeroMagic& MagicSystem::magic_of(int32_t handle) {
    return heroes_[handle];
}

const HeroMagic* MagicSystem::hero(int32_t handle) const {
    auto it = heroes_.find(handle);
    return it == heroes_.end() ? nullptr : &it->second;
}

int MagicSystem::equipped(int32_t handle) const {
    const HeroMagic* h = hero(handle);
    return h ? h->orb : -1;
}

int MagicSystem::level(int32_t handle) const {
    const HeroMagic* h = hero(handle);
    return h && h->orb >= 0 ? h->level[h->orb] : 0;
}

void MagicSystem::reset() {
    owned_.clear();
    uses_.clear();
    heroes_.clear();
    effects_.clear();
    projectiles_.clear();
    pending_.clear();
    dying_.clear();
    slowed_.clear();
    enemy_ready_.clear();
    events_.clear();
    rng_ = 0x2545f4914f6cdd1dull ^ (uint64_t(s_.seed_salt()) * 0x9e3779b97f4a7c15ull);
    next_ = 1;
    // Die Raumskripte übergeben die Spielvariablen *_fx_scripts an apply_effect_on_char (246). Das Original setzt
    // sie in fxscrdef.sct auf Datenadressen; hier stehen dafür Kennungen, die fx_table_of zurückübersetzt.
    for (size_t t = 0; t < size_t(FxTable::Count); ++t) {
        const uint32_t b = global_index(fx_table_gamevar(FxTable(t)));
        if (b < GameVars::kGlobalCount) s_.vars_.set_global(b, kFxTableBase + int32_t(t));
    }
}

bool MagicSystem::fx_table_of(int32_t v, FxTable& out) {
    if (v < kFxTableBase || v >= kFxTableBase + int32_t(FxTable::Count)) return false;
    out = FxTable(v - kFxTableBase);
    return true;
}

void MagicSystem::leave_room() {
    effects_.clear();
    projectiles_.clear();
    pending_.clear();
    dying_.clear();
    enemy_ready_.clear();
    for (auto& kv : slowed_)
        if (Actor* a = s_.find(kv.first)) a->time_scale = 1.0f;
    slowed_.clear();
}

void MagicSystem::give_orb(int orb, int uses) {
    if (orb < 0 || orb >= kOrbCount) return;
    owned_.insert(orb);
    uses_[orb] = std::max(uses_[orb], uses);
}

int MagicSystem::orb_uses(int orb) const {
    auto it = uses_.find(orb);
    return it == uses_.end() ? 0 : it->second;
}

int MagicSystem::orb_max_level(int orb) const {
    return rules::orb_level(orb_uses(orb));
}

bool MagicSystem::equip(int32_t hero, int orb) {
    if (orb >= 0 && !has_orb(orb)) return false;
    // Nur ein Held trägt eine Kugel (Handbuch S. 11: "Only one hero at a time can use an orb").
    if (orb >= 0)
        for (auto& kv : heroes_)
            if (kv.first != hero && kv.second.orb == orb) kv.second.orb = -1;
    HeroMagic& h = magic_of(hero);
    if (h.orb >= 0 && h.orb != orb) h.last_orb = h.orb;
    h.orb = orb;
    if (orb >= 0) h.level[orb] = std::min(h.level[orb], orb_max_level(orb));
    return true;
}

int MagicSystem::cost(int orb, int level, bool area) const {
    const SpellInfo* sp = spell(orb);
    return sp ? rules::spell_cost(*sp, level, area) : 0;
}

// Halbmesser des Flächenzaubers: Wort 6 des ersten Flächeneintrags der Kugel in damage.sct (Einträge ab 16,
// SpellInfo::damage_entries), wenn er zwischen 100 und 1.500 liegt. Die Wörter 5 und 6 sehen nach Radien aus
// (docs/module-spieldaten.md, offen); Leben, Zeit und Licht haben keinen solchen Eintrag, dort kAreaRadiusDefault.
float MagicSystem::area_radius(int orb, int level) const {
    const SpellInfo* sp = spell(orb);
    if (sp) {
        int k = 0;
        for (int e : sp->damage_entries) {
            if (e < 16 || size_t(e) >= db().damage_table.size()) continue;
            if (k++ != std::min(level, 2)) continue;
            const std::vector<int32_t>& w = db().damage_table[size_t(e)];
            if (w.size() > 6 && w[6] >= 100 && w[6] <= 1500) return float(w[6]);
        }
    }
    return kAreaRadiusDefault;
}

Vec3 MagicSystem::actor_point(int32_t handle, float height, bool& ok) const {
    const Actor* a = s_.actor(handle);
    ok = a && !a->gone;
    return a ? a->position + Vec3{0, height, 0} : Vec3();
}

void MagicSystem::apply(const Command& c) {
    const Actor* p = s_.actor(s_.hero_of(c.player));
    if (c.kind == Command::Kind::SelectOrb) {
        int32_t who = p ? p->handle : 0;
        if (!c.player && c.hero >= 0 && size_t(c.hero) < s_.party().size()) who = s_.party()[size_t(c.hero)].handle;
        if (!who) return;
        HeroMagic& h = magic_of(who);
        if (c.orb >= 0 && !equip(who, c.orb)) {
            log_line("Takt %lld: Kugel %s nicht im Besitz", (long long)now(), orb_name(c.orb));
            return;
        }
        if (c.orb == -2 && h.last_orb >= 0) equip(who, h.last_orb);  // "Select Last Magic"
        if (c.level >= 0 && h.orb >= 0) h.level[h.orb] = std::min(c.level, orb_max_level(h.orb));
        log_line("Takt %lld: Kugel %s Stufe %d", (long long)now(), h.orb >= 0 ? orb_name(h.orb) : "keine",
                 h.orb >= 0 ? h.level[h.orb] + 1 : 0);
    } else if (c.kind == Command::Kind::CastSpell && p) {
        cast(p->handle, c.area, c.target_actor, c.target);
    }
}

void MagicSystem::play_cast_anim(Actor& a, bool area) {
    if (!a.set || a.set->folder.empty()) return;
    // Platz 96 "fcast" (Fernzauber), 131 "areablst" (Flächenzauber) der Bewegungstabelle (gen_anim.sct, vermutet
    // nach den Namen, docs/module-spieldaten.md), überschreibbar je Figur.
    const int event = area ? 131 : 96;
    std::string name;
    auto o = a.set->overrides.find(event);
    if (o != a.set->overrides.end())
        name = o->second;
    else {
        const std::map<int, std::string>& gen = s_.chars_.general_table();
        auto g = gen.find(event);
        if (g != gen.end()) name = g->second;
    }
    if (name.empty()) return;
    const AnimInfo* info = s_.chars_.anim(a.set->folder, name);
    if (!info) return;
    a.path.clear();
    a.path_index = 0;
    s_.set_anim(a, info->path, info->frames, true);
    a.state = ActorState::Action;
}

bool MagicSystem::cast(int32_t caster, bool area, int32_t target, const Vec3& point) {
    Actor* a = s_.find(caster);
    if (!a || a->gone || defeated(caster)) return false;
    int orb = -1, lvl = 0;
    if (a->enemy) {
        orb = enemy_orb(*a);
        lvl = 0;
    } else {
        HeroMagic& h = magic_of(caster);
        orb = h.orb;
        if (orb >= 0) lvl = std::min(h.level[orb], orb_max_level(orb));
    }
    if (orb < 0) return false;
    HeroMagic& h = magic_of(caster);
    if (now() < h.ready_tick) return false;
    if (!area && !target && std::fabs(point.x) + std::fabs(point.y) + std::fabs(point.z) < 0.001f) {
        if (orb == 2)
            target = caster;  // Leben ohne Ziel: auf sich selbst
        else
            return false;
    }
    if (target && !s_.actor(target)) return false;
    const int c = cost(orb, lvl, area);
    if (a->mp_max > 0 && a->mp < c) {
        MagicEvent e;
        e.kind = MagicEvent::Kind::Fizzle;
        e.tick = now(), e.actor = caster, e.orb = orb, e.level = lvl, e.amount = c, e.area = area;
        events_.push_back(e);
        log_line("Takt %lld: %s: zu wenig Magie für %s (%d von %d)", (long long)now(), a->id.c_str(), orb_name(orb),
                 int(a->mp), c);
        return false;
    }
    if (a->mp_max > 0) a->mp -= c;
    if (!a->enemy) ++uses_[orb];
    h.ready_tick = now() + kCastCooldownTicks;
    start_cast(*a, target, orb, lvl, area, point);

    MagicEvent e;
    e.kind = MagicEvent::Kind::Cast;
    e.tick = now(), e.actor = caster, e.other = target, e.orb = orb, e.level = lvl, e.amount = c, e.area = area;
    events_.push_back(e);
    log_line("Takt %lld: %s zaubert %s Stufe %d %s (Kosten %d, Magie jetzt %d)%s", (long long)now(), a->id.c_str(),
             orb_name(orb), lvl + 1, area ? "Fläche" : "fern", c, int(a->mp), target ? " auf Ziel" : "");
    return true;
}

void MagicSystem::start_cast(Actor& a, int32_t target, int orb, int level, bool area, const Vec3& point) {
    Pending p;
    p.caster = a.handle, p.target = target, p.orb = orb, p.level = level, p.area = area, p.point = point;
    p.fire = now() + kCastDelayTicks;
    pending_.push_back(p);
    // Salve (extra.sct je Stufe: Abstand, Anzahl, Merker; Exe 0x47ba60, 0x480a90): Eis und Säure Stufe 2 schicken 15
    // Geschosse im Abstand von 2 Takten, jedes mit dem kleinen Grundschaden ihres Satzes. Der Fächer aus drei
    // Geschossen (Säure Stufe 3) ist nicht gebaut.
    const SpellInfo* sp = area ? nullptr : spell(orb);
    if (sp && (sp->level_params[level][2] & 2))
        for (int i = 1; i < sp->level_params[level][1]; ++i) {
            Pending more = p;
            more.fire += i * sp->level_params[level][0];
            pending_.push_back(more);
        }

    if (target && target != a.handle)
        if (const Actor* t = s_.actor(target)) {
            const float dx = t->position.x - a.position.x, dz = t->position.z - a.position.z;
            if (std::fabs(dx) + std::fabs(dz) > 1) a.yaw = std::atan2(dx, dz) * 180.0f / kPi;
        }
    play_cast_anim(a, area);
    const OrbVisual& v = visual(orb);
    const int32_t gh = add_sprite(v.hand, a.position, a.handle, true, "Hand " + std::string(orb_name(orb)));
    for (Effect& e : effects_)
        if (e.handle == gh) e.offset = {0, kCastHeight, 0}, e.end = p.fire;
    play_sound(area ? v.area_sound : v.cast_sound, a.position);
}

bool MagicSystem::cast_scripted(int32_t caster, int32_t target, int orb, int level, bool area) {
    Actor* a = s_.find(caster);
    if (!a || a->gone || defeated(caster) || (!area && !s_.actor(target))) return false;
    if (orb < 0 || orb >= kOrbCount) orb = enemy_orb(*a), level = 0;
    if (orb < 0) return false;
    start_cast(*a, target, orb, std::max(0, std::min(2, level)), area, a->position);
    log_line("Takt %lld: %s zaubert %s Stufe %d auf Ziel (Skript)", (long long)now(), a->id.c_str(), orb_name(orb),
             level + 1);
    return true;
}

void MagicSystem::release(const Pending& p) {
    bool ok = false;
    const Vec3 hand = actor_point(p.caster, kCastHeight, ok);
    if (!ok) return;
    const Actor* a = s_.actor(p.caster);
    if (p.area) {
        area_effect(p.caster, p.orb, p.level, a->position);
        return;
    }
    Projectile pr;
    pr.handle = next_handle();
    pr.caster = p.caster;
    pr.target = p.target;
    pr.orb = p.orb, pr.level = p.level;
    pr.pos = hand;
    pr.dest = p.point;
    pr.start = now();
    pr.look = visual(p.orb).missile;
    pr.beam = p.orb == 3;
    if (p.target == p.caster) pr.pos = pr.dest = a->position + Vec3{0, kChestHeight, 0};
    // Geschossmodelle aus extra.sct (Wort 11 der Kugel, docs/module-spieldaten.md): eines je Stufe, so viele es
    // gibt (vermutet). Dateien liegen unter chars/items/<name>.chr.
    if (const SpellInfo* sp = spell(p.orb))
        if (!sp->projectiles.empty()) {
            const std::string& n = sp->projectiles[size_t(std::min<int>(p.level, int(sp->projectiles.size()) - 1))];
            pr.model = "chars/items/" + n + ".chr";
        }
    projectiles_.push_back(pr);
}

void MagicSystem::enemy_bolt(int32_t caster, const Vec3& from, const Vec3& to, int32_t target, int record, int orb,
                             int speed) {
    const Actor* a = s_.actor(caster);
    if (!a || record < 0 || size_t(record) >= db().damage_table.size()) return;
    Projectile pr;
    pr.handle = next_handle();
    pr.caster = caster;
    pr.target = target;
    pr.pos = from;
    pr.dest = to;
    pr.start = now();
    pr.orb = orb;
    pr.level = speed;  // Gegnergeschosse haben keine Stufe
    pr.look = visual(orb).missile;
    pr.power = std::max(1, rules::shot_damage(db().damage_table[size_t(record)], true, damage_stats(*a), true, roll()));
    projectiles_.push_back(pr);
}

void MagicSystem::play_sound(const std::string& name, const Vec3& pos) {
    if (name.empty()) return;
    s_.sinks_.audio->play_file(next_handle(), name, true, pos);
}

void MagicSystem::damage(int32_t caster, int32_t target, int orb, int level, bool area) {
    const Actor* c = s_.actor(caster);
    const Actor* t = s_.actor(target);
    const SpellInfo* sp = spell(orb);
    if (!c || !t || !sp) return;
    const int k = std::max(0, std::min(2, level));
    const int entry = area ? sp->record_area[k] : sp->record_ranged[k];
    if (entry < 0) return;  // Leben, Zeit: keine Sätze in damage.sct
    const std::vector<int32_t>& rec = db().damage_table[size_t(entry)];
    // Die Exe nimmt die Werte beim Abschuss, hier beim Treffer. Rüstung zählt nicht (0x4bb3a0).
    const int amount = area ? rules::area_damage(rec, damage_stats(*c), roll())
                            : rules::shot_damage(rec, true, damage_stats(*c), c->enemy, roll());
    if (amount <= 0) return;
    DamageInfo d;
    d.source = caster;
    d.amount = amount;
    d.element = rec.size() > 10 && rec[10] ? uint32_t(rec[10]) : sp->element;  // damage.sct Wort 10
    d.kind = DamageKind::Magic;
    const DamageResult r = apply_damage(s_, target, d);
    if (!r.valid) return;
    MagicEvent e;
    e.kind = area ? MagicEvent::Kind::AreaHit : MagicEvent::Kind::Hit;
    e.tick = now(), e.actor = caster, e.other = target, e.orb = orb, e.level = level, e.amount = r.dealt, e.area = area;
    events_.push_back(e);
    log_line("Takt %lld: %s trifft %s mit %s: %d Schaden, Leben %d", (long long)now(), c->id.c_str(), t->id.c_str(),
             orb_name(orb), r.dealt, int(t->hp));
}

void MagicSystem::heal(int32_t caster, int32_t target, int amount) {
    const int healed = apply_heal(s_, target, amount);
    MagicEvent e;
    e.kind = MagicEvent::Kind::Heal;
    e.tick = now(), e.actor = caster, e.other = target, e.orb = 2, e.amount = healed;
    events_.push_back(e);
    if (const Actor* t = s_.actor(target)) {
        ParticleEmitter em;
        em.name = "HEAL";
        em.points.push_back(t->position);
        em.seed = uint32_t(next_);
        em.duration = 20;
        Effect fx;
        fx.handle = next_handle();
        fx.kind = Effect::Kind::Emitter;
        fx.emitter = em;
        fx.follow = target;
        fx.pos = t->position;
        fx.start = now();
        fx.end = now() + 20 + particle_tail_ticks("HEAL");
        fx.source = "Heilung";
        effects_.push_back(fx);
        log_line("Takt %lld: %s geheilt um %d, Leben %d", (long long)now(), t->id.c_str(), healed, int(t->hp));
    }
}

void MagicSystem::slow(int32_t target, int level) {
    Actor* t = s_.find(target);
    if (!t) return;
    level = std::max(0, std::min(2, level));
    t->time_scale = kTimeScale[level];
    slowed_[target] = now() + kTimeTicks[level];
    MagicEvent e;
    e.kind = MagicEvent::Kind::Slow;
    e.tick = now(), e.other = target, e.orb = 6, e.level = level, e.amount = kTimeTicks[level];
    events_.push_back(e);
}

const SpriteLook& MagicSystem::missile_look(int orb) {
    return visual(orb).missile;
}

void MagicSystem::shot_leaves(int orb, const Vec3& at) {
    play_sound(visual(orb).cast_sound, at);
}

void MagicSystem::shot_lands(int orb, const Vec3& at) {
    add_sprite(visual(orb).impact, at, 0, false, std::string(orb_name(orb)) + " shot lands");
    play_sound(visual(orb).hit_sound, at);
}

void MagicSystem::hit(const Projectile& p, const Vec3& at) {
    const OrbVisual& v = visual(p.orb);
    if (p.orb != 2) add_sprite(v.impact, at, 0, false, std::string(orb_name(p.orb)) + " Einschlag");
    play_sound(v.hit_sound, at);
    if (p.power > 0) {
        // Nur Helden: das verfolgte Ziel, sonst wer am Einschlag steht (eigene Regel). Ohne Rüstung wie jeder Zauber.
        for (const PartyMember& m : s_.party_) {
            const Actor* t = s_.actor(m.handle);
            if (!t || defeated(m.handle) || (p.target && p.target != m.handle) ||
                dist(t->position + Vec3{0, kChestHeight, 0}, at) > kProjectileHitRadius * 1.5f)
                continue;
            DamageInfo d;
            d.source = p.caster;
            d.amount = p.power;
            d.element = 1u << p.orb;
            d.kind = DamageKind::Magic;
            apply_damage(s_, m.handle, d);
        }
        return;
    }
    std::vector<int32_t> targets;
    if (p.target)
        targets.push_back(p.target);
    else
        for (const auto& kv : s_.actors_)
            if (kv.first != p.caster && !kv.second.gone &&
                dist(kv.second.position + Vec3{0, kChestHeight, 0}, at) <= kProjectileHitRadius * 1.5f)
                targets.push_back(kv.first);
    for (int32_t t : targets) {
        if (p.orb == 2)
            heal(p.caster, t, kLifeHeal[std::max(0, std::min(2, p.level))]);
        else if (p.orb == 6)
            slow(t, p.level);
        else
            damage(p.caster, t, p.orb, p.level, false);
    }
}

void MagicSystem::area_effect(int32_t caster, int orb, int level, const Vec3& center) {
    const Actor* c = s_.actor(caster);
    if (!c) return;
    const float radius = area_radius(orb, level);
    ParticleEmitter em;
    em.name = "AREA";
    em.points.push_back(center);
    em.param = orb;
    em.radius = radius;
    em.seed = uint32_t(next_ * 7919);
    Effect fx;
    fx.handle = next_handle();
    fx.kind = Effect::Kind::Emitter;
    fx.emitter = em;
    fx.pos = center;
    fx.start = now();
    fx.end = now() + 26;
    fx.source = std::string(orb_name(orb)) + " Fläche";
    effects_.push_back(fx);
    const OrbVisual& v = visual(orb);
    if (v.area_table >= 0) apply_effect_script(FxTable(v.area_table), v.area_script, 0);

    // Wen trifft es: Zaubert ein Held, die Gegner (Leben: die Gruppe); zaubert ein Gegner, die Helden.
    const bool hostile_caster = c->enemy;
    std::vector<int32_t> hits;
    for (const auto& kv : s_.actors_) {
        const Actor& a = kv.second;
        if (a.gone || defeated(a.handle) || dist_xz(a.position, center) > radius) continue;
        if (orb == 2) {
            if (a.hero == !hostile_caster || a.handle == caster) hits.push_back(a.handle);
        } else if (a.handle != caster && (hostile_caster ? a.hero : a.enemy)) {
            hits.push_back(a.handle);
        }
    }
    for (int32_t h : hits) {
        if (orb == 2)
            heal(caster, h, kLifeHeal[std::max(0, std::min(2, level))]);
        else if (orb == 6)
            slow(h, level);
        else
            damage(caster, h, orb, level, true);
    }
}

int32_t MagicSystem::add_sprite(const SpriteLook& l, const Vec3& pos, int32_t follow, bool loop,
                                const std::string& source) {
    Effect fx;
    fx.handle = next_handle();
    fx.kind = Effect::Kind::Sprite;
    fx.look = l;
    fx.pos = pos;
    fx.follow = follow;
    fx.start = now();
    fx.loop = loop;
    fx.source = source;
    const int64_t len = look_ticks(l);
    fx.end = loop || len < 0 ? -1 : now() + std::max<int64_t>(1, len);
    effects_.push_back(fx);
    return fx.handle;
}

int64_t MagicSystem::look_ticks(const SpriteLook& l) {
    if (l.anim < 0) return int64_t(std::max(1, l.count)) * kExplicitFrameTicks * 3;
    const std::string key = l.sheet + "#" + std::to_string(l.anim);
    auto it = look_ticks_.find(key);
    if (it != look_ticks_.end()) return it->second;
    if (!sprites_) sprites_.reset(new EffectSprites(s_.data()));
    int64_t t = -1;
    if (const EffectSheet* sh = sprites_->sheet(l.sheet))
        if (size_t(l.anim) < sh->sheet.anims.size()) {
            const int64_t at = sprite_anim_ticks(sh->sheet.anims[size_t(l.anim)], sh->sheet.frames.size());
            t = at < 0 ? -1 : (at + kAnimTicksPerLogicTick - 1) / kAnimTicksPerLogicTick;
        }
    look_ticks_[key] = t;
    return t;
}

int MagicSystem::look_frame(const SpriteLook& l, int64_t ticks) {
    if (l.anim < 0) return l.first + int((ticks / kExplicitFrameTicks) % std::max(1, l.count));
    if (!sprites_) sprites_.reset(new EffectSprites(s_.data()));
    const EffectSheet* sh = sprites_->sheet(l.sheet);
    if (!sh || size_t(l.anim) >= sh->sheet.anims.size()) return -1;
    return sprite_anim_frame(sh->sheet.anims[size_t(l.anim)], sh->sheet.frames.size(), ticks * kAnimTicksPerLogicTick);
}

// ---------------------------------------------------------------------------------------------------------
// Raumskripte

int32_t MagicSystem::play_3d_fx(const std::string& name, const std::vector<Vec3>& points, const Vec3& dir, int param) {
    ParticleEmitter em;
    em.name = name;
    em.points = points;
    em.dir = dir;
    em.param = param;
    em.seed = uint32_t(next_ * 2654435761u);
    // Viertes Argument: bei SJET 10 bis 60 (randomize_int in gno/boilarea), FHOLE 20: Dauer in Takten (vermutet);
    // bei RAIN 0, 3, 5 (Stärke, vermutet), DRIP 6 (Tropfen, vermutet), FIRE 0: ohne Ende.
    const bool timed = name == "SJET" || name == "FHOLE" || name == "FIREHOLE" || name == "FIREHOLEUP" ||
                       name == "SPARK" || name == "FIRESPARK" || name == "ROCKFALL" || name == "BOLT" ||
                       name == "PANTOSMOKE";
    em.duration = timed ? (param > 0 ? param : 40) : -1;
    Effect fx;
    fx.handle = next_handle();
    fx.kind = Effect::Kind::Emitter;
    fx.emitter = em;
    fx.pos = points.empty() ? Vec3() : points[0];
    fx.start = now();
    fx.end = em.duration >= 0 ? now() + em.duration + particle_tail_ticks(name) : -1;
    fx.source = "play_3d_fx " + name;
    effects_.push_back(fx);
    if (name != "SJET")  // gno/boilarea ruft SJET alle paar Sekunden
        log_line("Takt %lld: play_3d_fx %s, %d Lagen, Zahl %d", (long long)now(), name.c_str(), int(points.size()),
                 param);
    return fx.handle;
}

int32_t MagicSystem::play_tele_effect(const Vec3& pos) {
    add_sprite(frames("xplode", 13, 2, EffectBlend::Add, 12.0f), pos + Vec3{0, 120, 0}, 0, false, "Teleport Blitz");
    ParticleEmitter em;
    em.name = "TELE";
    em.points.push_back(pos);
    em.seed = uint32_t(next_ * 40503u);
    Effect fx;
    fx.handle = next_handle();
    fx.kind = Effect::Kind::Emitter;
    fx.emitter = em;
    fx.pos = pos;
    fx.start = now();
    fx.source = "play_tele_effect_at_pos";
    effects_.push_back(fx);
    return fx.handle;
}

int32_t MagicSystem::door_particles(int door, int intensity, int type, int time) {
    const Room& r = s_.room();
    const RoomExit* ex = r.exit(door);
    if (!ex) return 0;
    ParticleEmitter em;
    em.name = "DOOR";
    em.points.push_back(ex->center);
    em.param = type;
    em.intensity = intensity;
    em.seed = uint32_t(door * 131 + 7);
    em.duration = time > 0 ? time : -1;
    Effect fx;
    fx.handle = next_handle();
    fx.kind = Effect::Kind::Emitter;
    fx.emitter = em;
    fx.pos = ex->center;
    fx.start = now();
    fx.end = time > 0 ? now() + time + particle_tail_ticks("DOOR") : -1;
    fx.source = "set_door_particle_effect";
    effects_.push_back(fx);
    return fx.handle;
}

int32_t MagicSystem::apply_effect_script(FxTable table, int index, int32_t actor) {
    const FxScript* sc = fx_scripts(s_.data()).get(table, index);
    if (!sc) return 0;
    Effect fx;
    fx.handle = next_handle();
    fx.kind = Effect::Kind::Script;
    fx.table = table;
    fx.script = index;
    fx.follow = actor;
    if (const Actor* a = s_.actor(actor)) fx.pos = a->position;
    fx.start = now();
    fx.end = now() + std::max(1, sc->length());
    fx.source = std::string(fx_table_gamevar(table)) + " " + std::to_string(index);
    effects_.push_back(fx);
    log_line("Takt %lld: Effektskript %s (%d Takte)", (long long)now(), fx.source.c_str(), int(sc->length()));
    return fx.handle;
}

bool MagicSystem::remove_effect(int32_t handle) {
    for (Effect& e : effects_)
        if (e.handle == handle) {
            if (e.kind == Effect::Kind::Emitter) {
                // Keine neuen Teilchen mehr, die übrigen laufen aus.
                e.emitter.duration = std::max<int64_t>(0, now() - e.start);
                e.end = now() + particle_tail_ticks(e.emitter.name);
            } else {
                e.end = now();
            }
            return true;
        }
    return false;
}

float MagicSystem::light_factor() const {
    int level = -1;
    const FxScriptTables& t = fx_scripts(s_.data());
    for (const Effect& e : effects_) {
        if (e.kind != Effect::Kind::Script) continue;
        const FxScript* sc = t.get(e.table, e.script);
        if (!sc) continue;
        level = std::max(level, fx_state_at(*sc, int32_t(now() - e.start)).light);
    }
    // Stufe 10 (höchster Wert, misc 6) verdoppelt fast die Helligkeit (eigene Wahl).
    return level <= 0 ? 1.0f : 1.0f + 0.08f * float(level);
}

int MagicSystem::fade_level(int32_t actor) const {
    int level = -1;
    const FxScriptTables& t = fx_scripts(s_.data());
    for (const Effect& e : effects_) {
        if (e.kind != Effect::Kind::Script || e.follow != actor) continue;
        const FxScript* sc = t.get(e.table, e.script);
        if (sc) level = std::max(level, fx_state_at(*sc, int32_t(now() - e.start)).fade);
    }
    return level;
}

// ---------------------------------------------------------------------------------------------------------
// Gegner

int MagicSystem::enemy_orb(const Actor& a) const {
    // Gegnertypen mit Kugel in chartemp.sct (Gegenstände 0 bis 7, belegt: 20 Typen, Feuergeist, Schneegeist,
    // Flayer, Beholder, Pestmänner, Fischmänner, tote Königin). Zuordnung Figur -> Typ über den Eintragsnamen
    // ("fflayer") oder den Ordner.
    const std::string id = lower_ascii(a.id);
    const std::string folder = a.set ? a.set->folder : std::string();
    int by_folder = -1;
    for (const EnemyType& t : db().enemies) {
        int orb = -1;
        for (const EnemyItem& it : t.items)
            if (it.item >= 0 && it.item < kOrbCount) orb = it.item;
        if (orb < 0) continue;
        if (lower_ascii(t.template_name) == id) return orb;
        if (by_folder < 0 && !folder.empty() && t.folder == folder) by_folder = orb;
    }
    return by_folder;
}

void MagicSystem::enemy_casting() {
    // Eigene Regel: ein Gegner mit Kugel wirkt alle kEnemyCastInterval Takte einen Fernzauber auf den nächsten Helden
    // in kEnemyCastRange (Handbuch S. 13 nennt Gegner, die blaue Kugeln fallen lassen; KI-Wörter offen).
    bool any = false;
    for (const auto& kv : s_.actors_)
        if (kv.second.enemy && !kv.second.gone) any = true;
    if (!any || s_.enemies_paused()) return;
    for (auto& kv : s_.actors_) {
        Actor& a = kv.second;
        if (!a.enemy || a.gone || defeated(a.handle)) continue;
        const int orb = enemy_orb(a);
        if (orb < 0) continue;
        auto r = enemy_ready_.find(a.handle);
        if (r == enemy_ready_.end()) {
            enemy_ready_[a.handle] = now() + kEnemyCastInterval / 2 + (a.handle / 16) % 20;
            continue;
        }
        if (now() < r->second) continue;
        int32_t best = 0;
        float bd = kEnemyCastRange;
        for (const PartyMember& m : s_.party_) {
            const Actor* h = s_.actor(m.handle);
            if (!h || h->hp <= 0 || magic_items::unseen(s_, m.handle)) continue;
            const float d = dist_xz(h->position, a.position);
            if (d < bd) bd = d, best = h->handle;
        }
        r->second = now() + kEnemyCastInterval;
        if (best) cast(a.handle, false, best, Vec3());
    }
}

int32_t MagicSystem::spawn_enemy(const std::string& id, const Vec3& pos) {
    Actor& a = s_.create_actor(id, pos, 0);
    a.enemy = true;
    if (const CharStats* st = stats(a)) {
        if (a.hp_max <= 0) a.hp = a.hp_max = st->hp;
        if (a.mp_max <= 0) a.mp = a.mp_max = st->magic;
    }
    if (a.hp_max <= 0) a.hp = a.hp_max = 20;
    return a.handle;
}

bool MagicSystem::defeated(int32_t handle) const {
    const Actor* a = s_.actor(handle);
    return (a && a->dead) || dying_.count(handle) != 0;
}

void MagicSystem::note_defeat(int32_t handle, bool animate) {
    Actor* a = s_.find(handle);
    if (!a) return;
    MagicEvent e;
    e.kind = MagicEvent::Kind::Defeat;
    e.tick = now(), e.other = handle;
    events_.push_back(e);
    if (!animate) return;
    // Ohne CombatSystem (fremder CombatSink): eigene Todesanimation wie vor dem Zusammenführen.
    a->dead = true;
    if (a->hero) return;
    int64_t len = 30;
    if (a->set && !a->set->folder.empty()) {
        std::string name;
        auto o = a->set->overrides.find(38);  // Platz 38 "DieTwist" (Tod, docs/module-spieldaten.md)
        if (o != a->set->overrides.end())
            name = o->second;
        else {
            auto g = s_.chars_.general_table().find(38);
            if (g != s_.chars_.general_table().end()) name = g->second;
        }
        if (const AnimInfo* info = name.empty() ? nullptr : s_.chars_.anim(a->set->folder, name)) {
            a->path.clear();
            a->path_index = 0;
            a->waypoints.clear();
            s_.set_anim(*a, info->path, info->frames, true);
            a->stand_anim = info->path;  // nach dem Ende liegen bleiben
            a->stand_frames = info->frames;
            len = int64_t(info->frames) + 60;  // danach noch 3 s liegen (eigene Wahl)
        }
    }
    dying_[handle] = now() + len;
}

// ---------------------------------------------------------------------------------------------------------

void MagicSystem::tick() {
    const int64_t t = now();
    // Magie erholt sich (rules::magic_regen, Handbuch S. 13), Verlangsamung läuft ab.
    for (const PartyMember& m : s_.party_) {
        Actor* a = s_.find(m.handle);
        if (!a || a->mp_max <= 0 || a->mp >= a->mp_max) continue;
        const CharStats* st = stats(*a);
        CharStats none;
        HeroMagic& h = magic_of(a->handle);
        h.mp_fraction += float(rules::magic_regen(st ? *st : none)) / float(kTicksPerSecond);
        while (h.mp_fraction >= 1.0f && a->mp < a->mp_max) a->mp += 1, h.mp_fraction -= 1.0f;
    }
    for (auto it = slowed_.begin(); it != slowed_.end();) {
        if (t >= it->second) {
            if (Actor* a = s_.find(it->first)) a->time_scale = 1.0f;
            it = slowed_.erase(it);
        } else {
            ++it;
        }
    }

    // Zauber verlassen die Hand.
    std::vector<Pending> due;
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (t >= it->fire)
            due.push_back(*it), it = pending_.erase(it);
        else
            ++it;
    }
    for (const Pending& p : due) release(p);

    // Geschosse fliegen.
    std::vector<Projectile> keep;
    std::vector<std::pair<Projectile, Vec3>> hits;
    for (Projectile& p : projectiles_) {
        bool alive = false;
        if (p.target) {
            const Vec3 d = actor_point(p.target, kChestHeight, alive);
            const Actor* c = s_.actor(p.caster);
            const bool lost = c && c->enemy && magic_items::unseen(s_, p.target);  // 0x475b10
            if (alive && !lost && !defeated(p.target))
                p.dest = d;
            else if (p.target != p.caster)
                p.target = 0;  // Ziel weg: fliegt zum letzten Punkt
        }
        if (p.beam) {
            if (t - p.start == 1) {
                hits.push_back({p, p.dest});
                s_.strike_along(p.pos, p.dest + (p.dest - p.pos) * 0.02f);
            }
            if (t - p.start < 4) keep.push_back(p);
            continue;
        }
        const Vec3 d = p.dest - p.pos;
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        const float speed = p.power ? (p.level ? float(p.level) : kBoltSpeed) : kProjectileSpeed;
        // Zielflächen wie die Exe (0x492930). Anders als dort endet ein Zauber hier nicht an der ersten Fläche: seine
        // Bahn ist nicht die der Exe (Zielsuche 0x475b10), an Wänden blieben sonst Ziele unerreichbar.
        if (len <= speed || (p.target && len <= kProjectileHitRadius)) {
            s_.strike_along(p.pos, p.dest + d * 0.02f);  // Ziel auf der Fläche: ein Stück darüber hinaus
            p.pos = p.dest;
            hits.push_back({p, p.dest});
            continue;
        }
        s_.strike_along(p.pos, p.pos + d * (speed / len));
        p.pos = p.pos + d * (speed / len);
        if (t - p.start > kProjectileMaxTicks) continue;  // verpufft
        keep.push_back(p);
    }
    projectiles_.swap(keep);
    for (const auto& h : hits) hit(h.first, h.second);

    if (enemy_ai) enemy_casting();

    // Effekte: mitgeführte Lage, Töne der Effektskripte, Ende.
    const FxScriptTables& tables = fx_scripts(s_.data());
    for (Effect& e : effects_) {
        if (e.follow)
            if (const Actor* a = s_.actor(e.follow)) {
                e.pos = a->position + e.offset;
                if (e.kind == Effect::Kind::Emitter && !e.emitter.points.empty()) e.emitter.points[0] = a->position;
            }
        if (e.kind != Effect::Kind::Script) continue;
        const FxScript* sc = tables.get(e.table, e.script);
        if (!sc) continue;
        const int32_t age = int32_t(t - e.start);
        for (const FxCommand& c : sc->commands)
            if (c.time == age && c.op == 5 && !c.args.empty())
                s_.sinks_.audio->play_sound(next_handle(), c.args[0] >> 16, c.args[0] & 0xffff, false, true, e.pos);
        // Ausgeblendet bis zum Ende (char_gen 8): bleibt ausgeblendet, solange die Figur da ist.
        if (e.end >= 0 && t + 1 >= e.end && e.follow && fx_state_at(*sc, age).fade >= 7) e.end = -1;
    }
    for (auto it = effects_.begin(); it != effects_.end();) {
        const bool follow_gone = it->follow && (!s_.actor(it->follow) || s_.actor(it->follow)->gone);
        if ((it->end >= 0 && t + 1 >= it->end) || follow_gone)
            it = effects_.erase(it);
        else
            ++it;
    }

    // Besiegte Gegner verlassen nach der Todesanimation den Raum.
    for (auto it = dying_.begin(); it != dying_.end();) {
        Actor* a = s_.find(it->first);
        if (!a) {
            it = dying_.erase(it);
            continue;
        }
        // Todesanimation am letzten Bild anhalten (sonst liefe sie als Standanimation wieder von vorn).
        if (a->one_shot && a->frame + 1.0f >= float(a->anim_frames))
            a->time_scale = 0, a->frame = float(a->anim_frames) - 1;
        if (t >= it->second) a->gone = true;
        ++it;
    }
}

uint64_t MagicSystem::state_hash() const {
    uint64_t h = 1469598103934665603ull;
    for (int o : owned_) fnv(h, o);
    for (const auto& kv : heroes_) {
        fnv(h, kv.first);
        fnv(h, kv.second.orb);
        fnv(h, kv.second.ready_tick);
    }
    for (const Effect& e : effects_) {
        fnv(h, e.handle);
        fnv(h, e.start);
        fnv(h, e.end);
    }
    for (const Projectile& p : projectiles_) {
        fnv(h, p.handle);
        fnv(h, int64_t(std::lround(p.pos.x * 16)));
        fnv(h, int64_t(std::lround(p.pos.y * 16)));
        fnv(h, int64_t(std::lround(p.pos.z * 16)));
    }
    fnv(h, int64_t(rng_));
    return h;
}

}  // namespace silver::game

// The magic items: charged shots of the weapons 73 to 75 and 100, rings 76 and 78, golem scroll 79. Numbers from the
// exe and the game data, docs/module-gegenstaende.md.
#include <cmath>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/combat.h"
#include "game/damage.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/magic.h"
#include "game/magic_items.h"
#include "game/savegame.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr int kIceWand = 73, kFireSword = 74, kLightningStaff = 75, kRingUnseen = 76, kRingSpellProof = 78;
constexpr int kGolem = ItemSystem::kGolemScroll, kHammer = 100, kGrunt = 0, kFull = 100;

struct Hall {
    GameData data;
    GameDatabase db;
    ItemSystem items;
    GameSession s;

    explicit Hall(const std::string& game_dir)
        : data(game_dir), db(load_game_database(data)), items(db, load_items_data(data)), s(data, sinks()) {
        items.new_game();
        s.start_in("gno/boilarea", -1, 2);
        for (const auto& kv : s.actors())
            if (!kv.second.hero) s.actor_mut(kv.first)->gone = true;
        s.tick();
    }
    GameSession::Sinks sinks() {
        GameSession::Sinks k;
        k.items = &items;
        return k;
    }
    CombatSystem& combat() { return *s.combat(); }
    const Actor& david() const { return *s.primary_actor(); }
    ItemInstance& item(int32_t uid) { return *items.state().find(uid); }
    int32_t wear(int type) {
        const int32_t uid = items.give("david", type);
        item(uid).charge = kFull;
        check(items.use(s, david().handle, uid), "goes on: " + std::to_string(type));
        s.tick();
        return uid;
    }
    // A foe on the floor at that distance of David, whichever side has room for it.
    int32_t foe(float distance) {
        const Vec3 at = david().position;
        const Vec3 sides[] = {{distance, 0, 0}, {-distance, 0, 0}, {0, 0, distance}, {0, 0, -distance}};
        for (const Vec3& side : sides) {
            Vec3 floor;
            if (!s.room().mesh.ground(at + side, floor) || s.room().mesh.find_path(at, floor).points.empty()) continue;
            const int32_t h = combat().spawn_enemy(foe_type(), 0, floor, 0);
            s.actor_mut(h)->hp = s.actor_mut(h)->hp_max = 5000;
            return h;
        }
        check(false, "room for a foe");
        return 0;
    }
    int foe_type() const {
        for (const EnemyType& e : db.enemies)
            if (e.template_name.compare(0, 7, "fsgrunt") == 0) return e.id;
        return kGrunt;
    }
    void shoot(int32_t target) { s.submit(Command::act(Command::Action::Ranged, target)); }
    void ticks(int n) {
        for (int i = 0; i < n; ++i) s.tick();
    }
    bool saw(CombatEvent::Kind kind, int32_t victim) {
        for (const CombatEvent& e : combat().events())
            if (e.kind == kind && e.target == victim) return true;
        return false;
    }
};

struct Weapon {
    int item, cost, kind;
};
constexpr Weapon kWeapons[] = {{kIceWand, 25, 7}, {kFireSword, 25, 8}, {kLightningStaff, 25, 9}, {kHammer, 10, 7}};

// The fire demon of gno/screen6, up and ready to fight, with David 770 away and nobody else around.
struct DemonFight {
    static constexpr float kGuardRange = 600;
    Hall h;
    int32_t demon = 0;
    int full = 0;
    bool shot = false, guarded = false, early = false, blocked = false;

    DemonFight(const std::string& game_dir, int weapon) : h(game_dir) {
        h.wear(weapon);
        h.s.start_in("gno/screen6", -1, 1);
        for (int i = 0; i < 2000 && !ready(); ++i) h.s.tick();
        if (!ready()) return;
        h.ticks(150);  // nothing hurts him while he appears
        for (const auto& kv : h.s.actors())
            if (kv.first != demon && kv.second.prefix('f')) h.s.actor_mut(kv.first)->gone = true;
        // One of the imp places of the exe (0x6b84c8): the shot has a way to go before it is near.
        Actor* david = h.s.actor_mut(h.david().handle);
        david->position = {1215, 625, 7350};
        david->path.clear();
        full = hp();
    }
    int hp() const { return h.s.actor(demon)->hp; }
    bool ready() {
        for (const auto& kv : h.s.actors())
            if (kv.second.id == "fdemonb") demon = kv.first;
        return demon && !h.s.hidden(demon) && h.s.input_system() == 1;
    }
    bool shot_is_close() {
        for (const Shot& s : h.combat().shots()) {
            const Vec3 d = s.pos - h.s.actor(demon)->position;
            if (std::hypot(d.x, d.z) < kGuardRange) return true;
        }
        return false;
    }
    void tick() {
        h.combat().heal(h.david().handle, 1000);
        h.s.tick();
        shot = shot || !h.combat().shots().empty();
        const bool guards = h.s.actor(demon)->anim.find("dbdefend") != std::string::npos;
        if (guards && !guarded) early = !shot_is_close();
        guarded = guarded || guards;
        blocked = h.saw(CombatEvent::Blocked, demon);
    }
    // One shot at him, until it is stopped or hurts him.
    void shoot() {
        for (int i = 0; i < 400 && !blocked && hp() == full; ++i) {
            if (!shot && i % 20 == 0) h.shoot(demon);
            tick();
        }
    }
};

}  // namespace

// A shot of kind 7 within 600 units raises the guard of the fire demon (exe 0x457b60), other shots do not.
SILVER_TEST_DATA(magic_items_demon_guard) {
    for (const Weapon& w : kWeapons) {
        const std::string name = "item " + std::to_string(w.item) + ": ";
        DemonFight f(game_dir, w.item);
        check(f.ready(), name + "the demon is there");
        if (!f.ready()) return;
        f.shoot();
        const bool ice = w.kind == 7;
        check(f.shot, name + "David shoots at the demon");
        check(f.guarded == ice, name + (ice ? "the shot raises the guard" : "no guard against this shot"));
        check(!f.early, name + "only once the shot is near");
        check(f.blocked == ice, name + (ice ? "the guard stops the shot" : "nothing stops the shot"));
        check((f.hp() == f.full) == ice, name + (ice ? "no damage" : "damage"));
    }
}

// After calling an imp the fire demon is worn out: a hit stuns him until he is back in idle (exe 0x457c32), from then
// on he laughs again.
SILVER_TEST_DATA(magic_items_demon_tired) {
    for (const bool idle : {false, true}) {
        const std::string name = idle ? "in idle after the call: " : "right after the call: ";
        DemonFight f(game_dir, kIceWand);
        check(f.ready(), name + "the demon is there");
        if (!f.ready()) return;
        auto plays = [&](const char* anim) { return f.h.s.actor(f.demon)->anim.find(anim) != std::string::npos; };
        for (int i = 0; i < 2000 && !plays("dbphew"); ++i) f.tick();
        check(plays("dbphew"), name + "he has called an imp");
        for (int i = 0; idle && i < 300 && plays("dbphew"); ++i) f.tick();
        f.h.ticks(3);
        check(plays("dbphew") != idle, name + "the moment of the hit");
        DamageInfo hit;
        hit.source = f.h.david().handle;
        hit.amount = 1;
        check(f.h.combat().take_damage(f.demon, hit).dealt == 1, name + "the blow hurts him");
        bool laughs = false;
        for (int i = 0; i < 50; ++i) {
            f.tick();
            laughs = laughs || plays("dblaugh");
        }
        check(laughs == idle, name + (idle ? "he laughs" : "he is stunned"));
    }
}

SILVER_TEST_DATA(magic_items_charged_shot) {
    for (const Weapon& w : kWeapons) {
        Hall h(game_dir);
        const std::string name = "item " + std::to_string(w.item) + ": ";
        const int32_t uid = h.wear(w.item);
        check(h.combat().fighter(h.david().handle)->weapon == w.item, name + "in the hand of the fighter");
        const int32_t foe = h.foe(450);
        const int before = h.s.actor(foe)->hp;
        h.shoot(foe);
        h.s.tick();
        check(h.item(uid).charge == kFull - w.cost, name + "one shot takes its share of the charge");
        check(h.combat().shots().empty(), name + "the shot leaves with the arm");
        for (int i = 0; i < 20 && h.combat().shots().empty(); ++i) h.s.tick();
        check(h.combat().shots().size() == 1 && shot_kind(h.db.item(w.item)->icon_value)->kind == w.kind,
              name + "a shot of its own kind flies");
        for (int i = 0; i < 60 && h.s.actor(foe)->hp == before; ++i) h.s.tick();
        check(h.s.actor(foe)->hp < before, name + "and hurts the foe");

        const int left = h.item(uid).charge;
        h.ticks(int(0.03 / h.db.item(w.item)->charge_per_tick));
        check(h.item(uid).charge > left, name + "the charge comes back");
    }
}

SILVER_TEST_DATA(magic_items_empty_weapon_strikes) {
    Hall h(game_dir);
    const int32_t uid = h.wear(kIceWand);
    const int32_t foe = h.foe(120);
    h.item(uid).charge = 24;
    check(!h.combat().can_shoot(h.david().handle), "24 percent are not enough for a shot");
    h.shoot(foe);
    h.s.tick();
    check(h.combat().fighter(h.david().handle)->phase == Phase::Attack && h.item(uid).charge >= 24,
          "he strikes with it instead");
}

SILVER_TEST_DATA(magic_items_interrupted_shot) {
    Hall h(game_dir);
    const int32_t uid = h.wear(kFireSword);
    const int32_t foe = h.foe(450);
    h.shoot(foe);
    h.s.tick();
    check(h.item(uid).charge == 75, "charge taken");
    DamageInfo d;
    d.source = foe, d.amount = 1, d.kind = DamageKind::Melee;
    h.combat().take_damage(h.david().handle, d);
    h.s.tick();
    check(h.item(uid).charge == kFull && h.combat().shots().empty(), "a hit before the shot leaves gives it back");
}

SILVER_TEST_DATA(magic_items_ring_unseen) {
    Hall h(game_dir);
    const int32_t foe = h.foe(500);
    h.ticks(20);
    check(h.combat().fighter(foe)->target == h.david().handle, "the foe has seen him");
    const int32_t uid = h.wear(kRingUnseen);
    check(magic_items::unseen(h.s, h.david().handle) && !h.s.hidden(h.david().handle), "unseen, but still drawn");
    h.combat().clear_events();
    const int before = h.item(uid).charge;
    h.ticks(120);
    check(h.combat().fighter(foe)->target == 0 && !h.saw(CombatEvent::Swing, h.david().handle), "and left alone");
    check(h.item(uid).charge < before, "the ring uses up its charge");

    h.item(uid).charge = 1;
    h.ticks(60);
    check(!h.item(uid).equipped && !magic_items::unseen(h.s, h.david().handle), "empty it comes off");
    h.ticks(20);
    check(h.combat().fighter(foe)->target == h.david().handle, "and the foe sees him again");
    const int left = h.item(uid).charge;
    h.ticks(330);
    check(h.item(uid).charge > left, "the charge comes back");
}

SILVER_TEST_DATA(magic_items_ring_against_spells) {
    Hall h(game_dir);
    const int32_t foe = h.foe(500);
    const int32_t david = h.david().handle;
    const int32_t uid = h.wear(kRingSpellProof);
    auto dealt = [&](DamageKind kind) {
        DamageInfo d;
        d.source = foe, d.amount = 5, d.kind = kind;
        return apply_damage(h.s, david, d).dealt;
    };
    check(dealt(DamageKind::Magic) == 0, "no damage from a spell");
    check(dealt(DamageKind::Melee) == 5, "a blow still hurts");
    const int before = h.item(uid).charge;
    h.ticks(100);
    check(h.item(uid).charge < before, "the ring uses up its charge");
    h.item(uid).charge = 1;
    h.ticks(60);
    check(!h.item(uid).equipped && dealt(DamageKind::Magic) == 5, "empty it comes off and spells hurt again");
    const int left = h.item(uid).charge;
    h.ticks(330);
    check(h.item(uid).charge > left, "the charge comes back");
}

namespace {

int32_t golem_of(Hall& h) {
    for (const auto& kv : h.s.actors())
        if (h.combat().is_golem(kv.first) && !kv.second.dead && !kv.second.gone) return kv.first;
    return 0;
}

int32_t call_golem(Hall& h) {
    const int32_t uid = h.items.give("david", kGolem);
    h.item(uid).charge = 99;
    check(!h.items.use(h.s, h.david().handle, uid), "only with a full charge");
    h.item(uid).charge = kFull;
    check(h.items.use(h.s, h.david().handle, uid), "the scroll is read");
    check(h.item(uid).charge == 0 && !h.item(uid).equipped, "the whole charge, nothing is worn");
    return uid;
}

}  // namespace

SILVER_TEST_DATA(magic_items_golem) {
    Hall h(game_dir);
    const int32_t foe = h.foe(500);
    const int before = h.s.actor(foe)->hp;
    const int32_t enemies = h.combat().enemies_alive();
    const int32_t uid = call_golem(h);
    const int32_t golem = golem_of(h);
    check(golem != 0 && h.s.vars().object_field(golem, GameVars::kCharacterStats, 4) == 6, "a golem of level 6");
    check(h.combat().enemies_alive() == enemies, "it is no enemy");
    DamageInfo d;
    d.source = foe, d.amount = 500;
    check(apply_damage(h.s, golem, d).dealt == 0, "nothing hurts it");
    check(h.combat().hostile(foe, golem), "foes go for it");
    h.ticks(600);
    check(h.s.actor(foe)->hp < before, "it fights the foe");
    check(h.item(uid).charge > 0, "the charge comes back");
    h.ticks(2350);
    check(golem_of(h) == golem, "it stays 50 seconds of 60 ticks");
    h.ticks(60);
    check(golem_of(h) == 0, "then it dies");
}

SILVER_TEST_DATA(magic_items_golem_levels) {
    Hall h(game_dir);
    const int32_t first = h.items.give("david", kGolem);
    check(h.items.give("david", kGolem) == first && h.item(first).level == 2, "a second scroll raises the first");
    h.items.give("david", kGolem);
    h.items.give("david", kGolem);
    check(h.item(first).level == 3, "up to III");
    h.item(first).charge = kFull;
    h.items.use(h.s, h.david().handle, first);
    check(h.s.vars().object_field(golem_of(h), GameVars::kCharacterStats, 4) == 10, "whose golem has level 10");
    const int32_t old = golem_of(h);
    h.item(first).charge = kFull;
    h.items.use(h.s, h.david().handle, first);
    check(golem_of(h) != old && h.s.actor(old)->gone, "a new golem replaces the old one");
}

SILVER_TEST_DATA(magic_items_in_savegame) {
    Hall h(game_dir);
    h.wear(kFireSword);
    const int32_t foe = h.foe(500);
    call_golem(h);
    h.shoot(foe);
    h.ticks(5);
    const auto same_future = [&](const char* what) {
        const std::vector<uint8_t> save = save_session(h.s);
        Hall l(game_dir);
        load_session(l.s, {save.data(), save.size()});
        Hall r(game_dir);
        load_session(r.s, {save.data(), save.size()});
        check(golem_of(l) != 0, std::string(what) + ": the golem is still there");
        l.ticks(40);
        h.ticks(40);
        check(l.s.state_hash() == h.s.state_hash(), std::string(what) + ": goes on as before");
    };
    same_future("arm raised");
    // The foe is at his side by now and may spoil a shot.
    for (int i = 0; i < 300 && h.combat().shots().empty(); ++i) {
        if (h.combat().fighter(h.david().handle)->phase == Phase::Idle) h.shoot(foe);
        h.s.tick();
    }
    check(!h.combat().shots().empty(), "a shot in the air");
    same_future("shot in the air");
}

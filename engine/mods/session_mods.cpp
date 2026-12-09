#include "mods/session_mods.h"

#include <algorithm>

#include "game/combat.h"
#include "game/damage.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/key_names.h"
#include "script/game_vars.h"

namespace silver::mods {

namespace {

constexpr int kMaxGold = 1000000;  // wie die Obergrenze in ItemSystem::give

// Der Zugriff der Mods auf die Sitzung: nur einfache Werte, jede Änderung über die Schnittstellen des Spiels.
class SessionState : public ModState {
public:
    SessionState(game::GameSession& s, game::ItemSystem* items) : s_(s), items_(items) {}

    int64_t tick() const override { return s_.ticks(); }
    std::string room() const override { return s_.has_room() ? s_.room().name : std::string(); }
    int var(int number) const override {
        return number >= 0 && uint32_t(number) < GameVars::kGlobalCount ? s_.vars().global(uint32_t(number)) : 0;
    }
    bool set_var(int number, int value) override {
        if (number < 0 || uint32_t(number) >= GameVars::kGlobalCount) return false;
        s_.vars().set_global(uint32_t(number), value);
        return true;
    }
    int party_size() const override { return int(s_.party().size()); }
    std::string hero_id(int index) const override {
        const game::Actor* a = hero(index);
        return a ? a->id : std::string();
    }
    int hero_hp(int index) const override {
        const game::Actor* a = hero(index);
        return a ? a->hp : -1;
    }
    int hero_max_hp(int index) const override {
        const game::Actor* a = hero(index);
        return a ? a->hp_max : -1;
    }
    int heal_hero(int index, int amount) override {
        const game::Actor* a = hero(index);
        return a ? game::apply_heal(s_, a->handle, amount) : 0;
    }
    int hurt_hero(int index, int amount) override {
        const game::Actor* a = hero(index);
        if (!a) return 0;
        game::DamageInfo d;
        d.amount = amount;
        d.kind = game::DamageKind::Script;
        return game::apply_damage(s_, a->handle, d).dealt;
    }
    int gold() const override { return items_ ? items_->state().gold : 0; }
    int add_gold(int amount) override {
        if (!items_) return 0;
        const game::Actor* p = s_.primary_actor();
        if (amount > 0 && p) {
            items_->give(game::ItemSystem::hero_key(*p), game::ItemSystem::kGold, amount);
        } else if (amount < 0) {
            items_->state().gold = std::max(0, items_->state().gold + std::max(amount, -kMaxGold));
        }
        return items_->state().gold;
    }

private:
    const game::Actor* hero(int index) const {
        if (index < 1 || size_t(index) > s_.party().size()) return nullptr;
        return s_.actor(s_.party()[size_t(index) - 1].handle);
    }

    game::GameSession& s_;
    game::ItemSystem* items_;
};

bool is_enemy(const game::Actor& a) {
    return !a.hero && (a.enemy || a.prefix('f'));
}

}  // namespace

std::vector<int> mod_key_codes(int menu_key) {
    std::vector<int> out;
    for (const int vk : game::menu_key_choices())
        if (vk != menu_key) out.push_back(vk);
    return out;
}

struct SessionMods::Impl {
    Impl(std::shared_ptr<const ModSet> mods, game::GameSession& session, game::ItemSystem* items, int menu_key)
        : set(std::move(mods)), s(session), state(session, items), keys(mod_key_codes(menu_key)) {
        std::vector<std::string> names(keys.size());
        for (size_t i = 0; i < keys.size(); ++i) names[i] = game::key_name(keys[i]);
        scripts = std::make_unique<ModScripts>(*set, state, session.seed(), names);
    }

    // Kampfereignisse der Takte [cursor, ticks): Tod, Treffer und Tod der Helden.
    void combat_events(int64_t now) {
        const game::CombatSystem* cs = s.combat();
        if (!cs) return;
        for (const game::CombatEvent& e : cs->events()) {
            if (e.tick < cursor || e.tick >= now) continue;
            const game::Actor* a = s.actor(e.target);
            if (!a) continue;
            switch (e.kind) {
                case game::CombatEvent::Death:
                    if (is_enemy(*a)) scripts->enemy_killed(a->id);
                    break;
                case game::CombatEvent::Hit:
                    if (a->hero) scripts->hero_hit(a->id, e.damage);
                    break;
                case game::CombatEvent::HeroDeath:
                    scripts->hero_died(a->id);
                    break;
                default:
                    break;
            }
        }
    }

    void room_changed() {
        if (!s.has_room()) return;
        if (s.room_changes() == room_changes && s.room().name == room) return;
        room_changes = s.room_changes();
        room = s.room().name;
        scripts->room_enter(room);
    }

    std::shared_ptr<const ModSet> set;
    game::GameSession& s;
    SessionState state;
    std::vector<int> keys;
    std::unique_ptr<ModScripts> scripts;
    int64_t cursor = 0, last_tick = -1;
    int room_changes = -1;
    std::string room;
};

SessionMods::SessionMods(std::shared_ptr<const ModSet> set, game::GameSession& session, game::ItemSystem* items,
                         int menu_key)
    : impl_(new Impl(std::move(set), session, items, menu_key)) {}

SessionMods::~SessionMods() = default;

void SessionMods::start() {
    Impl& m = *impl_;
    m.cursor = m.last_tick = m.s.ticks();
    m.scripts->begin_step();
    m.scripts->game_start();
    m.room_changes = -1;
    m.room.clear();
    m.room_changed();
}

void SessionMods::after_tick() {
    Impl& m = *impl_;
    const int64_t now = m.s.ticks();
    if (now == m.last_tick) return;
    m.last_tick = now;
    m.scripts->begin_step();
    m.room_changed();
    m.combat_events(now);
    m.cursor = now;
    m.scripts->tick(now);
}

void SessionMods::keys(const bool pressed[256]) {
    for (const int vk : impl_->keys)
        if (pressed[vk & 0xff]) impl_->scripts->key(game::key_name(vk));
}

const std::vector<ModText>& SessionMods::texts() const {
    return impl_->scripts->texts();
}

const ModScripts& SessionMods::scripts() const {
    return *impl_->scripts;
}

const ModSet& SessionMods::set() const {
    return *impl_->set;
}

}  // namespace silver::mods

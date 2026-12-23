// The amulet LYCAN: shape, strength and way back (exe 0x50f570, 0x510380, 0x5117a0, 0x513d70), and the charge of the
// other magic items (0x4d2470). docs/module-gegenstaende.md, "Amulet LYCAN".
#include <algorithm>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/magic.h"
#include "game/savegame.h"
#include "game/werewolf.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr bool kRun = true;

struct Sounds : AudioSink {
    std::vector<int> played;
    // NOLINTNEXTLINE(readability-function-size): the interface AudioSink sets the parameters
    void play_sound(int32_t, int32_t, int32_t number, bool, bool, const Vec3&) override { played.push_back(number); }
    int64_t count(int number) const { return std::count(played.begin(), played.end(), number); }
};

struct Den {
    GameData data;
    GameDatabase db;
    ItemSystem items;
    Sounds sounds;
    GameSession s;

    explicit Den(const std::string& game_dir)
        : data(game_dir), db(load_game_database(data)), items(db, load_items_data(data)), s(data, sinks()) {
        items.new_game();
        s.start_in("gno/boilarea", -1, 2);
    }
    GameSession::Sinks sinks() {
        GameSession::Sinks k;
        k.items = &items;
        k.audio = &sounds;
        return k;
    }
    const Actor& david() const { return *s.primary_actor(); }
    Actor& hero() { return *s.actor_mut(david().handle); }
    werewolf::Phase phase() const { return werewolf::phase(s, david()); }
    int stat(uint32_t offset) const { return s.vars().object_field(david().handle, GameVars::kCharacterStats, offset); }
    int32_t wear_amulet() {
        const int32_t uid = items.give("david", ItemSystem::kLycanAmulet);
        check(items.use(s, david().handle, uid), "the amulet goes on");
        return uid;
    }
    void run_until(werewolf::Phase p, int limit = 400) {
        for (int i = 0; i < limit && phase() != p; ++i) s.tick();
        check(phase() == p, "phase reached");
    }
    ItemInstance& item(int32_t uid) { return *items.state().find(uid); }
};

bool starts(const std::string& s, const std::string& with) {
    return s.compare(0, with.size(), with) == 0;
}

}  // namespace

SILVER_TEST_DATA(werewolf_there_and_back) {
    Den w(game_dir);
    const int level = w.stat(4);
    const std::string own = w.s.model_of(w.david());
    w.wear_amulet();

    w.s.tick();
    check(w.phase() == werewolf::Phase::Changing && w.david().anim == "chars/anims/revbirth.anm", "first he vanishes");
    check(w.sounds.count(0xf3) == 1 && w.s.model_of(w.david()) == own, "with a sound, still in his own shape");
    const auto& fx = w.s.magic().effects();
    check(std::any_of(fx.begin(), fx.end(), [](const Effect& e) { return e.emitter.name == "PANTOSMOKE"; }), "smoke");
    const Vec3 at = w.david().position;
    w.s.submit(Command::move_to(at + Vec3{200, 0, 0}, kRun));
    w.s.tick();
    check(w.david().path.empty() && w.phase() == werewolf::Phase::Changing, "he obeys nobody meanwhile");

    w.run_until(werewolf::Phase::WolfRises);
    check(w.david().anim == "chars/werewolf/tarasumn.anm", "then the wolf rises");
    w.run_until(werewolf::Phase::Wolf);
    w.s.tick();
    check(w.s.model_of(w.david()) == "chars/werewolf/werewolf.chr" && starts(w.david().anim, "chars/werewolf/"),
          "a werewolf with his own animations");
    check(ItemSystem::hero_key(w.david()) == "david" && !w.items.hero_items("david").empty(), "he keeps his items");
    check(w.stat(4) == level + 2 && w.david().hp == w.david().hp_max, "two levels more, in full health");
}

SILVER_TEST_DATA(werewolf_turns_back) {
    Den w(game_dir);
    const int32_t apple = w.items.give("david", 40);
    const int level = w.stat(4), favourite = w.stat(216);
    const std::string own = w.s.model_of(w.david());
    const int32_t amulet = w.wear_amulet();
    w.run_until(werewolf::Phase::Wolf);

    w.hero().hp = 5;
    w.items.use(w.s, w.david().handle, apple);
    check(w.david().hp > 5 && w.sounds.count(0x58) == 1 && !w.david().one_shot, "he eats without an animation");
    w.s.submit(Command::act(Command::Action::Slash));
    w.s.tick();
    check(w.david().one_shot && starts(w.david().anim, "chars/werewolf/"), "he strikes with his own attack");

    w.item(amulet).charge = 1;
    w.run_until(werewolf::Phase::Reverting);
    check(w.david().anim == "chars/werewolf/werrbth.anm" && w.sounds.count(0xf8) == 1, "the wolf vanishes");
    w.run_until(werewolf::Phase::HumanRises);
    check(w.david().anim == "chars/anims/birth.anm" && w.s.model_of(w.david()) == own, "David rises");
    w.run_until(werewolf::Phase::Human);
    check(w.stat(4) == level && w.stat(216) == favourite && !w.david().look, "level and favourite weapon as before");
}

SILVER_TEST_DATA(werewolf_survives_saving) {
    // Saved in every phase, the loaded game goes on exactly like the first one.
    const werewolf::Phase phases[] = {werewolf::Phase::Changing, werewolf::Phase::WolfRises, werewolf::Phase::Wolf,
                                      werewolf::Phase::Reverting, werewolf::Phase::HumanRises};
    Den a(game_dir), b(game_dir);
    const int level = a.stat(4);
    const int32_t amulet = a.wear_amulet();
    for (const werewolf::Phase p : phases) {
        if (p == werewolf::Phase::Reverting) a.item(amulet).charge = 1;
        a.run_until(p);
        const std::vector<uint8_t> state = save_session(a.s);
        load_session(b.s, {state.data(), state.size()});
        check(b.phase() == p && b.s.model_of(b.david()) == a.s.model_of(a.david()), "same shape after loading");
        for (int i = 0; i < 20; ++i) a.s.tick(), b.s.tick();
        check(a.s.state_hash() == b.s.state_hash() && a.david().anim == b.david().anim, "and the same course");
    }
    b.run_until(werewolf::Phase::Human);
    check(b.stat(4) == level && !b.david().look && b.david().anim == b.david().stand_anim, "the loaded one turns back");
}

SILVER_TEST_DATA(werewolf_interrupted) {
    Den w(game_dir);
    const int level = w.stat(4);
    w.wear_amulet();
    w.s.tick();
    w.hero().anim = "chars/anims/walk.anm";  // a hit or a script takes his animation away
    w.s.tick();
    check(w.phase() == werewolf::Phase::Wolf && w.david().look && w.stat(4) == level + 2, "straight to the wolf");
    w.items.hero_falls(w.s, w.hero());
    check(w.phase() == werewolf::Phase::Human && !w.david().look && w.stat(4) == level, "he falls as a human");
    check(!w.items.transformed("david"), "without the amulet");
}

SILVER_TEST_DATA(items_charge_by_record) {
    Den w(game_dir);
    struct Case {
        int type, fill, drain;  // ticks for a full charge, drain 0: not while worn
    };
    const Case cases[] = {{73, 3900, 0},     {74, 4800, 0},    {75, 4800, 0},
                          {76, 10800, 2500}, {77, 3600, 5000}, {78, 10800, 2500}};
    for (const Case& c : cases) {
        const int32_t uid = w.items.give("david", c.type);
        w.item(uid).charge = 50;
        for (int i = 0; i < c.fill / 10; ++i) w.s.tick();
        check(w.item(uid).charge >= 59 && w.item(uid).charge <= 61, "a tenth of the charge back");
        check(w.items.equip("david", uid), "even half full it can be put on");
        const int before = w.item(uid).charge;
        for (int i = 0; i < 500; ++i) w.s.tick();
        check(c.drain ? w.item(uid).charge < before : w.item(uid).charge > before, "only rings drain while worn");
        w.item(uid).charge = 1;
        for (int i = 0; i < 60; ++i) w.s.tick();
        check(w.item(uid).equipped == (c.drain == 0), "an empty ring comes off");
        w.items.unequip(uid);
    }
}

SILVER_TEST_DATA(items_charged_again) {
    Den w(game_dir);
    const int32_t amulet = w.items.give("david", ItemSystem::kLycanAmulet);
    w.item(amulet).charge = 99;
    w.items.state().picked_up = -1;
    check(!w.items.use(w.s, w.david().handle, amulet), "not quite full: refused");
    for (int i = 0; i < 181 && w.item(amulet).charge < 100; ++i) w.s.tick();
    check(w.item(amulet).charge == 100 && w.sounds.count(0xb8) == 1, "full again with a sound");
    check(w.items.state().picked_up == ItemSystem::kLycanAmulet, "and its picture at the top right");
    for (int i = 0; i < 400; ++i) w.s.tick();
    check(w.sounds.count(0xb8) == 1 && w.items.state().picked_up < 0, "once, for 80 ticks");
}

#include "game/werewolf.h"

#include "core/log.h"
#include "game/animation_set.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"

namespace silver::game::werewolf {

namespace {

// Slots of the movement table: "revbirth" and "birth", the wolf has werrbth and tarasumn there.
constexpr size_t kSlotVanish = 143, kSlotRise = 140;
constexpr int kSoundStart = 0xf3, kSoundEnd = 0xf8;
constexpr bool kLoop = false, kPlaced = true;  // of play_sound
constexpr int kSmokeTicks = 120;
constexpr int kExtraLevels = 2;

// Fields of character_stats_p. The first three belong to the original, the others are ours and lie behind its 0x120
// bytes (the original keeps the two favourites in another block of the figure, +0x138 and +0x13c).
constexpr uint32_t kLevel = 4, kFavouriteClass = 216, kFavouriteItem = 220;
constexpr uint32_t kPhase = 0x1000, kShape = 0x1004, kHumanLevel = 0x1008, kWolfLevel = 0x100c, kKeptClass = 0x1010,
                   kKeptItem = 0x1014;
// Favourite class "bare hands" without a favourite item: the strong shares of the bare hand formula (0x4967e0).
constexpr int32_t kBareHands = 0x10000, kNoItem = -1;

int32_t get(const GameSession& s, const Actor& a, uint32_t offset) {
    return s.vars().object_field(a.handle, GameVars::kCharacterStats, offset);
}

void put(GameSession& s, const Actor& a, uint32_t offset, int32_t value) {
    s.vars().set_object_field(a.handle, GameVars::kCharacterStats, offset, value);
}

void set_phase(GameSession& s, const Actor& a, Phase p) {
    put(s, a, kPhase, int32_t(p));
}

const AnimationSet* shape_set(GameSession& s, int32_t shape) {
    const GameDatabase* db = s.characters().database();
    if (!db || shape == 0) return nullptr;
    for (const CharacterInfo& c : db->characters)
        if (c.handle == shape) return &s.characters().get(c.name);
    return nullptr;
}

const AnimInfo* slot_anim(GameSession& s, const Actor& a, size_t slot) {
    const CharacterInfo* info = a.body() ? a.body()->info : nullptr;
    if (!info || slot >= info->anims.move.size() || info->anims.move[slot].file.empty()) return nullptr;
    return s.characters().anim_file(info->anims.move[slot].file);
}

void stand(Actor& a) {
    a.one_shot = a.hold = false;
    a.anim = a.look ? a.look->stand : a.stand_anim;
    a.anim_frames = a.look ? a.look->stand_frames : a.stand_frames;
    a.frame = 0;
    a.state = ActorState::Standing;
}

void play(GameSession& s, Actor& a, size_t slot) {
    a.path.clear();
    a.path_index = 0;
    a.pending_exit = a.pending_unlock = -1;
    if (const AnimInfo* info = slot_anim(s, a, slot)) s.play_once(a, *info);
}

void vanish(GameSession& s, Actor& a, int sound) {
    play(s, a, kSlotVanish);
    s.magic().play_3d_fx("PANTOSMOKE", {a.position}, {0, 1, 0}, kSmokeTicks);
    s.audio_sink().play_sound(0, 0, sound, kLoop, kPlaced, a.position);
}

void set_level(GameSession& s, const Actor& a, int level) {
    if (s.combat()) s.combat()->set_level(a.handle, level);
}

void become_wolf(GameSession& s, Actor& a) {
    a.look = shape_set(s, get(s, a, kShape));
    put(s, a, kHumanLevel, get(s, a, kLevel));
    set_level(s, a, get(s, a, kLevel) + kExtraLevels);
    put(s, a, kWolfLevel, get(s, a, kLevel));
    put(s, a, kKeptClass, get(s, a, kFavouriteClass));
    put(s, a, kKeptItem, get(s, a, kFavouriteItem));
    put(s, a, kFavouriteClass, kBareHands);
    put(s, a, kFavouriteItem, kNoItem);
    stand(a);
}

void become_human(GameSession& s, Actor& a) {
    a.look = nullptr;
    // The original takes two levels off again and so loses one from level 15 on (the limit is 16). Here the former
    // level comes back, unless a script has set another one meanwhile.
    if (get(s, a, kLevel) == get(s, a, kWolfLevel)) set_level(s, a, get(s, a, kHumanLevel));
    put(s, a, kFavouriteClass, get(s, a, kKeptClass));
    put(s, a, kFavouriteItem, get(s, a, kKeptItem));
    stand(a);
}

enum class Pace { Animated, Direct };

// The step after the present animation, with the next one or straight on.
void advance(GameSession& s, Actor& a, Pace pace) {
    switch (phase(s, a)) {
        case Phase::Changing:
            become_wolf(s, a);
            set_phase(s, a, Phase::WolfRises);
            if (pace == Pace::Animated) play(s, a, kSlotRise);
            break;
        case Phase::WolfRises:
            set_phase(s, a, Phase::Wolf);
            break;
        case Phase::Reverting:
            become_human(s, a);
            set_phase(s, a, Phase::HumanRises);
            if (pace == Pace::Animated) play(s, a, kSlotRise);
            break;
        case Phase::HumanRises:
            set_phase(s, a, Phase::Human);
            break;
        case Phase::Human:
        case Phase::Wolf:
            break;
    }
}

void finish(GameSession& s, Actor& a) {
    while (changing(s, a)) advance(s, a, Pace::Direct);
}

bool plays(GameSession& s, const Actor& a, size_t slot) {
    const AnimInfo* info = slot_anim(s, a, slot);
    return info && a.one_shot && a.anim == info->path;
}

bool fighting(const GameSession& s, const Actor& a) {
    const Fighter* f = s.combat() ? s.combat()->fighter(a.handle) : nullptr;
    return f && f->phase != silver::game::Phase::Idle;
}

void start(GameSession& s, Actor& a, Phase first, int sound) {
    set_phase(s, a, first);
    log_line("Takt %lld: %s %s", (long long)s.ticks(), a.id.c_str(),
             first == Phase::Changing ? "becomes a werewolf" : "turns back");
    // A cutscene or dialog moves the figures itself: there the change happens without animations (own rule).
    if (s.enemies_paused())
        finish(s, a);
    else
        vanish(s, a, sound);
}

}  // namespace

Phase phase(const GameSession& s, const Actor& hero) {
    return Phase(get(s, hero, kPhase));
}

bool changing(const GameSession& s, const Actor& hero) {
    const Phase p = phase(s, hero);
    return p != Phase::Human && p != Phase::Wolf;
}

void tick(GameSession& s, Actor& hero, bool worn, int32_t shape) {
    const Phase p = phase(s, hero);
    if (changing(s, hero)) {
        const bool vanishing = p == Phase::Changing || p == Phase::Reverting;
        if (!s.enemies_paused() && plays(s, hero, vanishing ? kSlotVanish : kSlotRise)) return;
        // A hit or a script has put another animation in its place: the original then goes straight to the end
        // (+0x128).
        const bool interrupted = s.enemies_paused() || hero.one_shot || hero.moving();
        if (interrupted)
            finish(s, hero);
        else
            advance(s, hero, Pace::Animated);
        return;
    }
    if (worn == (p == Phase::Wolf) || hero.dead || fighting(s, hero)) return;
    if (worn && !shape_set(s, shape)) return;
    if (worn) put(s, hero, kShape, shape);
    if (worn)
        start(s, hero, Phase::Changing, kSoundStart);
    else
        start(s, hero, Phase::Reverting, kSoundEnd);
}

void end(GameSession& s, Actor& hero) {
    const Phase p = phase(s, hero);
    if (p == Phase::Wolf || p == Phase::WolfRises || p == Phase::Reverting) become_human(s, hero);
    if (p != Phase::Human) set_phase(s, hero, Phase::Human);
}

void restore(GameSession& s, Actor& hero) {
    const Phase p = phase(s, hero);
    const bool wolf = p == Phase::Wolf || p == Phase::WolfRises || p == Phase::Reverting;
    hero.look = wolf ? shape_set(s, get(s, hero, kShape)) : nullptr;
}

}  // namespace silver::game::werewolf

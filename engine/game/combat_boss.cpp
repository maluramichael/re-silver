// Endgegner (docs/module-kampf.md, "Endkämpfe", Karten 3293 und 3479). In der Original-Exe hat jeder eine eigene
// KI-Funktion (Tabelle 0x6b6e50, Index = erster Wert des KI-Teils in chartemp.sct, EnemyType::ai_kind). Sie ist das
// Modul 2 der Figur: fn_1(x, 4) hält es an, fn_2 gibt es frei, und die Raumskripte warten danach auf das
// Eingabesystem 1, das die KI nach ihrem Auftritt setzt. Hier ist jeder Auftritt eine Liste von Schritten.
//   19 apocalypse (0x4556e0): Flug über die Punkte 0x6b8040, Landung, resume_conversation, nach dem Dialog
//      set_input_system(1), Flug 0x6b8178 und 0x6b82fc, Bodenkampf. Beim ersten Tod (Rückruf 0x456b60) 1
//      Lebenspunkt: Todesbild, Flug nach 0x6b82d8, 90 Takte, dann weiter; erst der zweite Tod zählt.
//   6 angus/fangus (0x454960, per 83 in winter/icecave4): er geht zum Ziel des Skripts (Zustand 1), brüllt dort
//      (Zustand 2, Animation 57) und kämpft dann (3). Bis dahin trifft ihn nichts.
//   11 Eisdrache fbludraco (0x4589c0, per 83 in winter/palace33): 101 Takte, Aufstehen und Eisatem (Animationen 34
//      und 33), 200 Takte vor den Helden, dann Kampf (Zustand 4, darauf wartet das Raumskript). Tot spielt er sein
//      Todesbild und verlässt den Raum (Zustände 0x18 bis 0x1a), darauf wartet das Skript auch.
//   16 dragade (0x4533a0): 1200 über seinem Platz, 600 Takte je 2 herab, Landung, Eingabe 2, Feuer, Abheben,
//      Feueratem auf fjag, Eingabe 1.
// Die Luftangriffe von apocalypse führt combat_apoc.cpp, den Kampf von dragade combat_dragade.cpp. Nicht gebaut: die
// eigenen Angriffe und der Tod von angus (er bewacht in der Exe die Tür, 0x455590, Todesrückruf 0x4555e0). Den
// Kampf des Eisdrachen führt combat_drake.cpp.
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"

namespace silver::game {

struct BossStep {
    enum Op : uint8_t {
        State,   // a: Zustand wie in der Exe (get_char_state_value)
        Anim,    // a: Platz der Bewegungsanimation, einmal
        Look,    // a: 1 = Stehen ist das Flugbild apocfly, 0 = wieder normal
        Fly,     // gerade Linie nach p, 32 je Takt (Tempo der Flugbahnen, Einheit vermutet)
        Rise,    // a: sofort so viel höher
        Sink,    // a Takte lang je 2 tiefer
        Wait,    // a Takte
        Walked,  // bis der Gehbefehl des Skripts zu Ende ist
        Resume,  // resume_conversation
        Talked,  // bis kein Dialog läuft
        Input,   // a: set_input_system
        Breath,  // a: Platz; bei Bild 32 stirbt fjag (Geschoss 0x2d)
        Freeze,  // der nächste Gefährte vereist
        End,     // a: 1 = dragade, combat_dragade.cpp führt ihn weiter
    };
    Op op;
    int32_t a = 0;
    Vec3 p{};
};

namespace {

constexpr int kAiIceDragon = 11;
constexpr int kAiDragade = 16;
constexpr int kAiApocalypse = 19;
constexpr float kFlySpeed = 32;
constexpr int32_t kFjag = 0x2f0000;  // Figurnummer des Opfers in spires/window
// Plätze in den Figurenskripten (belegt an den Daten: drtofly/apctofly, drland/apotolnd, dracfire/apofair, drfirair).
constexpr int kAnimDie = 38, kAnimTakeOff = 57, kAnimLand = 58, kAnimFire = 59, kAnimAirFire = 131;
constexpr int kAnimRoar = 57;  // angus

using S = BossStep;

const S kApocalypseEntry[] = {
    {S::Look, 1},
    {S::Anim, kAnimTakeOff},
    {S::Fly, 0, {60, 1912, 7017}},
    {S::Fly, 0, {-672, 1141, 2400}},
    {S::Fly, 0, {-2571, 556, -1440}},
    {S::Fly, 0, {-3072, 472, -2697}},
    {S::Fly, 0, {-3438, 376, -3930}},
    {S::Fly, 0, {-2868, 358, -4668}},
    {S::Fly, 0, {-1947, 300, -4392}},
    {S::Fly, 0, {-1587, 444, -3609}},
    {S::Anim, kAnimLand},
    {S::Look, 0},
    {S::Resume},
    {S::Talked},
    {S::Input, 1},
    {S::Look, 1},
    {S::Anim, kAnimTakeOff},
    {S::Fly, 0, {-786, 423, -2532}},
    {S::Fly, 0, {-303, -414, -762}},
    {S::Fly, 0, {-36, 579, 1392}},
    {S::Fly, 0, {180, 1470, 3177}},
    {S::Fly, 0, {282, 2184, 5379}},
    {S::Fly, 0, {-402, 843, 3144}},
    {S::Fly, 0, {126, 90, 1741}},
    {S::Anim, kAnimLand},
    {S::Look, 0},
    {S::End},
};

const S kApocalypseSecondLife[] = {
    {S::Wait, 2},
    {S::Anim, kAnimDie},
    {S::Look, 1},
    {S::Anim, kAnimTakeOff},
    {S::Fly, 0, {101, 100, 113}},
    {S::Wait, 90},
    {S::End},  // er bleibt in der Luft und schießt (combat_apoc.cpp)
};

const S kDragadeEntry[] = {
    {S::Rise, 1200},      {S::State, 1},
    {S::Sink, 600},       {S::State, 2},
    {S::Anim, kAnimLand}, {S::State, 6},
    {S::Talked},          {S::Input, 2},
    {S::State, 3},        {S::Anim, kAnimFire},
    {S::State, 4},        {S::Anim, kAnimTakeOff},
    {S::State, 7},        {S::Breath, kAnimAirFire},
    {S::State, 8},        {S::Input, 1},
    {S::End, 1},
};

const S kIceDragonEntry[] = {
    {S::State, 1}, {S::Wait, 101}, {S::State, 2}, {S::Anim, 34},  {S::Anim, 33}, {S::State, 3}, {S::Wait, 70},
    {S::Freeze},   {S::Wait, 20},  {S::Freeze},   {S::Wait, 110}, {S::State, 4}, {S::End},
};

const S kAngusEntry[] = {
    {S::State, 1}, {S::Walked}, {S::State, 2}, {S::Anim, kAnimRoar}, {S::State, 3}, {S::End},
};

}  // namespace

// 83(Figur, 6): der Auftritt beginnt, ohne den laufenden Gehbefehl abzubrechen.
void CombatSystem::angus_start(Fighter& f, Actor& a) {
    f.ai = false;
    f.alarmed = false;
    boss_ = {a.handle, kAngusEntry, -1, 1};
}

void CombatSystem::ice_dragon_start(Fighter& f, Actor& a) {
    f.behaviour = kAiIceDragon;
    boss_start(f, a, kIceDragonEntry);
    drake_bind(a);
}

void CombatSystem::ice_dragon_tick() {
    for (const auto& kv : fighters_)
        if (kv.second.behaviour == kAiIceDragon && kv.second.phase == Phase::Dead)
            if (Actor* a = actor(kv.first)) a->gone = true;
}

// 133 (0x4c97e0, Aufgabe 0x4c9c10), die Skripte rufen es nach dem Tod eines Endgegners: alle 10 Takte stirbt ein
// lebender Gegner im Zustand 13 (object_p + 20). Der Anfangszustand steht in chartemp.sct Wort 1, bei Fliegenden 16:
// sie bleiben leben. Die Aufgabe endet 600 Takte, nachdem kein Gegner mehr lebt.
void CombatSystem::sweep_tick() {
    if (!sweep_) return;
    bool others = false;
    for (auto& kv : fighters_) {
        Actor* a = actor(kv.first);
        if (!a || a->dead || a->gone || !a->prefix('f')) continue;
        sweep_ = kSweepIdle;
        const EnemyType* e = db_ && kv.second.enemy_type >= 0 ? db_->enemy(kv.second.enemy_type) : nullptr;
        // Ohne Gegnertyp (mit 147 angelegt) steht die Figur.
        if (e && e->kind != kStandingState) {
            others = true;
            continue;
        }
        if (--sweep_wait_ <= 0) {
            sweep_wait_ = kSweepTicks;
            kill(kv.second, *a);
        }
        return;
    }
    if (!others) --sweep_, sweep_wait_ = kSweepTicks;
}

int CombatSystem::boss_kind(const Fighter& f) const {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    return e && (e->ai_kind == kAiApocalypse || e->ai_kind == kAiDragade) ? e->ai_kind : 0;
}

void CombatSystem::boss_start(Fighter& f, Actor& a, const BossStep* steps) {
    f.ai = false;
    f.alarmed = false;
    f.forced = f.target = 0;
    f.phase = Phase::Idle;
    a.engaged = 0;
    a.path.clear();
    a.path_index = 0;
    boss_ = {a.handle, steps, -1, 0};
}

bool CombatSystem::boss_released(Fighter& f, Actor& a) {
    const int kind = boss_kind(f);
    if (!kind || a.dead) return false;
    if (boss_.handle != a.handle) {
        if (f.ai || dragade_.handle == a.handle) return false;  // schon frei: kein zweiter Auftritt
        boss_start(f, a, kind == kAiApocalypse ? kApocalypseEntry : kDragadeEntry);
    }
    return true;
}

bool CombatSystem::boss_survives(Fighter& f, Actor& a) {
    if (boss_kind(f) != kAiApocalypse || f.second_life) return false;
    f.second_life = true;
    set_hp(a, 1);
    boss_start(f, a, kApocalypseSecondLife);
    log_line("Takt %lld: %s steht noch einmal auf", (long long)s_->tick_, a.id.c_str());
    return true;
}

// 101 get_char_state_value(Figur, 2) liest den Zustand der KI (Exe 0x451850: Block 2 zu 0xb0 Byte, Wert 0x4c, das ist
// das Zustandswort der Endgegner). spires/window wartet auf Zustand 4 von dragade.
bool CombatSystem::boss_state(const Fighter& f, const Actor& a, int32_t& state) const {
    if (shaman_.handle == a.handle) {
        state = shaman_.state;
        return true;
    }
    if (firel_.handle == a.handle) {
        state = firel_.state;
        return true;
    }
    if (tarra_.handle == a.handle) {
        state = tarra_.state;
        return true;
    }
    if (plague_.handle == a.handle) {
        state = plague_.state;
        return true;
    }
    if (apoc_.handle == a.handle && boss_.handle != a.handle) {
        state = apoc_.state;
        return true;
    }
    if (rend_.handle == a.handle) {
        state = rend_.state;
        return true;
    }
    if (boss_.handle == a.handle) {
        state = boss_.state;
        return true;
    }
    if (f.behaviour == kAiIceDragon) {
        state = drake_.handle == a.handle ? drake_.state : 0;
        return true;
    }
    if (dragade_.handle == a.handle) {
        state = dragade_.state;
        return true;
    }
    if (impboss_.handle == a.handle) {
        state = impboss_.state;
        return true;
    }
    if (boss_kind(f) != kAiDragade) return false;
    state = f.ai ? 5 : 0;
    return true;
}

void CombatSystem::boss_tick() {
    // Kein Teil des Spielstands: can_save lehnt ab, solange ein Auftritt läuft.
    Fighter* f = boss_.handle ? get(boss_.handle) : nullptr;
    Actor* a = boss_.handle ? actor(boss_.handle) : nullptr;
    if (!f || !a || a->dead) {
        boss_ = {};
        return;
    }
    const AnimInfo* anim = nullptr;
    auto play = [&](int slot) {
        const AnimEntry* e = move_entry(*f, slot);
        anim = e ? s_->chars_.anim_file(e->file) : nullptr;
        if (!anim) return false;
        a->anim = anim->path;
        a->anim_frames = anim->frames ? anim->frames : 1;
        a->frame = 0;
        a->one_shot = true;
        a->hold = false;
        return true;
    };
    for (;;) {
        const BossStep& st = *boss_.step;
        const bool first = boss_.since < 0;
        if (first) boss_.since = s_->tick_;
        const int64_t elapsed = s_->tick_ - boss_.since;
        bool done = true;
        switch (st.op) {
            case S::State:
                boss_.state = st.a;
                break;
            case S::Anim:
            case S::Breath:
                if (first)
                    done = !play(st.a);
                else
                    done = !a->one_shot;
                if (st.op == S::Breath && !first && (done || a->frame >= std::min(32.0f, float(a->anim_frames) - 1))) {
                    for (const auto& kv : s_->actors_)
                        if (kv.second.handle_id == kFjag && !kv.second.dead) {
                            DamageInfo d;
                            d.source = a->handle;
                            d.amount = 100000;
                            take_damage(kv.first, d);
                        }
                }
                break;
            case S::Look: {
                const AnimInfo* fly = st.a && a->set ? s_->chars_.anim(a->set->folder, "apocfly") : nullptr;
                if (fly)
                    a->stand_anim = fly->path, a->stand_frames = fly->frames;
                else if (a->set)
                    a->stand_anim = a->set->stand, a->stand_frames = a->set->stand_frames;
                break;
            }
            case S::Fly: {
                const Vec3 d = st.p - a->position;
                const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                if (len > 0.5f) face(*a, st.p);
                done = len <= kFlySpeed;
                a->position = done ? st.p : a->position + d * (kFlySpeed / len);
                // Ein Schritt je Takt, auch beim Ankommen.
                if (done) {
                    ++boss_.step, boss_.since = -1;
                    return;
                }
                break;
            }
            case S::Rise:
                a->position.y += float(st.a);
                break;
            case S::Sink:
                if (!first) a->position.y -= 2;
                done = elapsed >= st.a;
                break;
            case S::Wait:
                done = elapsed >= st.a;
                break;
            case S::Walked:
                done = !a->moving();
                break;
            case S::Resume:
                s_->dialog_->resume();
                break;
            case S::Talked:
                done = !s_->dialog_->active();
                break;
            case S::Input:
                s_->input_system_ = st.a;
                break;
            case S::Freeze:
                freeze_companion();
                break;
            case S::End:
                f->alarmed = true;
                if (f->behaviour == kAiIceDragon)
                    drake_.state = 4, drake_.count = 0;  // eigene KI ab hier
                else if (boss_kind(*f) == kAiApocalypse)
                    apoc_start(*f, *a, f->second_life);
                else if (st.a == 1)
                    dragade_start(*f, *a);  // End mit 1: combat_dragade.cpp führt ihn weiter
                else
                    f->ai = true;
                log_line("Takt %lld: Auftritt des Endgegners vorbei", (long long)s_->tick_);
                boss_ = {};
                return;
        }
        if (!done) return;
        ++boss_.step;
        boss_.since = -1;
    }
}

}  // namespace silver::game

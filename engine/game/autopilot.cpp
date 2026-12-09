#include "game/autopilot.h"

#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/story.h"

namespace silver::game {

void Autopilot::step(GameSession& s) {
    if (auto_movies && !s.story().movie().empty()) {
        movies.push_back(s.story().movie());
        s.finish_movie();
    }
    const DialogRunner& d = s.dialog();
    if (d.serial() != serial_)
        serial_ = d.serial(), same_ = 0;
    else
        ++same_;
    switch (d.phase()) {
        case DialogPhase::Line:
            if (same_ > 40) s.submit(Command::simple(Command::Kind::DialogNext)), same_ = 0;
            break;
        case DialogPhase::Question:
            if (same_ > 5) s.submit(Command::dialog_answer(yes)), same_ = 0;
            break;
        case DialogPhase::ChooseHeroes:
            if (same_ > 5) s.submit(Command::dialog_heroes(d.hero_candidates())), same_ = 0;
            break;
        case DialogPhase::Trade:
            if (same_ > 5) s.submit(Command::simple(Command::Kind::DialogClose)), same_ = 0;
            break;
        default:
            break;
    }
    ++n;
    if (zones && n % 100 == 50 && !d.active() && s.has_room())
        for (const RoomZone& z : s.room().zones) s.story().click_zone(z.type);
    if (kill && n > 100)
        for (const auto& kv : s.actors())
            if (kv.second.enemy) s.actor_mut(kv.first)->gone = true;
    if (heal && s.combat())
        for (const PartyMember& m : s.party())
            if (const Actor* a = s.actor(m.handle))
                if (!a->dead && a->hp < a->hp_max) s.combat()->heal(m.handle, a->hp_max);
    if (fight && s.combat() && s.input_system() == 1 && !d.blocks_input() && !dodge_swing(s) && n % 4 == 0)
        if (const Actor* h = s.primary_actor())
            if (const int32_t foe = s.combat()->nearest_hostile(h->handle, 100000, 0, true))
                s.submit(Command::act(Command::Action::Slash, foe));
}

namespace {
constexpr float kRange = 350;   // Mitte zu Mitte: weiter holt kein Nahkämpfer aus
constexpr int kLead = 4;        // Takte vor dem Treffer, so viele braucht der Befehl bis in die Ausweichanimation
constexpr int kMaxDefend = 80;  // Takte Abwehr am Stück, dann schlägt der Held eine Weile zu
constexpr int kGrace = 90;

// true: ein Gegner in Reichweite holt aus. Dann schlägt der Held nicht zu (ein Hieb legte ihn für sein ganzes Ausholen
// fest, der Treffer träfe ihn) und weicht aus, sobald der Treffer bevorsteht.
bool defend(GameSession& s) {
    const CombatSystem* cs = s.combat();
    const Actor* h = s.primary_actor();
    const Fighter* hf = cs && h ? cs->fighter(h->handle) : nullptr;
    if (!hf || h->dead || !cs->can_dodge(h->handle)) return false;
    if (hf->phase == Phase::Dodge) return true;  // das Ausweichen läuft: zählt zur Abwehr am Stück
    if (hf->phase != Phase::Idle && hf->phase != Phase::Shield) return false;
    for (const Actor* foe : s.foes()) {
        const Fighter* f = cs->fighter(foe->handle);
        if (!f || f->phase != Phase::Attack || f->hit_done) continue;
        const float dx = foe->position.x - h->position.x, dz = foe->position.z - h->position.z;
        const int64_t left = f->phase_start + f->hit_frame - s.ticks();
        if (dx * dx + dz * dz > kRange * kRange || left < 0) continue;
        if (left <= kLead) s.submit(Command::act(Command::Action::Dodge));
        return true;
    }
    return false;
}
}  // namespace

// Wer nur abwehrt, gewinnt nie: zwei Imps holen abwechselnd aus, ohne dass je eine Pause bliebe, und Fledermäuse im
// Takt der Ausweichanimation. Nach kMaxDefend Takten Abwehr am Stück schlägt der Held kGrace Takte lang zu.
bool Autopilot::dodge_swing(GameSession& s) {
    const int64_t now = s.ticks();
    if (now < grace_until_ || !defend(s)) {
        defend_since_ = -1;
        return false;
    }
    if (defend_since_ < 0) defend_since_ = now;
    if (now - defend_since_ <= kMaxDefend) return true;
    defend_since_ = -1;
    grace_until_ = now + kGrace;
    return false;
}

}  // namespace silver::game

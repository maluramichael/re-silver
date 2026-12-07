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
    if (fight && s.combat() && s.input_system() == 1 && !d.blocks_input() && n % 4 == 0)
        if (const Actor* h = s.primary_actor())
            if (const int32_t foe = s.combat()->nearest_hostile(h->handle, 100000, 0, true))
                s.submit(Command::act(Command::Action::Slash, foe));
}

}  // namespace silver::game

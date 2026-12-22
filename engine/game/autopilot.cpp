#include "game/autopilot.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "game/story.h"

namespace silver::game {

std::string Autopilot::state() const {
    std::ostringstream o;
    o << n << ' ' << serial_ << ' ' << same_ << ' ' << defend_since_ << ' ' << grace_until_ << ' ' << evaded_.size();
    for (const int32_t h : evaded_) o << ' ' << h;
    return o.str();
}

void Autopilot::restore(const std::string& line) {
    std::istringstream in(line);
    size_t count = 0;
    evaded_.clear();
    in >> n >> serial_ >> same_ >> defend_since_ >> grace_until_ >> count;
    for (int32_t h = 0; count-- && in >> h;) evaded_.insert(h);
}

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
constexpr int kGrace = 90;      // höchstens so lange, bis zum Ende des ersten eigenen Hiebs
constexpr int kStalled = 600;   // Takte Abwehr ohne eigenen Hieb, dann lässt er sie eine Weile
constexpr int kNewFight = 100;  // so lange keine Abwehr: die Zählung beginnt neu

// true: ein Gegner in Reichweite holt aus. Dann schlägt der Held nicht zu (ein Hieb legte ihn für sein ganzes Ausholen
// fest, der Treffer träfe ihn) und weicht aus, sobald der Treffer bevorsteht. Von mehreren Gegnern
// zählt der, der zuerst trifft, nicht der erste der Liste. Bis dahin hebt er den Schild, wenn er einen trägt.
bool defend(GameSession& s, int32_t only) {
    const CombatSystem* cs = s.combat();
    const Actor* h = s.primary_actor();
    const Fighter* hf = cs && h ? cs->fighter(h->handle) : nullptr;
    if (!hf || h->dead || !cs->can_dodge(h->handle)) return false;
    if (hf->phase == Phase::Dodge) return true;  // das Ausweichen läuft: zählt zur Abwehr am Stück
    if (hf->phase != Phase::Idle && hf->phase != Phase::Shield) return false;
    int64_t soonest = -1;
    for (const Actor* foe : s.foes()) {
        if (only && foe->handle != only) continue;
        const Fighter* f = cs->fighter(foe->handle);
        if (!f || f->phase != Phase::Attack || f->hit_done) continue;
        const float dx = foe->position.x - h->position.x, dz = foe->position.z - h->position.z;
        const int64_t left = f->phase_start + f->hit_frame - s.ticks();
        if (dx * dx + dz * dz > kRange * kRange || left < 0) continue;
        if (soonest < 0 || left < soonest) soonest = left;
    }
    if (soonest < 0) return false;
    if (soonest <= kLead)
        s.submit(Command::act(Command::Action::Dodge));
    else if (hf->shield >= 0)
        s.submit(Command::act(Command::Action::Shield));
    return true;
}
}  // namespace

// Wer nur abwehrt, gewinnt nie: zwei Imps holen abwechselnd aus, ohne dass je eine Pause bliebe, und Fledermäuse im
// Takt der Ausweichanimation. Nach kMaxDefend Takten Abwehr am Stück schlägt der Held einmal zu (höchstens kGrace
// Takte lang) und wehrt dann wieder ab.
bool Autopilot::dodge_swing(GameSession& s, int32_t only) {
    if (sidestep(s)) return true;
    const int64_t now = s.ticks();
    // Vor der Abwehr: mitten im eigenen Hieb wehrt er nicht ab, der zählt aber.
    const Actor* h = s.primary_actor();
    const Fighter* hf = h && s.combat() ? s.combat()->fighter(h->handle) : nullptr;
    if (hf && hf->phase == Phase::Attack) {
        guard_from_ = now;
        grace_until_ = std::min(grace_until_, hf->phase_start + int64_t(hf->phase_frames));
    }
    if (now < grace_until_ || !defend(s, only)) {
        defend_since_ = -1;
        return false;
    }
    if (defend_since_ < 0) defend_since_ = now;
    // Zwei Imps holen abwechselnd aus: die Lücken sind zu kurz für kMaxDefend und fallen nie auf den Takt, an dem der
    // Fahrer angreift (8er bzw. 4er). Ohne diese Grenze schlug der Held nie mehr zu (Startwert 22).
    if (now - guard_last_ > kNewFight) guard_from_ = now;
    guard_last_ = now;
    if (now - defend_since_ <= kMaxDefend && now - guard_from_ < kStalled) return true;
    guard_from_ = now;
    defend_since_ = -1;
    grace_until_ = now + kGrace;
    return false;
}

// Ein gerader Feuerball (Dämon in gno/screen6) fliegt auf die Stelle, an der der Held beim Abschuss stand, und trifft
// den, der beim Einschlag dort steht (MagicSystem::hit, eigene Regel der Engine). Wie ein Spieler tritt der Held
// seitlich aus dem Weg, sobald er den Ball sieht, und wartet, bis er eingeschlagen ist. Verfolgende Bälle (Ziel
// gesetzt) trifft er so nicht.
bool Autopilot::sidestep(GameSession& s) {
    constexpr float kDanger = 150, kStep = 220, kWatch = 400;
    constexpr bool kRun = true;  // Seitenschritt im Lauf
    const Actor* h = s.primary_actor();
    const CombatSystem* cs = s.combat();
    const Fighter* hf = cs && h ? cs->fighter(h->handle) : nullptr;
    if (!hf || h->dead) return false;
    bool waiting = false;
    for (const Projectile& p : s.magic().projectiles()) {
        if (p.power <= 0 || p.target || p.beam) continue;
        const float dx = h->position.x - p.dest.x, dz = h->position.z - p.dest.z;
        if (dx * dx + dz * dz > kWatch * kWatch) continue;
        waiting = true;
        if (evaded_.count(p.handle) || dx * dx + dz * dz > kDanger * kDanger) continue;
        // Mitten im Hieb oder getroffen geht es nicht: im nächsten Takt wieder versuchen.
        if (hf->phase != Phase::Idle && hf->phase != Phase::Shield && hf->phase != Phase::Dodge) continue;
        const float vx = p.dest.x - p.pos.x, vz = p.dest.z - p.pos.z, len = std::sqrt(vx * vx + vz * vz);
        if (len < 1) continue;
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 to{h->position.x - vz / len * kStep * side, h->position.y,
                          h->position.z + vx / len * kStep * side};
            if (!s.room().mesh.find_path(h->position, to).found) continue;
            s.submit(Command::move_to(to, kRun));
            evaded_.insert(p.handle);
            break;
        }
    }
    return waiting;
}

}  // namespace silver::game

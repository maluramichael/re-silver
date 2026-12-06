// Auftritt der Endgegner (docs/module-kampf.md, "Endkämpfe", Karte 3293). In der Original-Exe hat jeder Endgegner eine
// eigene KI-Funktion (Tabelle 0x6b6e50, Index = erster Wert des KI-Teils in chartemp.sct, EnemyType::ai_kind). Die
// Raumskripte geben ihn mit fn_2 frei und warten danach auf das Eingabesystem 1 (palace/nether, spires/window): diesen
// Wechsel macht nicht das Skript, sondern die KI des Gegners, sobald sein Auftritt vorbei ist.
//   19 apocalypse (0x4556e0): Anflug und Landung, dann resume_conversation (Zustand 8), warten bis kein Dialog mehr
//      läuft, set_input_system(1) (Zustand 9). Bodenkampf am letzten Wegpunkt der Flugbahn 0x6b82fc.
//   16 dragade (0x4533a0): Abstieg und Brüllen, set_input_system(1) (Zustand 8).
// Nicht gebaut: die Flüge, die Angriffe aus der Luft und das zweite Leben von apocalypse (Rückruf 0x456b60).
#include "core/log.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"

namespace silver::game {

namespace {
constexpr int kAiDragade = 16;
constexpr int kAiApocalypse = 19;
const Vec3 kApocalypseGround{126, 90, 1741};  // Datenwörter bei 0x6b82fc
}  // namespace

bool CombatSystem::boss_released(const Fighter& f, Actor& a) {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    if (!e || a.dead || (e->ai_kind != kAiApocalypse && e->ai_kind != kAiDragade)) return false;
    boss_intro_ = a.handle;
    if (e->ai_kind != kAiApocalypse) return true;
    Vec3 g;
    a.position = s_->room_ && s_->room_->mesh.ground(kApocalypseGround, g) ? g : kApocalypseGround;
    a.path.clear();
    a.path_index = 0;
    if (const Actor* hero = s_->primary_actor()) face(a, hero->position);
    s_->dialog_->resume();
    return true;
}

// 101 get_char_state_value(Figur, 2) liest den Zustand der KI (Exe 0x451850: Block 2 zu 0xb0 Byte, Wert 0x4c, das ist
// das Zustandswort der Endgegner). spires/window wartet auf Zustand 4 von dragade, mitten im Abstieg; hier gilt er,
// sobald der Auftritt läuft.
bool CombatSystem::boss_state(const Fighter& f, const Actor& a, int32_t& state) const {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    if (!e || e->ai_kind != kAiDragade) return false;
    state = boss_intro_ == a.handle || f.ai ? 4 : 0;
    return true;
}

void CombatSystem::boss_tick() {
    // Während des ganzen Auftritts läuft ein Dialog, gespeichert werden kann darum nicht: kein Teil des Spielstands.
    if (!boss_intro_ || s_->dialog_->active()) return;
    if (Fighter* f = get(boss_intro_)) {
        f->ai = true;
        f->alarmed = true;
        s_->input_system_ = 1;
        log_line("Takt %lld: Auftritt des Endgegners vorbei, der Spieler führt wieder", (long long)s_->tick_);
    }
    boss_intro_ = 0;
}

}  // namespace silver::game

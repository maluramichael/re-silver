// Türregel der Ausgänge (belegt, GOG 1.23). Jeder der 8 Ausgänge eines Raums hat ein Merkerwort im Raumsatz
// (scene_info_p + 12 + 4 * Ausgang, Anfangswert aus levels.sct). Ein Ausgang führt nur mit Merker 2 und ohne 1
// (verschlossen) und 4; bei 4 geschieht beim Klick nichts (0x4aa560). Merker 2 setzt die Exe selbst, sobald
// kein vom ersten Helden erreichbarer Gegner mehr im Raum ist (0x4ab1e0(0) in der Bildschleife 0x505760, 0x4aa4b0),
// nur nicht bei Ausgängen mit Merker 16. Beim Raumwechsel (0x4fec80) und wenn ein Gegner entsteht (0x48a4e0,
// set_char_type 0x49c220) löscht sie ihn wieder (0x4ab1e0(1)): im Kampf bleibt der Raum zu.
#include "game/combat.h"
#include "game/game_session.h"
#include "game/room.h"

namespace silver::game {

int32_t GameSession::door_flags(int exit) const {
    if (!room_ || exit < 0 || exit >= GameVars::kDoorCount) return 0;
    return vars_.scene_field(room_->name, GameVars::door_field(exit));
}

std::vector<const Actor*> GameSession::foes() const {
    std::vector<const Actor*> out;
    for (const auto& kv : actors_) {
        const Actor& a = kv.second;
        if (!a.dead && !a.gone && is_foe(a)) out.push_back(&a);
    }
    return out;
}

bool GameSession::is_foe(const Actor& a) const {
    return combat_ ? combat_->list_of(a.handle) == 'f' : a.enemy;
}

// 0x4fdc50: Weg vom ersten Helden der Liste zur Figur; ohne Helden gilt jede als erreichbar. Die Exe zählt außerdem
// Gegner in Sonderzuständen immer als erreichbar (0x40000 und zwei Felder, gesetzt von einzelnen Endgegner-Auftritten
// wie 0x4534e1); das ist nicht nachgebaut.
bool GameSession::reachable_by_party(const Actor& a) const {
    const Actor* hero = party_.empty() ? nullptr : actor(party_.front().handle);
    return !hero || !room_ || room_->mesh.find_path(hero->position, a.position).found;
}

void GameSession::close_doors() {
    doors_ = DoorWatch{};
    for (int e = 0; e < GameVars::kDoorCount; ++e) {
        const int32_t f = door_flags(e);
        if (f & GameVars::kDoorOpen)
            vars_.set_scene_field(room_->name, GameVars::door_field(e), f & ~GameVars::kDoorOpen);
    }
}

// Wie die Exe: alle 32 Takte erst der Vergleich, dann ein weiterer Gegner reihum auf Erreichbarkeit.
void GameSession::update_doors() {
    if (vars_.global(GameVars::kOpenAllDoors)) return;
    if ((++doors_.frames & 31) != 0 || doors_.open) return;
    const std::vector<const Actor*> list = foes();
    if (int32_t(list.size()) == doors_.unreachable) {
        for (int e = 0; e < GameVars::kDoorCount; ++e) {
            const int32_t f = door_flags(e);
            if (!(f & GameVars::kDoorStayShut))
                vars_.set_scene_field(room_->name, GameVars::door_field(e), f | GameVars::kDoorOpen);
        }
        doors_.open = true;
    }
    if (list.empty()) {
        // Own rule: the exe keeps the count of the last round here (0x4ab2ab). If an unreachable foe was in it and the
        // last foe is dead, 0 never equals the count and the room stays shut for good.
        doors_.unreachable = 0;
        return;
    }
    if (++doors_.index >= int32_t(list.size())) doors_.index = 0, doors_.unreachable = 0;
    if (!reachable_by_party(*list[size_t(doors_.index)])) ++doors_.unreachable;
}

}  // namespace silver::game

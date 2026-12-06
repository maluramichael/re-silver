// Laufgruppen der Raumskripte (4, 45, 46, 69, 98, 99; docs/module-kampf.md, "Laufgruppen"). Gehören zu GameApiImpl.
// Belegt an der Exe (GOG 1.23): 98 (0x4b1f30) legt eine leere Liste an, 4 (0x4ad680) hängt eine Figur vorn an,
// 69 (0x4b0d60) gibt sie frei, 99 (0x4b2170) schickt alle los, 46 (0x49ccf0) zu einem Ausgang, 45 (0x4af0e0) fragt,
// ob keiner mehr läuft. Hier liegt die Liste in den Objektfeldern der Spielvariablen (Zeiger 0, den die Skripte
// nicht benutzen): Versatz 0 = Anzahl, 1 bis n = Figuren. So kommt sie ohne eigenes Feld in den Spielstand.
#include <cmath>

#include "game/game_api_impl.h"
#include "game/game_session.h"

namespace silver::game {

namespace {
constexpr int32_t kGroupBase = 0x0e000000;  // Gruppe n = kGroupBase + n: weder Datenadresse noch Funktionsverweis
constexpr uint32_t kGroupPtr = 0;
// ponytail: die Exe nimmt den Radius jeder Figur (+0x6c+0x34), hier einer für alle.
constexpr float kBodyRadius = 50.0f;
}  // namespace

// Mitglieder in der Reihenfolge der Exe: zuletzt hinzugefügt zuerst. Verschwundene Figuren fallen heraus.
std::vector<Actor*> GameApiImpl::group_members(int32_t group) {
    std::vector<Actor*> out;
    for (int32_t i = s_.vars_.object_field(group, kGroupPtr, 0); group > kGroupBase && i > 0; --i)
        if (Actor* a = actor(s_.vars_.object_field(group, kGroupPtr, uint32_t(i)))) out.push_back(a);
    return out;
}

// Die erste Figur geht zum Ziel, jede weitere zum nächsten freien Platz auf einem Ring mit Radius 2 * (r1 + r) darum.
// Frei heißt: gerade Strecke vom Ziel auf dem Laufnetz. Bei gleichen Radien ist der Winkelschritt 1 rad (Exe:
// Vollkreis durch Umfang / Durchmesser); Startrichtung +z vermutet.
void GameApiImpl::group_walk(int32_t group, const Vec3& target) {
    const NavMesh* mesh = s_.room_ && !s_.room_->mesh.empty() ? &s_.room_->mesh : nullptr;
    Vec3 center = target;
    if (mesh) mesh->ground(target, center);
    int slot = 0;
    bool first = true;
    for (Actor* a : group_members(group)) {
        Vec3 dest = center;
        while (!first && mesh && slot < 7) {
            const float angle = float(slot++);
            const Vec3 p = center + Vec3{std::sin(angle), 0, std::cos(angle)} * (4 * kBodyRadius);
            const NavPath line = mesh->find_path(center, p);
            if (line.found && line.points.size() == 2 && std::fabs(line.points.back().x - p.x) < 1 &&
                std::fabs(line.points.back().z - p.z) < 1) {
                dest = line.points.back();
                break;
            }
        }
        first = false;
        a->pending_exit = -1;
        if (!s_.walk_to(*a, dest)) s_.walk_to(*a, dest, true);
    }
}

int32_t GameApiImpl::alloc_space_in_general_heap() {
    handled(98);
    const int32_t n = s_.vars_.object_field(kGroupBase, kGroupPtr, 0) + 1;
    s_.vars_.set_object_field(kGroupBase, kGroupPtr, 0, n);
    return kGroupBase + n;
}

int32_t GameApiImpl::fn_4(int32_t group, int32_t char_ptr) {
    handled(4);
    const Actor* a = actor(char_ptr);
    if (!a || group <= kGroupBase) return 0;
    const int32_t n = s_.vars_.object_field(group, kGroupPtr, 0) + 1;
    s_.vars_.set_object_field(group, kGroupPtr, uint32_t(n), a->handle);
    s_.vars_.set_object_field(group, kGroupPtr, 0, n);
    return 0;
}

// Leere oder unbekannte Gruppe: 1 wie in der Exe (Schleife über null Mitglieder).
int32_t GameApiImpl::fn_45(int32_t group) {
    handled(45);
    for (const Actor* a : group_members(group))
        if (a->moving()) return 0;
    return 1;
}

// 46: wie 43 zu Punkt B des Türsatzes, für die ganze Gruppe.
int32_t GameApiImpl::fn_46(int32_t group, int32_t door) {
    handled(46);
    if (const RoomExit* e = s_.room_ ? s_.room_->exit(door) : nullptr) group_walk(group, e->beyond);
    return 0;
}

int32_t GameApiImpl::fn_69(int32_t group) {
    handled(69);
    if (group > kGroupBase) s_.vars_.set_object_field(group, kGroupPtr, 0, 0);
    return 0;
}

int32_t GameApiImpl::fn_99(int32_t group, int32_t position_ptr) {
    handled(99);
    Vec3 p;
    if (resolve_pos(position_ptr, p)) group_walk(group, p);
    return 0;
}

}  // namespace silver::game

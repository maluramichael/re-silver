#include "game/char_script.h"

#include <cmath>

#include "core/log.h"
#include "game/animation_set.h"
#include "game/game_session.h"
#include "script/vm.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;

// Anzahl der Operanden je Opcode, 0 bis 38 (Tabelle der Exe bei 0x6b8a00); -1 unbekannt (die Exe bricht dort mit einer
// Fehlermeldung ab, wir halten die Figur an).
const int kArgc[39] = {3, 1, 3, 2, 1, 1, 2, 0, 0, 1, 3, 2, 1, 3, 0, 0, 2, 3, 1, 0, 0, 1, 1, 0, 1, 1, 2, 0, 3, 1, 1, 3, 2, 4, 2, 0, 0, 1, 1};

float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / kPi;
}

}  // namespace

int CharScripts::argc_of(int op) const { return op >= 0 && op <= 38 ? kArgc[op] : -1; }

int CharScripts::read(const Run& r, int idx) const { return s_.vm_->read_word(r.head, idx); }

void CharScripts::start(int32_t actor, int32_t list_address, bool restart) {
    if (!s_.vm_->is_data_address(list_address)) {
        log_line("Befehlsliste für %d: Adresse %d liegt nicht im Datenbereich", int(actor), int(list_address));
        return;
    }
    auto it = runs_.find(actor);
    if (it != runs_.end() && !restart) return;  // 263: der Kopf wirkt erst am Anfang (Exe), hier: erste Liste gilt
    Run r;
    r.head = list_address;
    runs_[actor] = r;
}

std::vector<CharScripts::Entry> CharScripts::snapshot() const {
    std::vector<Entry> out;
    for (const auto& kv : runs_) {
        const Run& r = kv.second;
        out.push_back({kv.first, r.head, r.pc, r.count, r.polling, r.halted, r.bad});
    }
    return out;
}

void CharScripts::restore(const std::vector<Entry>& e) {
    runs_.clear();
    for (const Entry& x : e) {
        Run r;
        r.head = x.head, r.pc = x.pc, r.count = x.count, r.polling = x.polling, r.halted = x.halted, r.bad = x.bad;
        runs_[x.actor] = r;
    }
}

int32_t CharScripts::pc_of(int32_t actor) const {
    auto it = runs_.find(actor);
    if (it == runs_.end()) return -1;
    int n = 0;
    for (int w = 0; w < it->second.pc && n < 100000;) {
        const int a = argc_of(read(it->second, w));
        if (a < 0) break;
        w += a + 1, ++n;
    }
    return n;
}

bool CharScripts::halted(int32_t actor) const {
    auto it = runs_.find(actor);
    return it != runs_.end() && it->second.halted;
}

void CharScripts::tick() {
    for (auto it = runs_.begin(); it != runs_.end();) {
        Actor* a = s_.find(it->first);
        if (!a || a->gone) {
            it = runs_.erase(it);
            continue;
        }
        Run& r = it->second;
        // Tote, kämpfende und von anderen Skripten animierte Figuren lassen die Liste ruhen (in der Exe läuft das Modul
        // der Befehlsliste als letztes und gibt den Vortritt, wenn ein früheres Modul die Figur beansprucht).
        if (!r.halted && !r.bad && !a->dead && !a->engaged) step(r, it->first);
        ++it;
    }
}

// Eine Anweisung in einem Takt: erst Start, im nächsten Takt Abfrage bis sie fertig ist, dann weiter.
bool CharScripts::step(Run& r, int32_t handle) {
    Actor* a = s_.find(handle);
    if (!a) return false;
    const int op = read(r, r.pc);
    const int argc = argc_of(op);
    if (argc < 0) {
        log_line("Befehlsliste %d: unbekannter Opcode %d bei Wort %d, Figur bleibt stehen", int(handle), op, r.pc);
        r.bad = true;
        return false;
    }
    auto arg = [&](int i) { return read(r, r.pc + 1 + i); };
    auto advance = [&] {
        r.pc += argc + 1;
        r.polling = false;
    };
    auto walk = [&](const Vec3& p, bool straight) {
        if (!s_.walk_to(*a, p, straight)) {
            log_line("Befehlsliste %d: kein Weg zu %.0f %.0f %.0f", int(handle), p.x, p.y, p.z);
            return false;
        }
        return true;
    };
    auto play = [&](const std::string& name) {
        const AnimInfo* info = s_.chars_.anim(a->set ? a->set->folder : std::string(), name);
        if (!info) {
            log_line("Befehlsliste %d: Animation %s für %s fehlt", int(handle), name.c_str(), a->id.c_str());
            return false;
        }
        a->path.clear();
        a->path_index = 0;
        s_.set_anim(*a, info->path, info->frames, true);
        a->state = ActorState::Action;
        return true;
    };

    if (!r.polling) {  // ---- Start ----
        r.polling = true;
        switch (op) {
        case 0:
            if (!walk({float(arg(0)), float(arg(1)), float(arg(2))}, false)) advance();
            break;
        case 10:
            if (!walk({float(arg(0)), float(arg(1)), float(arg(2))}, true)) advance();
            break;
        case 13: case 17: break;  // Punkt aus dem Feld unten
        case 1: case 2: {
            Vec3 p;
            bool ok = true;
            if (op == 2) {
                p = {float(arg(0)), float(arg(1)), float(arg(2))};
            } else {
                const Actor* t = s_.vm_->is_data_address(arg(0)) ? s_.find(s_.vm_->read_word(arg(0), 0)) : nullptr;
                if (t) p = t->position;
                else ok = false;
            }
            if (ok) a->yaw = yaw_to(a->position, p, a->yaw);
            break;
        }
        case 3:
            if (!play(s_.vm_->read_string(arg(0)))) advance();
            break;
        case 5: r.count = arg(0); break;
        case 11: {
            const int lo = arg(0), hi = arg(1);
            const uint32_t h = uint32_t(s_.tick_) * 2654435761u + uint32_t(handle) * 40503u + uint32_t(r.pc) * 977u;
            r.count = hi > lo ? lo + int((h >> 8) % uint32_t(hi + 1 - lo)) : lo;
            break;
        }
        case 28:
            r.count = std::max(1, arg(1));
            if (!play(s_.vm_->read_string(arg(0)))) advance();
            break;
        case 29: {
            const Actor* t = s_.vm_->is_data_address(arg(0)) ? s_.find(s_.vm_->read_word(arg(0), 0)) : nullptr;
            if (!t || !walk(t->position, false)) advance();
            break;
        }
        case 16:
            if (s_.vm_->is_data_address(arg(0))) s_.vm_->write_word(arg(0), 0, arg(1));
            advance();
            return true;
        case 7: r.pc = 0, r.polling = false; return true;
        case 6: {  // Sprung zur Anweisung Nummer arg(0)
            int w = 0;
            for (int n = 0; n < arg(0) && n < 100000; ++n) {
                const int ar = argc_of(read(r, w));
                if (ar < 0) break;
                w += ar + 1;
            }
            r.pc = w, r.polling = false;
            return true;
        }
        case 8: r.halted = true; return true;
        default:  // ohne Wirkung (vermutet): weiterschalten
            advance();
            return true;
        }
        if (op == 13 || op == 17) {
            // Punkt aus dem Feld: Mode 0 zufällig, sonst der Reihe nach (r.count hält den letzten Index).
            const int n = std::max(1, arg(0)), mode = arg(2);
            int idx = 0;
            if (mode == 0) {
                const uint32_t h = uint32_t(s_.tick_) * 2654435761u + uint32_t(handle) * 40503u;
                idx = int((h >> 8) % uint32_t(n));
            } else {
                idx = (r.count + 1) % n;
            }
            r.count = idx;
            const int32_t pts = arg(1);
            if (s_.vm_->is_data_address(pts)) {
                const Vec3 p{float(s_.vm_->read_word(pts, idx * 3)), float(s_.vm_->read_word(pts, idx * 3 + 1)),
                             float(s_.vm_->read_word(pts, idx * 3 + 2))};
                if (!walk(p, op == 13)) advance();
            } else {
                advance();
            }
        }
        return true;
    }

    // ---- Abfrage ----
    switch (op) {
    case 0: case 10: case 13: case 17: case 29:
        if (!a->moving()) advance();
        break;
    case 1: case 2:
        advance();
        break;
    case 3:
        if (!a->one_shot) advance();
        break;
    case 4:
        if (s_.vm_->is_data_address(arg(0)) && s_.vm_->read_word(arg(0), 0) != 0) advance();
        break;
    case 5: case 11:
        if (--r.count <= 0) advance();
        break;
    case 28:
        if (!a->one_shot) {
            if (--r.count > 0) {
                const std::string name = s_.vm_->read_string(arg(0));
                if (!play(name)) advance();
            } else {
                advance();
            }
        }
        break;
    default:
        advance();
        break;
    }
    return true;
}

}  // namespace silver::game

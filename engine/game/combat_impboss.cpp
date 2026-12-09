// Der Endgegner-Imp fyimpboss in gno/libarea5 (Karte 3815, docs/module-kampf.md, "fyimpboss"). KI-Art 3, Exe-Funktion
// 0x4570e0, Zustand in KI-Block + 0x1ac, Hilfsfunktionen 0x4578b0 (Zeitlimit), 0x4578f0 (angekommen), 0x457920
// (zum Helden gehen). Er geht auf den Helden zu und schlägt mit dem Hieb 28 (yimpsmsh) zu, dessen Erdwelle (Effekt misc
// 5, damage.sct Satz 48) auf das Bild 24 folgt. Danach steht er erschöpft (Animation pfew, 150 Takte schwach gegen
// Klingen und Fäuste), stampft mit dem Hieb 29 (yimpstmp) und beginnt von vorn. Steht der Held höher als er oder gibt
// es keinen Weg, spuckt er (Animation yimpspit, Geschossart 0).
//
// Jeder Zustand der Exe ist eine Funktion von ImpBossStep, run() wählt sie wie die Sprungtabelle 0x457848 (Byte-Tabelle
// 0x457890). Die Exe würfelt in dieser Funktion nicht.
#include <algorithm>
#include <cmath>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

// Zustände der Exe (KI-Block + 0x1ac). Zustand 31 (0x457813, zurück zum Platz 0x6b8418) ist nicht gebaut: sein Auslöser
// (0x4b4920 auf dem Boden unter ihm) ist nicht gelesen.
enum : int32_t {
    kInit = 0,
    kStart = 1,
    kDecide = 2,
    kChase = 3,
    kArrive = 4,
    kGoToHero = 5,
    kWaitSmash = 6,
    kSmash = 7,
    kTired = 8,
    kWaitStomp = 9,
    kStomp = 10,
    kRecover = 11,
    kNoTarget = 12,
    kBlocked = 20,
    kWaitSpit = 21,
    kSpit = 22,
};

constexpr int32_t kAiImpBoss = 3;
// Zähler der Exe: Zeitlimit des Wegs (0x1b4), Pause nach dem Ankommen und vor dem Spucken (0x1b8), vor dem Stampfen.
constexpr int kChaseTicks = 200, kArriveTicks = 35, kSpitWaitTicks = 45, kNearTicks = 25, kTiredTicks = 150;
constexpr float kNearFactor = 3;        // näher als 3 mal die Summe der Körperradien: stampfen
constexpr float kRiseLimit = 20;        // [0x6ab0a0]: der Held steht um mehr höher
constexpr float kRingRadius = 980;      // 4b1f60 mit 490, mal 2,0 ([0x538e00])
constexpr int kRingSteps = 12;          // Schritte zu 0x1e00 von 0x16800 (1/256 Grad): 30 Grad
constexpr float kApproachShare = 0.8f;  // eigene Regel wie combat_ai.cpp: bis 80 Prozent der Reichweite
constexpr float kDefaultRadius = 60;    // Körperradius ohne Wert
constexpr int kSpitFrame = 28;          // [0x6ab0a4]: das Bild, bei dem die Spucke fliegt
constexpr int kSpitRecord = 45, kSpitSpeed = 40, kAcidOrb = 5;  // Geschossart 0 (0x6b9698), Säure wie bei dragade
constexpr int kShockRecord = 48;                                // misc 5 in fxscrdef.sct: Befehl 4, Satz 48
constexpr int kSlotSmash = 0, kSlotStomp = 10;                  // Plätze der Angriffe 28 und 29 (yimpboss.sct)
constexpr int kAnimSpit = 91, kAnimPuff = 122;                  // yimpspit, pfew
constexpr uint32_t kStatWeak = 116;                             // character_stats_p + 116: mal 1,81
constexpr int32_t kWeakMask = 0x280100;                         // Klingen, Fäuste und der Netz-Angriff
constexpr bool kHasPoint = true;                                // start_attack: gezielt wird auf die Lage des Helden
constexpr bool kOneShot = true;                                 // set_anim: die Animation läuft einmal
constexpr float kPi = 3.14159265f;

float body_radius(const Fighter* f) {
    return f && f->info && f->info->stats.body_radius > 0 ? float(f->info->stats.body_radius) : kDefaultRadius;
}

}  // namespace

bool CombatSystem::impboss_kind(const Fighter& f) const {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    return e && e->ai_kind == kAiImpBoss;
}

// Zustand 0 (0x457195): Merker 0x800 und 0x8000000 an der Figur, die eigene KI übernimmt. Der Merker 0x8000000 wird
// nirgends in der Funktion gelöscht: er zuckt nie.
void CombatSystem::impboss_bind(Fighter& f, Actor& a) {
    if (!impboss_kind(f)) return;
    impboss_ = {};
    impboss_.handle = a.handle;
    f.ai = false;
    f.alarmed = true;
}

bool CombatSystem::impboss_steady(int32_t handle) const {
    return impboss_.handle == handle;
}

// Die Erdwelle des Hiebs (misc 5): eine Fläche vor ihm, nur auf die Heldenliste. Die Wörter 5 und 6 des Satzes sind
// vermutet Halbbreite und Länge (wie beim Schlag von dragade).
void CombatSystem::impboss_shock(const Actor& boss) {
    if (!db_ || size_t(kShockRecord) >= db_->damage_table.size()) return;
    const std::vector<int32_t>& rec = db_->damage_table[size_t(kShockRecord)];
    const CharStats own = stats(boss);
    const float yaw = boss.yaw * kPi / 180.0f;
    const float fx = std::sin(yaw), fz = std::cos(yaw);
    for (const int32_t handle : hero_list()) {
        const Actor* h = actor(handle);
        const float dx = h->position.x - boss.position.x, dz = h->position.z - boss.position.z;
        const float along = dx * fx + dz * fz, across = dx * fz - dz * fx;
        if (along < 0 || along > float(rec[6]) || std::fabs(across) > float(rec[5])) continue;
        DamageInfo d;
        d.source = boss.handle;
        d.amount = rules::area_damage(rec, own, roll());
        d.element = uint32_t(rec[10]);
        take_damage(handle, d);
    }
}

// Ein Takt von fyimpboss: jeder Zustand der Exe ist eine Funktion, run() wählt sie.
struct CombatSystem::ImpBossStep {
    CombatSystem& cs;
    Fighter& f;
    Actor& a;
    ImpBossRun& r;
    const Actor& hero;

    ImpBossStep(CombatSystem& c, Fighter& fighter, Actor& actor, const Actor& target)
        : cs(c), f(fighter), a(actor), r(c.impboss_), hero(target) {}

    void to(int32_t state) { r.state = state; }
    // "steht" (Figur + 0x14 gleich 13): weder Gehauftrag noch Hieb noch Animation.
    bool idle() const { return !a.moving() && f.phase == Phase::Idle && !a.one_shot; }
    bool hero_above() const { return hero.position.y > a.position.y + kRiseLimit; }
    uint32_t stat_weak() const { return uint32_t(cs.stat(a, kStatWeak)); }

    void play(int slot) {
        const AnimEntry* e = cs.move_entry(f, slot);
        if (const AnimInfo* i = e ? cs.s_->chars_.anim_file(e->file) : nullptr)
            cs.s_->set_anim(a, i->path, i->frames, kOneShot);
    }
    // 0x4578f0: der Gehauftrag ist zu Ende (einmal).
    bool arrived() {
        if (!r.walking || a.moving()) return false;
        r.walking = false;
        return true;
    }
    // 0x457920: zum Helden gehen, bis er in Reichweite ist.
    void go_to_hero() {
        const float reach = cs.melee_reach(a.handle) + body_radius(cs.fighter(hero.handle));
        cs.approach(f, a, hero, reach * kApproachShare);
        r.walking = a.moving();
    }
    // 0x4b6ce0: gibt es einen Weg zum Helden?
    bool path_to_hero() const { return cs.s_->room_ && cs.s_->room_->mesh.find_path(a.position, hero.position).found; }
    // 0x4b1f60: zu einem Punkt auf dem Ring um den Helden (980), ab der Seite, auf der er selbst steht, in Schritten
    // von 30 Grad: der erste mit Boden und einem Weg dorthin (die Exe prüft einen Sichtstrahl vom Helden aus).
    bool walk_to_ring() {
        if (!cs.s_->room_) return false;
        const float base = std::atan2(a.position.x - hero.position.x, a.position.z - hero.position.z);
        for (int i = 0; i < kRingSteps; ++i) {
            const float angle = base + float(i) * 2 * kPi / float(kRingSteps);
            const Vec3 spot = hero.position + Vec3{std::sin(angle) * kRingRadius, 0, std::cos(angle) * kRingRadius};
            Vec3 ground;
            if (!cs.s_->room_->mesh.ground(spot, ground) || !cs.s_->walk_to(a, ground)) continue;
            r.walking = true;
            return true;
        }
        return false;
    }
    // Das Bild, bei dem der Hieb wirkt: Wort 6 des Angriffssatzes (24 bei beiden Hieben).
    bool hit_reached(int slot) const {
        const AnimEntry* e = cs.attack_entry(f, slot);
        const int frame = e && e->attack.hit_to > 0 ? e->attack.hit_to : int(a.anim_frames);
        return a.frame >= float(std::min<int>(frame, int(a.anim_frames) - 1));
    }
    // 0x4578b0: nach 200 Takten ohne Ergebnis wählt er neu.
    void timeout() {
        if (--r.wait > 0) return;
        r.wait = kChaseTicks;
        to(kDecide);
    }
    // Steht der Held höher (Ende von Zustand 2 und Zustand 3): hingehen, 45 Takte stehen, dann spucken.
    void climb() {
        go_to_hero();
        r.pause = kSpitWaitTicks;
        to(kWaitSpit);
    }

    void init() { to(kStart); }
    void start() { to(kDecide); }
    void no_target() { to(kDecide); }
    void decide() {
        const float limit = kNearFactor * (body_radius(&f) + body_radius(cs.fighter(hero.handle)));
        if (gap(a, hero) < limit) {
            r.wait = kNearTicks;
            to(kWaitStomp);
        } else if (!path_to_hero()) {
            to(kBlocked);
        } else if (!walk_to_ring()) {
            r.wait = kNearTicks;
            to(kWaitStomp);
        } else {
            r.wait = kChaseTicks;
            to(kChase);
        }
        if (hero_above()) climb();
    }
    // Reihenfolge wie in der Exe: höher, angekommen, Zeitlimit; was später kommt, gilt.
    void chase() {
        if (hero_above()) climb();
        if (!a.moving()) to(kArrive);
        timeout();
    }
    void arrive() {
        if (!a.moving()) to(kGoToHero);
        timeout();
    }
    void go_to_hero_state() {
        go_to_hero();
        to(kWaitSmash);
    }
    void wait_smash() {
        if (arrived()) r.pause = kArriveTicks;
        if (!idle() || --r.pause > 0) return;
        cs.start_attack(f, a, attack_code::kQuick, hero.handle, kHasPoint, hero.position);
        to(kSmash);
    }
    void smash() {
        if (idle()) {
            r.wait = kNearTicks;
            to(kWaitStomp);
        } else if (hit_reached(kSlotSmash)) {
            cs.impboss_shock(a);
            to(kTired);
        }
    }
    // Nach dem Hieb: erschöpft (Animation pfew), 150 Takte schwach gegen Klingen, Fäuste und 0x100.
    void tired() {
        if (!idle()) return;
        play(kAnimPuff);
        cs.set_stat(a, kStatWeak, int(stat_weak() | uint32_t(kWeakMask)));
        r.wait = kTiredTicks;
        to(kWaitStomp);
    }
    void wait_stomp() {
        if (--r.wait > 0) return;
        cs.set_stat(a, kStatWeak, int(stat_weak() & ~uint32_t(kWeakMask)));
        cs.start_attack(f, a, attack_code::kLunge, hero.handle, kHasPoint, hero.position);
        to(kStomp);
    }
    void stomp() {
        if (idle()) {
            r.wait = kNearTicks;
            to(kWaitStomp);
        } else if (hit_reached(kSlotStomp)) {
            cs.impboss_shock(a);
            to(kRecover);
        }
    }
    void recover() {
        if (idle()) to(kDecide);
    }
    // Kein Weg zum Helden: ist er zum Stehen gekommen, hingehen und spucken.
    void blocked() {
        if (a.moving()) return;
        climb();
    }
    void wait_spit() {
        if (arrived()) cs.face(a, hero.position);
        if (!idle() || --r.pause > 0) return;
        play(kAnimSpit);
        r.last = 0;
        to(kSpit);
    }
    void spit() {
        const float before = r.last;
        r.last = a.frame;
        if (before < float(kSpitFrame) && a.frame >= float(kSpitFrame)) {
            cs.face(a, hero.position);
            const float height =
                f.info && f.info->stats.body_height > 0 ? float(f.info->stats.body_height) : kDefaultHeight;
            const Vec3 mouth = a.position + Vec3{0, height * 2.0f / 3.0f, 0};
            cs.s_->magic_->enemy_bolt(a.handle, mouth, hero.position + Vec3{0, kChestHeight, 0}, 0, kSpitRecord,
                                      kAcidOrb, kSpitSpeed);
        }
        if (idle()) to(kDecide);
    }

    void run() {
        switch (r.state) {
            case kInit:
                init();
                break;
            case kStart:
                start();
                break;
            case kDecide:
                decide();
                break;
            case kChase:
                chase();
                break;
            case kArrive:
                arrive();
                break;
            case kGoToHero:
                go_to_hero_state();
                break;
            case kWaitSmash:
                wait_smash();
                break;
            case kSmash:
                smash();
                break;
            case kTired:
                tired();
                break;
            case kWaitStomp:
                wait_stomp();
                break;
            case kStomp:
                stomp();
                break;
            case kRecover:
                recover();
                break;
            case kNoTarget:
                no_target();
                break;
            case kBlocked:
                blocked();
                break;
            case kWaitSpit:
                wait_spit();
                break;
            case kSpit:
                spit();
                break;
            default:
                break;
        }
    }
};

void CombatSystem::impboss_tick() {
    if (!impboss_.handle) return;
    Fighter* f = get(impboss_.handle);
    Actor* a = actor(impboss_.handle);
    if (!f || !a || a->dead) {
        impboss_ = {};
        return;
    }
    if (f->halted || s_->enemies_paused()) return;
    // Ziel: der nächste lebende Held, bis er stirbt (die Exe wählt über das Verhaltensmodul 0, 0x468620).
    const Actor* hero = actor(impboss_.target);
    if (!hero || hero->dead || hero->gone || list_of(hero->handle) != 'h') {
        hero = nullptr;
        for (const int32_t handle : hero_list())
            if (!hero || gap(*a, *actor(handle)) < gap(*a, *hero)) hero = actor(handle);
        impboss_.target = hero ? hero->handle : 0;
    }
    // Ohne Ziel: Zustand 12, bis eins da ist (die Zustände 0 und 1 laufen trotzdem).
    if (!hero) {
        if (impboss_.state > kStart) impboss_.state = kNoTarget;
        return;
    }
    ImpBossStep(*this, *f, *a, *hero).run();
}

}  // namespace silver::game

#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"
#include "game/damage.h"
#include "game/sinks.h"
#include "gamedata/game_database.h"
#include "gamedata/rules.h"

namespace silver::game {

class GameSession;
struct Actor;
struct BossStep;  // engine/game/combat_boss.cpp

// Kampf (Meilenstein 4, docs/module-kampf.md): Angriffe mit Animation, Trefferzeitpunkt und Treffergeometrie,
// Schaden über engine/gamedata/rules.h, Schild, Ausweichen, Treffer- und Todesanimation, Töne, Gegner-KI und
// mitkämpfende Gefährten, Tod von Gegnern und Helden. Gehört zur Spiellogik: ohne Fenster, deterministisch (Zufall
// aus einem eigenen Generator mit festem Startwert), Zustand je Figur in Fighter, Werte als Objektfelder der
// Spielvariablen (character_stats_p), damit die Raumskripte sie lesen und setzen können.
//
// Belegt (verdante/davhouse act2, Dialogtexte aus davhouse.eng, Test combat_*):
//   - Angriffscodes: Wort 0 der Angriffssätze in gen_anim.sct; nach einem Angriff steht er in
//     character_combat_p+44 (silver-sct "+11", Wortversatz). Das Übungsskript verlangt nach dem Hinweis
//     SYSTEM "attack" den Code 28 (RChop), "lunge" 29 (lstab), "swipe_r" 31 (revslice), "swipe_l" 30 (HeadChop),
//     "turn" 16 oder 17 (rslc180a/c).
//   - fn_55(Figur, Zustand): 3 = greift an, 26 = weicht aus, 24 = Schild oben (Übung "attack"/"dodge"/"shield").
//   - character_combat_p+60 (silver-sct "+15") wird gesetzt, wenn die Figur getroffen wurde: Im Übungskampf zählt
//     das Skript die Treffer am Großvater (VAR_56) und an David (VAR_57); bei VAR_56 > VAR_57 folgt N_DvdJen, in dem
//     David sagt "Ich natürlich!" (er gewinnt), sonst S_DvdJen ("ziemlich ausgeglichen").
// Vermutet und eigene Regeln stehen an den Konstanten und in docs/module-kampf.md.

// Angriffscodes (gen_anim.sct Wort 0, character_combat_p+44).
namespace attack_code {
constexpr int32_t kQuick = 28;       // RChop, Handbuch "Quick slash"
constexpr int32_t kLunge = 29;       // lstab, "Lunge"
constexpr int32_t kSwipeLeft = 30;   // HeadChop (Platz 12), "Left swipe"
constexpr int32_t kSwipeRight = 31;  // revslice (Platz 14), "Right swipe"
constexpr int32_t kUp = 32;          // slashup (Platz 18), offen
constexpr int32_t kTurnA = 16;       // rslc180a, Übung "turn" = vermutet Handbuch "Backslash"
constexpr int32_t kTurnC = 17;       // rslc180c
}  // namespace attack_code

// Zustand für fn_55 (silver-sct func_37): Vergleich mit dem Feld +0x14 der Figur (Exe 0x49ced0, belegt).
namespace combat_state {
constexpr int32_t kAttack = 3;
constexpr int32_t kDead = 6;     // belegt: nur die Todesabläufe der Exe setzen 6 (0x47f600, 0x48cee0, 0x512140)
constexpr int32_t kNormal = 13;  // vermutet: Anfangszustand von create_char (13 bei fast allen Figuren)
constexpr int32_t kShield = 24;
constexpr int32_t kDodge = 26;
constexpr int32_t kParry = 37;  // weapon parry (0x47dda0)
}  // namespace combat_state

// Seite im Kampf aus set_char_type (15) bzw. der Vorsilbe des Gegnertyps (f Feind, n neutral, h Freund).
// Belegt als Werte: 4 David nach dem Übungskampf, 8 Feinde (burntedg, metleft), 131072 neutral (libarea1,
// outertav "pirate_captain" vor dem Kampf), 67108872 = 0x04000008 Großvater und 67108868 = 0x04000004 David im
// Übungskampf. Bedeutung der Bits vermutet: 8 Feind, 4 Held/Verbündeter, 131072 neutral. Belegt: 0x04000000 Übung
// (Treffer kosten nichts).
enum class Side : uint8_t { Neutral, Hero, Foe };
constexpr int32_t kTypeHero = 4;
constexpr int32_t kTypeFoe = 8;
constexpr int32_t kTypeNeutral = 131072;
constexpr int32_t kTypeSparring = 0x04000000;
// The golem of the scroll: a neutral whom foes perceive (0x2000000) and who loses no life (0x400000).
constexpr int32_t kTypeGolem = 0x02400000;

enum class Phase : uint8_t { Idle, Attack, Ranged, Dodge, Shield, Hit, Dying, Dead, Parry };

// A foe without a place in the attack round of its target (combat_circle.cpp).
struct Circling {
    enum State : uint8_t { Off, Wait, Walk, Step };
    State state = Off;
    int64_t since = 0;        // Step: first tick of the animation
    int64_t check_at = 0;     // next look for another point on the ring
    int32_t push_wait = 60;   // ticks of waiting until it may push in
    int32_t limit = 0;        // attackers it accepts, itself included, 0: not drawn yet
    int64_t limit_until = 0;  // a random limit is drawn again then
};

struct Fighter {
    int32_t handle = 0;
    const CharacterInfo* info = nullptr;
    int enemy_type = -1;
    char prefix = 0;        // Vorsilbe des Gegnertyps ("fsgrunt" -> f)
    int ai_level = 2;       // EnemyType::ai_level (bezerk 0, heroic 1, grunt 2, devious 3, cowardly 4)
    int32_t type = 0;       // set_char_type, 0 = nicht gesetzt
    bool ai = true;         // eigenes Verhalten (Gegner, Gefährten); fn_1(x, -1) und freeze_enemy halten an
    bool alarmed = false;   // hat einen Gegner bemerkt oder wurde freigelassen (fn_2): sucht im ganzen Raum
    bool halted = false;    // 201: ein Skript hat alle Gegner angehalten, bis 218
    bool list_off = false;  // Verhaltensmodul 13 aus: die Befehlsliste (game/char_script.h) ruht
    int32_t forced = 0;     // char_attack: Ziel, bis fn_214
    int32_t target = 0;     // aktuelles Ziel der KI
    int weapon = -1, shield = -1, ranged = -1;  // Gegenstandsnummern (weapons.sct), -1 keiner
    // Lebenspunkte stehen in Actor::hp/hp_max (eine Quelle für Kampf, Magie, Gegenstände, HUD) und gespiegelt im
    // Objektfeld character_stats_p + 28 für die Skripte. hp_seen ist der Wert, den die Engine zuletzt dorthin
    // geschrieben hat: weicht das Feld davon ab, hat ein Skript es gesetzt ("gamevar HP = int 8"), und der Wert gilt.
    int32_t hp_seen = -1;
    Phase phase = Phase::Idle;
    int64_t phase_start = 0;
    int phase_frames = 0;  // Länge der Kampfanimation in Takten
    int32_t code = 0;      // Angriffscode des laufenden Angriffs
    rules::AttackKind kind = rules::AttackKind::Quick;
    int charged = -1;   // magic weapon whose charge the present shot has taken, until it leaves the hand
    int hit_frame = 0;  // Bild des Treffers (Wort 5 des Angriffssatzes)
    bool hit_done = false;
    // Parry roll (combat_parry.cpp). Of the swing: word 3 of its attack record and the victims already asked. Of the
    // victim: the tick its weapon parry starts (0 none), the slot that moves it, and whether its dodge moves it (only
    // the rolled one).
    int contact_frame = 0;
    std::vector<int32_t> rolled;
    int64_t parry_at = 0;
    int step_slot = 0;
    bool evading = false;
    // Waiting for the target to finish a swing (0x483aa0): has rolled, and will answer the next blow for sure.
    bool asked = false, guard = false;
    uint32_t turn = 0;                  // place in the attack round of its target (combat_round.cpp), 0: not in it
    Circling circling;                  // waits around the target for a place in the round (combat_circle.cpp)
    float reach = 0;                    // Reichweite des laufenden Angriffs (Mitte Angreifer bis Rand des Ziels)
    float arc_min = -50, arc_max = 50;  // Winkelbereich relativ zur Blickrichtung, + = rechts (+x bei Blick +z)
    int32_t victim = 0;                 // gezieltes Opfer (Fernkampf)
    bool has_aim = false;               // Fernkampf auf einen Punkt (Klickfläche) statt auf eine Figur
    Vec3 aim;
    int64_t shield_until = 0;  // Schild gehalten bis zu diesem Takt
    int64_t next_think = 0, cooldown_until = 0, repath_at = 0, retreat_until = 0;
    int64_t dead_at = 0;
    int32_t pending_action = 0;  // Spieler: Angriff nach dem Annähern (Command::Action), 0 keiner
    int32_t pending_target = 0;
    int64_t pending_until = 0;
    int hits_taken = 0, hits_dealt = 0;
    bool second_life = false;  // apocalypse hat sein zweites Leben verbraucht (combat_boss.cpp)
    int behaviour = 0;         // 83: Verhalten statt dem der Vorlage, hier nur der Eisdrache (combat_boss.cpp)
    int64_t frozen_until = 0;  // vereist (combat_drake.cpp): bis zu diesem Takt, -1 bis der Drache tot ist
    int shot_limit = -1;  // set with F5 to F8 (hero + 0x39c), what the ring menu shows; auto_shots counts down from it
    int auto_shots = -1;  // Gefährte: Schüsse, die er selbst abgeben darf (F5 bis F8, Handbuch S. 7), -1 unbegrenzt
    // Springende Gegner (Art 14, combat_teleport.cpp): Plätze aus 262, Zustand der Exe (3 lauert, 6 will springen, 7
    // verschwindet, 9 taucht auf), Takte bis zur nächsten Prüfung.
    int32_t tele_list = 0;
    std::vector<Vec3> tele_points;
    int tele_state = 0, tele_wait = 0;
    int64_t tele_since = 0;
    Vec3 tele_to{};
};

// Geschossart einer Fernwaffe, Werte der Exe (combat_shots.cpp).
struct ShotKind {
    int32_t code = 0;       // Wort 13 der item_table
    int kind = 0;           // Geschossart der Exe
    float length = 0;       // Länge des Geschosses
    float speed = 0;        // Weg je Takt beim Abschuss
    int record = 0;         // Satz in damage.sct
    uint32_t element = 0;   // +0x40 der Geschossart
    int orb = -1;           // charged shot of a magic weapon: flag 31, damage and looks of this orb's element
    bool arc = false;       // Bogenbahn mit Gravitation, sonst gerade
    bool stagger = false;   // der Getroffene zuckt (Tabelle 0x6ba890)
    bool physical = false;  // Merker 31 (+0x44) fehlt: gedämpft schon durch eine Maske in 0xff00
    bool homing = false;    // path 2: turns towards the target
};
const ShotKind* shot_kind(int32_t weapon_code);  // nullptr: kein Geschoss
Vec3 shot_velocity(const ShotKind& k, const Vec3& from, const Vec3& to);

// Ein fliegender Pfeil oder eine Wurfwaffe.
struct Shot {
    int32_t handle = 0, shooter = 0;
    int32_t target = 0;  // homing shots, 0: straight on
    int32_t forced = 0;  // char_attack-Ziel des Schützen beim Abschuss: wird auch getroffen
    int item = -1;       // Fernwaffe (Geschossart, Modell)
    bool foe = false;    // Schütze in der Gegnerliste
    CharStats stats;     // Werte des Schützen beim Abschuss (Exe 0x475eb0)
    int64_t start = 0;
    Vec3 pos, vel;
};

// Ereignis für Protokoll, Tests und Darstellung.
struct CombatEvent {
    enum Kind : uint8_t { Swing, Hit, Blocked, Death, HeroDeath, PartyDead, Parried };
    Kind kind = Swing;
    int64_t tick = 0;
    int32_t attacker = 0, target = 0;
    int32_t code = 0;
    int damage = 0;
};

class CombatSystem : public CombatSink {
public:
    // ---- Stellschrauben (eigene Regeln, begründet in docs/module-kampf.md) ----
    static constexpr float kArmReach = 70;             // Mitte bis Hand (David ist 143 breit)
    static constexpr float kUnarmedReach = 30;         // Faust über die Hand hinaus
    static constexpr float kDefaultWeaponReach = 120;  // Waffe ohne Wort 15
    static constexpr float kDefaultHeight = 228;       // Figur ohne Körperhöhe: wie ein Mensch
    static constexpr float kPerceive = 1200;           // Gegner bemerken einen Helden in diesem Abstand
    static constexpr float kCompanionPerceive = 900;   // Gefährten greifen Feinde in diesem Abstand an
    static constexpr int kThinkTicks = 4;              // KI entscheidet alle 4 Takte (0,2 s)
    static constexpr int kCorpseTicks = 40;            // Tote Gegner bleiben 2 s nach der Todesanimation liegen
    static constexpr int kShieldHoldTicks = 3;         // Schild fällt, wenn der Befehl so lange ausbleibt
    static constexpr int kApproachTicks = 120;         // Spieler-Angriff mit Annähern verfällt nach 6 s
    static constexpr float kAutoTargetCone = 60;       // automatisches Ziel: ±60 Grad vor dem Helden
    static constexpr float kShieldArc = 80;            // to each side (0x4bb3a0)
    static constexpr float kRangedReach = 2500;        // Fernkampf
    // 133 (belegt an der Exe, kein eigener Wert): Abstand der Tode, Auslauf ohne Gegner, Zustand "steht".
    static constexpr int kSweepTicks = 10, kSweepIdle = 600, kStandingState = 13;

    CombatSystem() = default;

    // ---- CombatSink ----
    void attach(GameSession& session) override;
    std::string enemy_character(int32_t enemy_type) override;
    void actor_created(int32_t handle, int32_t enemy_type) override;
    void attack(int32_t attacker, int32_t target, int action) override;
    void attack_at(int32_t attacker, int32_t target, int action, const Vec3& point) override;
    void set_auto_shots(int32_t hero, int shots) override;
    void effect(uint32_t function, const int32_t* args, size_t argc) override;
    void room_entered() override;
    void tick() override;
    bool script_call(uint32_t function, const int32_t* args, size_t argc, int32_t& result) override;

    // ---- Abfragen ----
    const Fighter* fighter(int32_t handle) const;
    Side side(int32_t handle) const;
    bool hostile(int32_t a, int32_t b) const;
    // Figurenliste der Exe: 'h' Helden und Freunde, 'f' Gegner, 'n' Neutrale, sonst die Vorsilbe ('b' Dinge). Aus der
    // Vorsilbe beim Anlegen (0x48a4e0), set_char_type hängt um (0x49c220).
    char list_of(int32_t handle) const;
    // Trifft ein Hieb von a auch b (0x47fc70, 0x484490)? Gegner treffen Helden und Neutrale, alle anderen Gegner.
    bool strikes(int32_t a, int32_t b) const;
    int32_t enemies_alive() const;  // Liste 'f': get_num_of_enemies (0x506700), Auslöser der Generatoren (0x4c8060)
    bool party_dead() const { return party_dead_; }
    // Bewusstlos (Held oder Neutraler, liegt mit 1 Lebenspunkt): kein Ziel, keine Befehle.
    bool downed(int32_t handle) const;
    // Bow, throwing weapon or a magic weapon with enough charge (combat_charged.cpp).
    bool can_shoot(int32_t handle) const;
    // All who aim at the figure lose it (ring 76).
    void lose_sight(int32_t handle);
    bool is_golem(int32_t handle) const;
    struct GolemCall {
        int32_t enemy_type = 0;
        Vec3 pos;
        float yaw = 0;
        int level = 0, ticks = 0;  // it stays that long
    };
    int32_t spawn_golem(const GolemCall& call);
    void set_level(int32_t handle, int level);
    // Nächster Gegner von `from` innerhalb `max_dist`, im Kegel ±cone_deg um die Blickrichtung (0 = ohne Kegel).
    // active_only: nur Gegner, die selbst handeln (KI an, char_attack oder bemerkt); angehaltene (fn_1, freeze_enemy)
    // zählen dann nicht, damit Gefährten keine Zwischenszene stören.
    int32_t nearest_hostile(int32_t from, float max_dist, float cone_deg, bool active_only = false) const;
    // Reichweite eines Nahkampfangriffs mit der Waffe der Figur (ohne Rand des Ziels).
    float melee_reach(int32_t handle) const;
    // Gegenstand in der Hand (für die Darstellung: Modell aus ItemInfo::model, Knoten aus hand_node).
    const ItemInfo* weapon_item(int32_t handle) const;
    const ItemInfo* shield_item(int32_t handle) const;
    // Hat die Figur eine Ausweichanimation? Ohne sie tut der Befehl "Ausweichen" nichts (start_dodge).
    bool can_dodge(int32_t handle) const;
    const std::vector<CombatEvent>& events() const { return events_; }
    const std::vector<Shot>& shots() const { return shots_; }
    void clear_events() { events_.clear(); }
    const GameDatabase* database() const { return db_; }

    // Gegner anlegen wie create_enemy (151) ohne Skript (Tests, später Gegnergeneratoren 164/165). 0, wenn der Typ
    // keine Figur hat.
    int32_t spawn_enemy(int32_t enemy_type, int32_t id, const Vec3& pos, float yaw);
    // Ausrüstung von außen (Gegenstände-Baustein, Tests). Schild: Stärke aus ItemInfo::value_a (vermutet).
    void equip(int32_t handle, int item);
    void unequip(int32_t handle, int item);
    // Damage of a quick strike of this figure with weapon w, mid roll, target without a weakness (0x4967e0).
    int swing_damage(int32_t handle, const ItemInfo& w) const;
    // Damage the inventory shows for weapon w in the hand of this figure (rules::shown_damage), 0: no melee weapon.
    int shown_damage(int32_t handle, const ItemInfo& w) const;
    // Tests only: blows with fixed rolls (middle of the spread, never critical) and a fixed d100 of the parry roll, 1:
    // nobody defends.
    void set_fixed_rolls(bool v, int parry_dice = 1) { fixed_rolls_ = v, parry_dice_ = v ? parry_dice : 0; }

    // Schaden und Heilung von außen (game/damage.h: Magie, Skripte, Fallen). Derselbe Weg wie ein Nahkampftreffer:
    // Lebenspunkte, Merker "getroffen" (character_combat_p + 60), Trefferzähler, der Getroffene wird aufmerksam,
    // Trefferanimation, bei 0 der Tod über kill(). d.amount ist schon nach Rüstung (der Aufrufer rechnet).
    DamageResult take_damage(int32_t target, const DamageInfo& d);
    int heal(int32_t target, int amount);
    // Lebenspunkte setzen (Actor::hp und Objektfeld zugleich).
    void set_hp(Actor& a, int hp);

    // Spielstand (engine/game/combat_state.cpp, Spielstand Version 5): Kämpfer, Zufall, Gruppe tot. read_state wirft
    // bei kaputten Daten, ohne etwas zu ändern (apply = false: nur prüfen).
    void write_state(std::vector<uint8_t>& out) const;
    void read_state(ByteView in, bool apply = true);
    // Spielstände bis Version 4 (ohne Kampfzustand): Kämpfer für alle Figuren neu anlegen, Lebenspunkte behalten.
    void rebuild_from_actors();

    // Auftritt eines Endgegners führen (engine/game/combat_boss.cpp); der Kern ruft das nach dem Dialog im Takt.
    void boss_tick();

    // Signale an den Spielablauf (Platzhalter-Rückrufe, docs/module-kampf.md): ein Held stirbt, alle Helden tot.
    std::function<void(int32_t hero)> on_hero_died;
    std::function<void()> on_party_dead;

    // Auftritt eines Endgegners läuft noch (combat_boss.cpp): er steht nicht im Spielstand, solange nicht speichern.
    bool intro_running() const { return boss_.handle != 0; }

    // 308 end_boss_fight (Exe 0x50cd00): Takte, die das blinkende "LEVELUP" noch steht (ui::draw_level_up), sonst 0.
    // Die Stufe selbst setzt das Raumskript mit 266.
    static constexpr int kLevelUpTicks = 350;
    int level_up_left() const;

protected:
    // Für abgeleitete Fassungen (Tests): Zugriff auf die Session.
    GameSession& session() { return *s_; }

private:
    Fighter* get(int32_t handle);
    Actor* actor(int32_t handle);
    const Actor* actor(int32_t handle) const;
    void init_fighter(Fighter& f, Actor& a);
    void sync_actor(Fighter& f, Actor& a);
    void sync_equipment(Fighter& f, Actor& a);
    void phase_tick(Fighter& f, Actor& a, int64_t now, int64_t elapsed);
    void behave(Fighter& f, Actor& a, int64_t now);
    void keep_distance(const Fighter& f, Actor& a);

    // Kampfhandlungen
    bool start_attack(Fighter& f, Actor& a, int32_t code, int32_t target, bool has_point, const Vec3& point);
    bool start_ranged(Fighter& f, Actor& a, int32_t target);
    void start_dodge(Fighter& f, Actor& a, int slot);
    void raise_shield(Fighter& f, Actor& a, int ticks);
    // Parry roll (combat_parry.cpp)
    static bool parrying(const Fighter& f);
    bool own_ai(const Fighter& f) const;
    bool can_react(const Fighter& f, const Actor& a) const;
    bool roll_parry(const Actor& a, const Actor& va);
    void take_marks(const Fighter& f, const Actor& a);
    bool marked(int32_t handle, uint32_t field, int32_t mark) const;
    static bool in_special(const Fighter& f);
    // Attack round (combat_round.cpp)
    void join_round(Fighter& f);
    void end_turn(Fighter& f);
    bool holds_turn(const Fighter& f, int32_t target) const;
    bool first_in_round(const Fighter& f, int32_t target) const;
    bool waits_for_turn(Fighter& f, const Actor& a, int32_t target);
    bool can_strike(const Fighter& f, int32_t target) const;
    bool in_reach(const Actor& a, const Actor& t) const;  // near enough for a blow of the AI
    // Circling (combat_circle.cpp)
    struct CircleStep;
    bool circles(Fighter& f, Actor& a, const Actor& t);
    void circle_tick(Fighter& f, Actor& a);
    void struck_while_circling(Fighter& f, int32_t source);
    void carry_along(const Fighter& f, Actor& a, float frame);
    void shield_blocks(Fighter& f, Actor& a, int damage);
    void parry_round(Fighter& f, Actor& a);
    bool way_free(const Fighter& f, const Actor& a, int slot) const;
    void react(Fighter& f, Actor& a, const Actor& attacker, int contact_frame);
    void start_parry(Fighter& f, Actor& a);
    void start_evade(Fighter& f, Actor& a, int slot);
    void parry_tick(Fighter& f, Actor& a);
    rules::MeleeHit melee_hit(const Fighter& f, const Actor& a, const Actor& victim) const;
    void resolve_hit(Fighter& f, Actor& a);
    // from: von dort kommt der Treffer (Schild nur nach vorn).
    void apply_hit(Fighter& victim, Actor& va, int32_t source, const Vec3& from, int damage, int32_t code,
                   bool animate = true, bool armoured = true, uint32_t element = 0, bool physical = false);
    // Geschosse (combat_shots.cpp)
    void release_shot(Fighter& f, Actor& a);
    // Charged shots and golem (combat_charged.cpp)
    ItemSink::WeaponCharge weapon_charge(const Actor& a) const;
    bool start_charged(Fighter& f, Actor& a, int32_t target);
    void charged_tick(Fighter& f, const Actor& a);
    void home_shot(Shot& s, const ShotKind& k) const;
    void golem_tick(Fighter& f, Actor& a);
    void shots_tick();
    int32_t shot_target(const Shot& s, const ShotKind& k, const Vec3& before) const;
    void shot_hits(const Shot& s, const ShotKind& k, int32_t target);
    float body_height_of(int32_t handle) const;
    // Gemeinsamer Teil aller Treffer (Nahkampf, Fernkampf, Magie): bucht `amount` (nach Rüstung), Merker, Zähler,
    // Aufmerksamkeit, Trefferanimation oder Tod. source 0 = ohne Angreifer.
    // element: die Masken des Ziels (rules::element_damage), 0 = ohne.
    DamageResult book_damage(Fighter& v, Actor& va, int32_t source, int amount, int32_t code, bool animate,
                             uint32_t element = 0, bool physical = false);
    bool ignores_hits(const Fighter& v, const Actor& va) const;
    bool wakes_when_hit(const Fighter& v, const Actor& va) const;
    void play_hit_anim(Fighter& v, Actor& va, const Actor* attacker);
    void kill(Fighter& f, Actor& a);
    void release(Fighter& f, Actor& a);
    void hero_fell(const Actor& a);
    bool grandad(const Actor& a) const;
    // Verhaltensmodule der Exe (14 je Figur, Tabelle 0x6b64b0) an- oder ausschalten. Hier zählen Modul 0 (Ziele
    // wahrnehmen, 0x468620) als Fighter::ai und Modul 13 (Befehlsliste, 0x467ea0) als !Fighter::list_off.
    void set_modules(Fighter& f, Actor& a, uint32_t mask, bool on);
    void play_combat_anim(Fighter& f, Actor& a, const std::string& path, uint32_t frames, Phase phase, bool hold);
    const AnimEntry* attack_entry(const Fighter& f, int slot) const;
    const AnimEntry* move_entry(const Fighter& f, int slot) const;
    int32_t code_for_action(const Fighter& f, const Actor& a, int action, int32_t target, bool has_point,
                            const Vec3& point) const;
    bool in_reach(const Fighter& f, const Actor& a, const Actor& t, float reach, float arc_min, float arc_max) const;
    void face(Actor& a, const Vec3& p);
    bool height_overlap(const Actor& a, const Actor& t) const;  // in der Höhe nah genug für einen Nahkampftreffer
    static float gap(const Actor& a, const Actor& t);           // Abstand im Raum wie in der Exe (0x4db180)
    // Feuerdämon (engine/game/combat_demon.cpp): 83(x, 2), 301 und sein Takt. Bis er aufgetaucht ist, trifft ihn
    // nichts.
    void demon_bind(Actor& a);
    void demon_appear(int32_t handle);
    void demon_tick();
    bool demon_untouchable(int32_t handle) const;
    bool demon_sees_ice(const Actor& a) const;
    bool demon_guards(int32_t handle, float from) const;
    // Rend (engine/game/combat_rend.cpp): eigene KI, nur im Nahkampf läuft die der Engine mit.
    struct RendStep;
    void rend_bind(Fighter& f, Actor& a);
    bool rend_busy(int32_t handle) const;
    bool rend_stunned(int32_t handle) const;
    void rend_tick();
    void rend_spawn_mines(float yaw, int64_t now);
    void charge_hits(const Actor& boss, float radius);
    // Die Heldenliste der Exe (0x7f0510): Helden und mitkämpfende Freunde, lebend und im Raum.
    std::vector<int32_t> hero_list() const;
    bool floor_clear(const Vec3& from, const Vec3& to, float radius) const;
    int32_t mines_alive() const;
    void mines_tick();
    void mine_explodes(const Actor& a);
    // Springende Gegner (engine/game/combat_teleport.cpp). Ab Zustand 6 ruht die übrige KI, im Sprung trifft nichts.
    bool teleporting(const Fighter& f) const;
    bool teleport_param(Fighter& f, int32_t key, int32_t value);  // 262 mit Modul 2
    void teleport_tick(Fighter& f, Actor& a);
    Vec3 teleport_destination(const Fighter& f) const;
    bool shot_incoming(const Actor& a) const;
    // 133 nach dem Tod eines Endgegners (engine/game/combat_boss.cpp): die übrigen stehenden Gegner sterben.
    void sweep_tick();
    // Endgegner (engine/game/combat_boss.cpp): ai_kind, sonst 0. Während eines Auftritts ist er unverwundbar.
    int boss_kind(const Fighter& f) const;
    void boss_start(Fighter& f, Actor& a, const BossStep* steps);
    void angus_start(Fighter& f, Actor& a);       // 83(x, 6)
    void ice_dragon_start(Fighter& f, Actor& a);  // 83(x, 11)
    void ice_dragon_tick();                       // tot: nach dem Todesbild verlässt er den Raum
    // Sein Kampf nach dem Auftritt und das Vereisen (engine/game/combat_drake.cpp).
    void drake_bind(Actor& a);
    void drake_tick();
    void ice_falls(const Vec3& at, const Actor& drake);
    void freeze(Fighter& f, Actor& a, int64_t until);
    void freeze_companion();
    bool frozen(const Fighter& f) const;
    void thaw();
    // fplguebos (engine/game/combat_plague.cpp): 262 mit Modul 2; solange er ruft, ruht die KI der Engine.
    bool plague_param(Fighter& f, int32_t key, int32_t value);
    bool plague_busy(int32_t handle) const;
    bool plague_untouchable(int32_t handle) const;
    void plague_tick();
    // fsamnimp (engine/game/combat_shaman.cpp): er belebt liegende Golems.
    bool shaman_kind(const Fighter& f) const;
    bool shaman_alive() const;
    bool shaman_busy(int32_t handle) const;
    bool lying(int32_t handle) const;
    bool falls_lying(Fighter& f, Actor& a);
    void get_up(Fighter& f, Actor& a, int slot);
    static bool spared(const Fighter& f, const Actor& a);
    void knock_out(Fighter& f, Actor& a);
    void play_lying(Fighter& f, Actor& a, int slot);
    void downed_tick();
    void shaman_tick();
    // Rattengott und Tarasque (engine/game/combat_tarra.cpp): außerhalb des Nahkampfs ruht die KI der Engine.
    bool tarra_kind(const Fighter& f) const;
    bool tarra_busy(int32_t handle) const;
    bool tarra_steady(int32_t handle) const;
    void tarra_tick();
    // Feuerboss (engine/game/combat_firel.cpp): ohne die KI der Engine.
    bool firel_kind(const Fighter& f) const;
    bool firel_param(Fighter& f, int32_t key, int32_t value);
    bool firel_untouchable(int32_t handle) const;
    bool firel_steady(int32_t handle) const;
    void firel_tick();
    int32_t firel_nearest_hole() const;
    Vec3 firel_throw_spot(const Actor& a, const Actor& hero) const;
    // Luftangriffe von apocalypse (engine/game/combat_apoc.cpp).
    struct ApocStep;
    void apoc_start(Fighter& f, Actor& a, bool second_life);
    void apoc_tick();
    void apoc_blast(const Vec3& at, int record, const Actor& boss);
    // dragade im Flug (engine/game/combat_dragade.cpp).
    struct DragadeStep;
    void dragade_start(Fighter& f, Actor& a);
    void dragade_tick();
    void dragade_slam(const Actor& boss);
    bool dragade_steady(int32_t handle) const;
    // fyimpboss im Kampf (engine/game/combat_impboss.cpp): eigene KI statt der der Engine, zuckt nie.
    struct ImpBossStep;
    bool impboss_kind(const Fighter& f) const;
    void impboss_bind(Fighter& f, Actor& a);
    void impboss_tick();
    void impboss_shock(const Actor& boss);
    bool impboss_steady(int32_t handle) const;
    // fn_2 auf einen Endgegner: sein Auftritt beginnt, true wenn es einer ist.
    bool boss_released(Fighter& f, Actor& a);
    // Er stirbt: true, wenn er noch ein Leben hat.
    bool boss_survives(Fighter& f, Actor& a);
    bool boss_state(const Fighter& f, const Actor& a, int32_t& state) const;

    // KI
    void think(Fighter& f, Actor& a);
    int32_t choose_target(const Fighter& f, const Actor& a) const;
    void approach(Fighter& f, Actor& a, const Actor& t, float keep);
    void update_player(Fighter& f, Actor& a);

    // Töne (engine/game/combat_sounds.cpp)
    void sound_swing(const Fighter& f, const Actor& a);
    void sound_hit(const Fighter& victim, const Actor& va);
    void sound_block(const Actor& va);
    void sound_death(const Fighter& f, const Actor& a);
    void play(const std::string& name, const Actor& a);

    const CharacterInfo* body_info(const Fighter& f) const;
    int stat(const Actor& a, uint32_t offset) const;  // character_stats_p + offset
    void set_stat(const Actor& a, uint32_t offset, int v);
    CharStats stats(const Actor& a) const;
    double roll();                               // [0, 1), eigener Generator
    int default_weapon(const CharacterInfo& c);  // fn_84 im Figurenskript (Grundwaffe), -1 keine
    bool is_primary(int32_t handle) const;
    void event(CombatEvent::Kind k, int32_t attacker, int32_t target, int32_t code, int damage);

    GameSession* s_ = nullptr;
    const GameDatabase* db_ = nullptr;
    std::map<int32_t, Fighter> fighters_;
    std::map<std::string, int> default_weapons_;  // Ordner -> fn_84-Gegenstand (Zwischenspeicher)
    std::vector<CombatEvent> events_;
    std::vector<Shot> shots_;
    int32_t next_shot_ = 1;
    uint32_t next_turn_ = 1;  // Fighter::turn of the next one at the end of a line
    uint32_t rng_ = 0x51a7e5u;
    bool party_dead_ = false;
    bool fixed_rolls_ = false;
    int parry_dice_ = 0;  // 0: rolled
    struct BossRun {
        int32_t handle = 0;  // Figur, deren Auftritt läuft
        const BossStep* step = nullptr;
        int64_t since = -1;
        int32_t state = 0;
    };
    BossRun boss_;
    struct DemonRun {
        int32_t handle = 0;  // Figur mit Verhalten 2, 0 keine
        int32_t state = 0, wait = 0, pattern = 0, volleys = 0, shots = 0, hits = 0;
        int64_t since = 0;
        int64_t imp_at = 0;  // Takt, an dem der gerufene Imp erscheint, 0 keiner
        Vec3 imp_pos{};
        bool winged = false, tired = false;
    };
    DemonRun demon_;
    struct RendRun {
        int32_t handle = 0;  // Figur mit KI-Art 18, 0 keine
        int32_t state = 0, back = 0, target = 0;
        int32_t ammo = 3, mine_ammo = 3, reload = 300, mode = 0;
        int32_t speed = 0x10000, cap = 0x10000, accel = 8, stun = 0, spot = 0, mines_made = 0;
        int64_t since = 0;
        // Gespuckte Minen unterwegs: Takt, an dem sie erscheinen (0 keine), und Ort.
        int64_t mine_at[4] = {};
        Vec3 mine_pos[4];
        bool unreachable = false, shot = false, flinched = false;
    };
    RendRun rend_;
    struct DrakeRun {
        int32_t handle = 0;                      // der Eisdrache, 0 keiner
        int32_t state = 0, count = 0, next = 0;  // Zustände und Zähler wie in der Exe
        bool window = false, hit = false;
    };
    DrakeRun drake_;
    struct ApocRun {
        int32_t handle = 0;  // apocalypse nach dem Auftritt, 0 keiner
        int32_t state = 0, sub = 0, next = 0, count = 0, index = 0, set = 0, hole = 0;
        int64_t since = 0;
        int64_t blast_at[4] = {};  // fallende Schläge der Salve, 0 keiner
        Vec3 blast_pos[4];
        Vec3 goal{};
        bool second = false, hit = false;
    };
    ApocRun apoc_;
    struct DragadeRun {
        int32_t handle = 0;                                            // dragade nach dem Auftritt, 0 keiner
        int32_t state = 0, count = 0, wait = 0, cool = 0, perch = -1;  // Zustand der Exe, Flüge, Wartezähler, Sperre
        float speed = 0, last = 0;  // Wurzelbewegung je Bild und letztes Bild des Sturzflugs
        Vec3 goal{};
        bool hit = false;
    };
    DragadeRun dragade_;
    struct ImpBossRun {
        int32_t handle = 0;                                  // fyimpboss (KI-Art 3), 0 keiner
        int32_t state = 0, wait = 0, pause = 0, target = 0;  // Zustand der Exe, Zähler +0x1b4 und +0x1b8, Ziel
        float last = 0;                                      // letztes Bild der Spuck-Animation
        bool walking = false;                                // ein eigener Gehauftrag läuft
    };
    ImpBossRun impboss_;
    struct PlagueRun {
        int32_t handle = 0;  // Figur mit KI-Art 12, 0 keine
        int32_t state = 0, wave = 0, generator = 0, count = 0;
        std::vector<Vec3> points;  // Sprungplätze
        int32_t lists[3] = {};     // Wellenprogramme (Datenadressen des Raumskripts)
        int64_t since = 0;
    };
    PlagueRun plague_;
    struct ShamanRun {
        int32_t handle = 0;  // Figur mit KI-Art 13, 0 keine
        int32_t state = 0, corpse = 0;
        int64_t since = 0;
    };
    ShamanRun shaman_;
    struct TarraRun {
        int32_t handle = 0;  // Figur mit KI-Art 8, 0 keine
        int32_t state = 0, next = 0, hp_start = 0, casts = 0;
        int64_t since = 0;
    };
    TarraRun tarra_;
    struct FirelRun {
        int32_t handle = 0;  // Figur mit KI-Art 10, 0 keine
        int32_t state = 0, hole = 0, sprite = 0, phase = 0, spawns = 0, made = 0, timer = 0, flinched = 0;
        int64_t since = 0, landing = 0;  // landing: Takt, an dem der geworfene Geist ankommt
        Vec3 target{};
        std::vector<Vec3> holes, spots;
    };
    FirelRun firel_;
    int32_t sweep_ = 0;           // 133 läuft: Takte ohne Gegner, bis es endet; 0 aus
    int32_t sweep_wait_ = 0;      // Takte bis zum nächsten Tod
    int64_t level_up_until_ = 0;  // nicht im Spielstand: das Skript sperrt solange die Eingabe
};

}  // namespace silver::game

#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"
#include "game/command.h"
#include "game/magic_fx.h"
#include "scene/effects_particles.h"
#include "scene/effects_sprite.h"

namespace silver {
struct GameDatabase;
struct SpellInfo;
struct CharStats;
}  // namespace silver

namespace silver::game {

class GameSession;
struct Actor;

// Magie und Effekte (docs/module-magie.md). Gehört zur Spiellogik: ohne Fenster, ohne Uhr, deterministisch (Zufall
// aus einem festen Generator), getaktet von GameSession::tick. Die Darstellung liest effects(), projectiles(),
// light_factor() und fade_level() (app/magic_view.h).
//
// Belegt (Daten, Test test_magic.cpp): Kosten, Schaden und Stufenfaktoren der acht Kugeln aus weapons.sct und
// damage.sct (über engine/gamedata, Stand dort), Effektskripte aus fxscrdef.sct, Ton- und Bilddateien vorhanden.
// Handbuch S. 13: zwei Arten zu zaubern (Fernzauber auf ein Ziel, Flächenzauber um den Zaubernden), drei Stufen
// (F1 bis F3), Magie erholt sich langsam, eine Kugel je Held (beidhändig, S. 11), "nicht alle Kugeln greifen an,
// manche wirken auf eigene Helden" (S. 16). Alles Weitere (Flugbahn, Geschwindigkeit, Halbmesser, Heilwerte,
// Verlangsamung, Abklingzeit, Gegner-KI) ist eigene Regel; die Stellschrauben stehen hier oben.

// ---- Stellschrauben (eigene Regeln) ----
constexpr float kProjectileSpeed = 32.0f;             // Raumeinheiten je Takt (640/s)
constexpr float kProjectileHitRadius = 70.0f;         // Treffer, wenn das Geschoss so nah an der Brust des Ziels ist
constexpr int kProjectileMaxTicks = 120;              // danach verpufft es
constexpr float kBoltSpeed = 25.0f;                   // Feuerbälle des Dämons (belegt: Geschossarten 6 und 10)
constexpr float kCastHeight = 150.0f;                 // Hand des Zaubernden über dem Fußpunkt (David 231 hoch)
constexpr float kChestHeight = 120.0f;                // Trefferpunkt über dem Fußpunkt
constexpr float kAreaRadiusDefault = 400.0f;          // Flächenzauber, wenn damage.sct keinen Halbmesser liefert
constexpr int kCastDelayTicks = 8;                    // Geschoss verlässt die Hand nach so vielen Takten
constexpr int kCastCooldownTicks = 14;                // frühestens danach der nächste Zauber desselben Helden
constexpr int kLifeHeal[3] = {30, 80, 160};           // Lebenszauber: geheilte Punkte je Stufe
constexpr float kTimeScale[3] = {0.5f, 0.4f, 0.25f};  // Zeitzauber: Geschwindigkeit des Ziels
constexpr int kTimeTicks[3] = {100, 160, 240};        // Zeitzauber: Dauer in Takten
constexpr int kEnemyCastInterval = 80;                // Gegner mit Kugel zaubern höchstens alle 4 s
constexpr float kEnemyCastRange = 900.0f;

// Kugeln (Reihenfolge der item_table, belegt): 0 Feuer, 1 Eis, 2 Leben, 3 Blitz, 4 Erde, 5 Säure, 6 Zeit, 7 Licht.
constexpr int kOrbCount = 8;
const char* orb_name(int orb);  // "Feuer", ...

// Bild eines Effekts: Animation `anim` eines Effektblatts, oder ohne Animation die Bilder first .. first+count-1
// reihum (je 3 Animationstakte, wie Verzögerung 4 bei 60/s gerundet auf Logiktakte).
struct SpriteLook {
    std::string sheet;
    int anim = -1;
    int first = 0, count = 1;
    EffectBlend blend = EffectBlend::Mask;
    int alpha_map = -1;
    float scale = 2.0f;
};

// Ein laufender Effekt in der Szene.
struct Effect {
    enum class Kind : uint8_t { Sprite, Emitter, Script };
    int32_t handle = 0;
    Kind kind = Kind::Sprite;
    SpriteLook look;          // Sprite
    ParticleEmitter emitter;  // Emitter (age setzt die Darstellung aus now - start)
    Vec3 pos;
    int32_t follow = 0;  // Figur, an der der Effekt hängt (Lage = Figur + offset)
    Vec3 offset;
    int64_t start = 0;
    int64_t end = -1;  // erster Takt, an dem er weg ist; -1 ohne Ende
    bool loop = false;
    // Script: Effektskript aus fxscrdef.sct an einer Figur (apply_effect_on_char) oder ohne Figur (Raum).
    FxTable table = FxTable::Misc;
    int script = -1;
    std::string source;  // Herkunft fürs Log ("play_3d_fx SJET", "Feuer Fläche")
};

struct Projectile {
    int32_t handle = 0;
    int32_t caster = 0;
    int32_t target = 0;  // 0: fliegt zum Punkt dest
    int orb = 0, level = 0;
    Vec3 pos, dest;
    int64_t start = 0;
    SpriteLook look;
    std::string model;  // Geschossmodell (extra.sct, chars/<name>/<name>.chr), leer = nur Bild
    bool beam = false;  // Blitz: Strahl, trifft im nächsten Takt
    int power = 0;      // > 0: Geschoss gegen Helden mit diesem Schaden (Feuerdämon, Rend)
};

// Was ein Held an Magie trägt.
struct HeroMagic {
    int orb = -1;               // ausgerüstete Kugel, -1 keine
    int level[kOrbCount] = {};  // gewählte Stufe je Kugel
    float mp_fraction = 0;      // Erholung unter einem Punkt
    int64_t ready_tick = 0;     // nächster Zauber frühestens dann
    int last_orb = -1;          // "Select Last Magic" (Handbuch S. 14, Taste 8)
};

// Ereignis für Tests und Log.
struct MagicEvent {
    enum class Kind : uint8_t { Cast, Fizzle, Hit, Heal, Slow, Defeat, AreaHit };
    Kind kind = Kind::Cast;
    int64_t tick = 0;
    int32_t actor = 0, other = 0;
    int orb = -1, level = 0, amount = 0;
    bool area = false;
};

class MagicSystem {
public:
    static constexpr int32_t kEffectBase = 0x00b00000;   // Kennungen der Effekte (play_3d_fx, 232, 246)
    static constexpr int32_t kFxTableBase = 0x00b80000;  // Werte der Spielvariablen *_fx_scripts (+ FxTable)

    explicit MagicSystem(GameSession& s);
    ~MagicSystem();

    // ---- Haken des Spielkerns ----
    void reset();       // neues Spiel (nach GameVars::clear): Spielvariablen der Effektskripte setzen
    void leave_room();  // Effekte und Geschosse des Raums weg
    void apply(const Command& c);
    void tick();
    uint64_t state_hash() const;
    // Spielstand (game/magic_state.cpp): ganzer Logikzustand. read_state wirft bei kaputten Daten; mit
    // apply = false nur prüfen, ohne etwas zu ändern.
    void write_state(std::vector<uint8_t>& out) const;
    void read_state(ByteView in, bool apply = true);

    // ---- Kugeln ----
    // Die Gruppe besitzt eine Kugel (es gibt nur je eine, Handbuch S. 11). Gegenstände übernimmt später der
    // Baustein Gegenstände; bis dahin geben Tests und -orbs sie hier.
    void give_orb(int orb, int uses = 0);
    bool has_orb(int orb) const { return owned_.count(orb) != 0; }
    int orb_uses(int orb) const;
    int orb_max_level(int orb) const;   // 0 bis 2 nach rules::orb_level
    bool equip(int32_t hero, int orb);  // false, wenn die Gruppe die Kugel nicht hat
    const HeroMagic* hero(int32_t handle) const;
    int equipped(int32_t handle) const;  // -1 keine
    int level(int32_t handle) const;     // Stufe der ausgerüsteten Kugel

    // Wirkt sofort (ohne Befehl): für Tests, Gegner und den Befehl CastSpell. Rückgabe false: keine Kugel, zu
    // wenig Magie, noch nicht bereit, Ziel fehlt.
    bool cast(int32_t caster, bool area, int32_t target, const Vec3& point);
    // Zauber aus einem Raumskript (30 char_cast_at_char, Exe 0x451090): ohne Kosten und Abklingzeit. orb < 0: die
    // Kugel des Gegnertyps aus chartemp.sct. false: Figur oder Ziel fehlt, oder keine Kugel.
    bool cast_scripted(int32_t caster, int32_t target, int orb, int level, bool area = false);
    int cost(int orb, int level, bool area) const;
    float area_radius(int orb, int level) const;

    // ---- Effekte für Raumskripte (GameApiImpl, engine/game/magic_api.cpp) ----
    // Feuerball eines Gegners (combat_demon.cpp): fliegt zu `to`, mit target verfolgt er die Figur.
    // record: Satz in damage.sct, der Schaden steht damit beim Abschuss fest.
    // orb: Aussehen und Element (0 Feuer, 1 Eis, 3 Blitz). speed: Weg je Takt, 0 = Feuerball.
    void enemy_bolt(int32_t caster, const Vec3& from, const Vec3& to, int32_t target, int record, int orb = 0,
                    int speed = 0);
    int32_t play_3d_fx(const std::string& name, const std::vector<Vec3>& points, const Vec3& dir, int param);
    int32_t play_tele_effect(const Vec3& pos);
    int32_t door_particles(int door, int intensity, int type, int time);
    int32_t apply_effect_script(FxTable table, int index, int32_t actor);
    bool remove_effect(int32_t handle);
    // Wert einer Spielvariablen *_fx_scripts -> Tabelle; false, wenn es keine ist.
    static bool fx_table_of(int32_t gamevar_value, FxTable& out);

    // Charged shot of a magic weapon (combat_shots.cpp) with looks and sounds of the orb of its element.
    static const SpriteLook& missile_look(int orb);
    void shot_leaves(int orb, const Vec3& at);
    void shot_lands(int orb, const Vec3& at);

    // Ein einmaliger Bildeffekt (Animation läuft durch und endet, Ende aus dem Animationsprogramm).
    int32_t add_sprite(const SpriteLook& look, const Vec3& pos, int32_t follow = 0, bool loop = false,
                       const std::string& source = std::string());

    // ---- Zustand für die Darstellung ----
    const std::vector<Effect>& effects() const { return effects_; }
    const std::vector<Projectile>& projectiles() const { return projectiles_; }
    float light_factor() const;           // 1 = normal; Effektskripte Befehl 7
    int fade_level(int32_t actor) const;  // -1 keine, 0 bis 7 (Befehl 13)
    int64_t now() const;
    const std::vector<MagicEvent>& events() const { return events_; }
    void clear_events() { events_.clear(); }
    bool enemy_ai = true;  // Gegner mit Kugel zaubern (Tests schalten ab)

    // Prüfhilfe: Gegner an einer Lage anlegen (sichtbar, wenn es die Figur gibt), Werte aus seinem Figurenskript.
    int32_t spawn_enemy(const std::string& id, const Vec3& pos);
    // Gegner besiegt (damage.cpp): Ereignis Defeat. animate (nur ohne CombatSystem): Todesanimation, dann verlässt er
    // den Raum. Mit CombatSystem läuft der Tod über CombatSystem::kill (ein Weg für Kampf und Magie).
    void note_defeat(int32_t actor, bool animate = true);
    // Besiegt: Actor::dead (Kampf) oder Todesanimation der Magie ohne CombatSystem.
    bool defeated(int32_t actor) const;

    // Länge eines Bildeffekts in Logiktakten (-1 Schleife).
    int64_t look_ticks(const SpriteLook& look);
    // Bild eines Effekts nach so vielen Logiktakten.
    int look_frame(const SpriteLook& look, int64_t ticks);

    const GameDatabase& db() const;

private:
    struct Pending {
        int32_t caster = 0, target = 0;
        int orb = 0, level = 0;
        bool area = false;
        Vec3 point;
        int64_t fire = 0;
    };

    const SpellInfo* spell(int orb) const;
    void start_cast(Actor& a, int32_t target, int orb, int level, bool area, const Vec3& point);
    const CharStats* stats(const Actor& a) const;  // Grundwerte aus charstat
    CharStats damage_stats(const Actor& a) const;  // laufende Werte für den Schaden
    HeroMagic& magic_of(int32_t handle);
    void regenerate(int64_t t);
    void fly_projectiles(int64_t t);
    void steer_to_target(Projectile& p) const;
    void update_effects(int64_t t);
    void follow_actor(Effect& e) const;
    void run_effect_script(Effect& e, int64_t t, const FxScriptTables& tables);
    void release(const Pending& p);
    void hit(const Projectile& p, const Vec3& at);
    void area_effect(int32_t caster, int orb, int level, const Vec3& center);
    void damage(int32_t caster, int32_t target, int orb, int level, bool area);
    void slow(int32_t target, int level);
    void heal(int32_t caster, int32_t target, int amount);
    void play_sound(const std::string& name, const Vec3& pos);
    void play_cast_anim(Actor& a, bool area);
    void enemy_casting();
    int enemy_orb(const Actor& a) const;
    int32_t next_handle() { return kEffectBase + next_++; }
    double roll();
    Vec3 actor_point(int32_t handle, float height, bool& ok) const;

    GameSession& s_;
    std::set<int> owned_;
    std::map<int, int> uses_;
    std::map<int32_t, HeroMagic> heroes_;
    std::vector<Effect> effects_;
    std::vector<Projectile> projectiles_;
    std::vector<Pending> pending_;
    std::map<int32_t, int64_t> dying_;   // Figur -> Takt, an dem sie den Raum verlässt
    std::map<int32_t, int64_t> slowed_;  // Figur -> Ende der Verlangsamung
    std::map<int32_t, int64_t> enemy_ready_;
    std::vector<MagicEvent> events_;
    std::map<std::string, int64_t> look_ticks_;
    std::unique_ptr<EffectSprites> sprites_;  // Bilddaten für Längen der Animationen (bei Bedarf)
    uint64_t rng_ = 0x2545f4914f6cdd1dull;
    int32_t next_ = 1;
};

}  // namespace silver::game

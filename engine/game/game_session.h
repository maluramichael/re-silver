#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/vec3.h"
#include "game/animation_set.h"
#include "game/command.h"
#include "game/room.h"
#include "game/sinks.h"
#include "script/game_vars.h"
#include "world/exits.h"

namespace silver {
class GameData;
class ScriptVm;
}  // namespace silver

namespace silver::game {

class GameApiImpl;
class SaveAccess;  // game/savegame.cpp: liest und setzt den ganzen Zustand für Spielstände
class DialogRunner;
class MagicSystem;
class CharScripts;
class Generators;
class CombatSystem;
class Camp;         // game/camp.h
class CharHistory;  // game/char_history.h
class Story;        // game/story.h: Raumwechsel aus Skripten, Karte, Filme, Spielende
struct SceneChange;

// Feste Taktrate der Logik (Begründung docs/module-spiel.md): ein Takt = ein Bild der Figurenanimationen =
// ein Durchlauf von Skript 1, script_time zählt Takte. Die Skripte warten in Animationsbildern (davhouse: nach
// play_char_anim "pfew" mit 22 Bildern is_local_timer_greater_than(20); "tyrosumn" 42 Bilder, Wartezeit 40),
// Bildrate: 30 je Sekunde, belegt an der Original-Exe (GOG 1.23): die Hauptschleife (0x4a9f90) ruft je Durchlauf
// einmal die Zustandsmaschine (0x4a7f30) und dann das Zeichnen (0x4a7720), das auf die Mindestzeit je Bild
// (Exe 0x006bcbb0, Startwert 0x21 = 33 ms) wartet; ein Schalter der Befehlszeile setzt sie auf 0 (unbegrenzt).
constexpr int kTicksPerSecond = 30;

enum class ActorState : uint8_t { Standing, Walking, Running, Action };

// Eine Figur im Raum. Logik allein: Lage, Weg, Zustand, Animationsname und -bild; das Zeichnen liest das.
struct Actor {
    int32_t handle = 0;                 // Kennung für die Skripte (nie 0)
    int32_t handle_id = 0;              // Figurnummer der Skripte (David 65536, get_char_handle), sonst eigene Nummer
    std::string id;                     // Kennung wie in create_char ("HDAVID", "nimp")
    const AnimationSet* set = nullptr;  // vorläufig (animation_set.h)
    // Another shape with its own skeleton and animations (game/werewolf.h), nullptr: his own. `set` stays who he is.
    const AnimationSet* look = nullptr;
    bool hero = false;
    bool enemy = false;
    // Co-op (game/party.cpp): number of the guest who leads this hero, 0 for everybody else.
    int player = 0;
    bool gone = false;       // hat den Raum verlassen (char_exit_door), wird nach dem Takt entfernt
    std::string stand_anim;  // Pfad unter silver/, leer = keiner
    uint32_t stand_frames = 1;
    std::string anim;  // laufende Animation (Pfad), leer = Ruhelage
    uint32_t anim_frames = 1;
    float frame = 0;        // Bild der laufenden Animation
    bool one_shot = false;  // play_char_anim: einmal, danach Stehen

    Vec3 position;
    float yaw = 0;           // Grad, 0 = Blick nach +z, 90 = nach +x (Konvention der Szene)
    std::vector<Vec3> path;  // Wegpunkte (Bodenpunkte), path_index = nächster
    size_t path_index = 0;
    bool ordered = false;  // Weg kommt aus einem Klick des Spielers (Laufziel-Ring)
    bool fly = false;      // gerade Linie ohne Laufnetz (fly_to_pos)
    bool running = false;  // set_char_running / set_char_walking, Klick: Doppelklick
    ActorState state = ActorState::Standing;
    int pending_exit = -1;       // läuft zu diesem Ausgang und geht hindurch
    int pending_unlock = -1;     // läuft ans Schloss dieses Ausgangs und schließt dort auf (jeder neue Weg: -1)
    int32_t follow = 0;          // Kennung der Figur, der sie folgt (char_follow_char), 0 keine
    std::vector<int> waypoints;  // Indizes in die Wegpunktliste des Raums (add_waypoint_to_char)
    size_t waypoint_index = 0;
    Vec3 move_dir;  // MoveDir dieses Takts
    bool move_dir_active = false;
    Vec3 face_point;  // Face of this tick
    bool face_active = false;

    // Lebenspunkte: eine Quelle für Kampf, Magie, Gegenstände und HUD (Schaden und Heilung über game/damage.h bzw.
    // CombatSystem, gespiegelt im Objektfeld character_stats_p + 28). Magie: geführt von MagicSystem.
    int32_t hp = 0, hp_max = 0, mp = 0, mp_max = 0;
    float time_scale = 1.0f;             // Zeitzauber (game/magic.h): Anteil von Geschwindigkeit und Animationstempo
    int32_t shield = 0, shield_max = 0;  // Schildstärke (CombatSystem), 0 = kein Schild

    // Kampf (engine/game/combat.h): hold = Einmal-Animation bleibt auf ihrem letzten Bild stehen (Tod), dead =
    // tot (zählt nicht mehr als im Raum), engaged = Kennung des Gegners, mit dem die Figur kämpft (Gefährten folgen
    // dann nicht dem primären Helden, Streifen ruhen).
    bool hold = false;
    bool dead = false;
    int32_t engaged = 0;

    bool moving() const { return !path.empty() || move_dir_active; }
    // Both hold for one tick only.
    void clear_held_commands() { move_dir_active = face_active = false; }
    const AnimationSet* body() const { return look ? look : set; }
    // Das Original ordnet eine Figur nach der Vorsilbe ihrer Kennung ein (belegt, 0x48a4e0): f Gegner, n Nebenfigur,
    // auch wenn create_enemy sie anlegt (Chronist "nchronicl").
    bool prefix(char c) const { return !id.empty() && (id[0] | 0x20) == c; }
    // Held mit Punkt am Ende ("hgrandad."): in der Heldenliste, aber nicht in der Gruppe (0x48a4e0). Er wechselt den
    // Raum mit David; kein Skript legt den Großvater nach davhouse neu an.
    bool companion() const { return prefix('h') && id.back() == '.'; }
};

// Teleportfeld für Helden (Funktion 153, Exe 0x50c950 "hero teleport", Takt 0x50ca20): wer das Feld betritt, steht am
// nächsten Ziel (atro: Aufzüge zwischen den Ebenen, palace/s_room_3 reihum).
struct HeroTeleport {
    Vec3 pad;
    float radius = 0;
    std::vector<Vec3> targets;
    uint32_t next = 0;
};

// Stand der Türregel je Raum (game/doors.cpp; Exe 0x6d6518, 0x6d650c, 0x6d6510, 0x6d6514).
struct DoorWatch {
    int32_t frames = 0;       // Takte seit dem Schließen
    int32_t index = 0;        // zuletzt geprüfter Gegner
    int32_t unreachable = 0;  // davon im laufenden Durchgang nicht erreichbar
    bool open = false;        // Türen sind geöffnet, bis wieder geschlossen wird
};

// Raumanimation (play_2d_anim, Funktion 160) an SMACKER_X/Y in Hintergrundpixeln (docs/module-video.md).
struct RoomAnim {
    int32_t handle = 0;
    std::string name;  // wie im Skript
    std::string path;  // levels/<gebiet>/<raum>/<name>.smk
    int x = 0, y = 0;
    bool loop = false;  // zweites Argument ungleich 0 (vermutet "on_repeat")
    int64_t start_tick = 0;
    int frames = 0;  // aus dem SMK-Kopf
    double frame_ms = 100;
    // Viertes Argument von 160: Satz im Datenabschnitt, Wort 0 steuert (vermutet, gno/teleroom "teleseat": das Skript
    // setzt es auf 1 und wartet auf -1): 0 = steht auf dem laufenden Bild (von Anfang an: dem ersten), sonst spielt
    // sie, die Logik schreibt -1, wenn eine Animation ohne Wiederholung zu Ende ist. flag_ptr 0 = ohne Satz.
    int32_t flag_ptr = 0;
    bool paused = false;
    // Takt des letzten Bildwechsels (Spielstand ab Version 14). In dieser Reihenfolge schreibt die Darstellung in den
    // Hintergrund (room_anims_in_draw_order): sonst läge nach dem Laden ein fertiges letztes Bild unter einer später
    // angelegten Animation (palace/s_room_2, palace/s_link, haven/h_oracle).
    int64_t drawn_tick = 0;
    // Zahl der Bilder, die bis `tick` gezeigt sind (1 = nur das erste).
    int64_t pictures(int64_t tick) const;
};

// Sichtfenster in Hintergrundpixeln. Breitbild und 4K später: die Logik nimmt keine feste Größe an, der Ausschnitt
// wird für jede Breite berechnet; Räume schmaler als die Sicht stehen mittig (negativer Ausschnitt = Rand).
struct Viewport {
    int width = 640;
    int height = 480;
};

struct PartyMember {
    int32_t handle = 0;
    bool selected = false;
};

// Ein Spielstand im Lauf: aktueller Raum, Gruppe, Figuren, Skript-VM, Spielvariablen. Ohne Fenster, ohne Uhr,
// deterministisch: gleicher Startraum und gleiche Befehle je Takt ergeben denselben Zustand (state_hash).
class GameSession {
public:
    struct Sinks {
        AudioSink* audio = nullptr;
        CombatSink* combat = nullptr;
        ItemSink* items = nullptr;
        DialogSink* dialog = nullptr;
        MovieSink* movie = nullptr;  // Filme und Spielende aus Skripten (game/story.h)
    };

    // Zwei Konstruktoren statt `Sinks sinks = Sinks()`: das Standardargument lehnt clang ab (tools/check.py, tidy).
    GameSession(const GameData& data) : GameSession(data, Sinks()) {}
    GameSession(const GameData& data, Sinks sinks);
    ~GameSession();
    GameSession(const GameSession&) = delete;
    GameSession& operator=(const GameSession&) = delete;

    // Neues Spiel: Raumzustände aus levels.sct, Start mit dem Vorspiel in verdante/dockside (Zustand 1, ohne David:
    // Fuge holt die Frauen, danach 230 nach verdante/davhouse Zustand 1, wo create_char("HDAVID") David anlegt).
    // Begründung docs/module-handlung.md (vermutet aus der Skriptlogik).
    static constexpr const char* kNewGameRoom = "verdante/dockside";
    static constexpr const char* kHomeRoom = "verdante/davhouse";  // act1: David und der Großvater
    void new_game();
    // Startwert des Zufalls (-autopilot-seed, Vorgabe 1): würfelt Kampf, Magie und Generatoren ab dem nächsten neuen
    // Spiel anders. Die Vorgabe lässt alle Generatoren bei ihren festen Startwerten (seed_salt() ist dann 0).
    void set_seed(uint32_t seed) { seed_ = seed; }
    uint32_t seed() const { return seed_; }
    uint32_t seed_salt() const { return (seed_ - 1u) * 2654435761u; }
    // Spiel in einem beliebigen Raum (Prüfen, -game gebiet/raum): Raumzustände aus levels.sct, Gruppe = David, in
    // `room`, Ankunft durch Ausgang `arrival_exit` (-1: Ankunft des ersten Ausgangs, sonst Mitte der größten
    // Bodenfläche). `state` > 0 setzt room_state des Raums vor dem Betreten (-state, Entwicklerwerkzeug).
    void start_in(const std::string& room, int arrival_exit = -1, int32_t state = 0);
    // Entwicklerwerkzeug (-goto im Eingabeskript): Gruppe sofort in `room`, room_state vorher auf `state` (> 0),
    // Ankunft ohne Tür (get_entry_door -1). Wie ein Raumwechsel aus einem Skript, nur zwischen zwei Takten.
    void debug_goto(const std::string& room, int32_t state = 0);
    // Entwicklerwerkzeug (var im Eingabeskript): Datenwort des laufenden Raumskripts setzen. Für Zwischensequenzen,
    // die auf noch fehlende Teile warten (Befehlslisten 277 der Figuren im Abspann, Kampf), docs/module-handlung.md.
    void debug_set_script_var(uint32_t word, int32_t value);
    // Handlung: Raumwechsel aus Skripten, Weltkarte, Filme, Spielende (game/story.h).
    Story& story() { return *story_; }
    // Truhen in verlassenen Räumen (game/char_history.h).
    const CharHistory& history() const { return *history_; }
    // Modell, mit dem die Figur gezeichnet wird: das eigene oder das aus Funktion 141.
    const std::string& model_of(const Actor& a) const;
    // Unsichtbare Figur (Funktion 170): nicht gezeichnet, nicht anklickbar.
    bool hidden(int32_t actor) const {
        return (vars_.object_field(actor, GameVars::kObject, GameVars::kObjectMarks) & GameVars::kObjectHidden) != 0;
    }
    // Gefährten, die im Rebellenlager warten (game/camp.h).
    Camp& camp() { return *camp_; }
    const Story& story() const { return *story_; }
    // Film aus einem Skript ist zu Ende (oder übersprungen): die Logik läuft weiter (MovieSink).
    void finish_movie();
    // Reise mit der Weltkarte zu Ort `place` (Index in story().map_places()); false, wenn sie nicht geht.
    bool travel(int place);
    void set_movie_sink(MovieSink* m);
    // Gruppengröße mit David (Einstellung, kein Zustand: reset_state und Spielstände lassen sie stehen).
    void set_party_limit(size_t n) { party_limit_ = n; }
    size_t party_limit() const { return party_limit_; }
    // Gefährten in die Gruppe nehmen (bis party_limit), Kennung wie in create_char ("hbeth"). Steht neben dem primären
    // Helden.
    int32_t add_hero(const std::string& id);
    // Gefährte verlässt die Gruppe (remove_char an einem Helden); der primäre Held bleibt, sonst David.
    // Zwischenszene oder Dialog (Eingabesystem 2 oder 4): die Gegner-KI ruht (Exe 0x4983d0, 0x45fe60, 0x456e60).
    bool enemies_paused() const { return input_system_ == 2 || input_system_ == 4; }
    void leave_party(int32_t handle);
    // Co-op (game/party.cpp, docs/coop.md): guests stand behind the heroes of the host in the party. The scripts
    // do not count them and they take no place away from a companion.
    int32_t add_guest(int player, const std::string& id);  // 0: not now (no room, no hero of the host)
    void remove_guest(int player);                         // his items go to the first hero
    void remove_guests();
    int32_t revive_guest(int player);  // a dead one stands beside the host again
    const Actor* guest(int player) const;
    size_t own_heroes() const;  // the party without the guests
    // Hero that obeys this player: 0 is the host with his primary hero.
    int32_t hero_of(int player) const;
    bool led_by_player(int32_t handle) const;  // not by the AI
    // Exit a hero stands at until the others are there too, -1 for none.
    int waiting_exit() const { return waiting_exit_; }
    // Gefährtenwahl (Dialog '+', Handbuch S. 15): Gruppe = David und diese Figuren (höchstens 2). Figuren aus dem
    // Raum werden Helden und folgen; abgewählte bleiben als Figuren im Raum.
    void set_companions(const std::vector<int32_t>& handles);

    void set_viewport(const Viewport& v);
    const Viewport& viewport() const { return view_; }

    // Befehl für den nächsten Takt.
    void submit(const Command& c) { queue_.push_back(c); }
    // What was submitted since the last tick, for somebody else to carry out (guest of a co-op game).
    std::vector<Command> take_commands() { return std::exchange(queue_, {}); }
    // Ein Logiktakt: Befehle, Figuren, Skript 1, Kamera, Raumwechsel.
    void tick();
    int64_t ticks() const { return tick_; }

    const GameData& data() const { return data_; }
    const Room& room() const { return *room_; }
    bool has_room() const { return room_ != nullptr; }
    const LevelTable& levels() const { return levels_; }
    const std::map<int32_t, Actor>& actors() const { return actors_; }
    const Actor* actor(int32_t handle) const;
    // Für Bausteine neben dem Kern, die Figuren ändern (Gegenstände: essen, trinken, Aufheben-Animation).
    Actor* mutable_actor(int32_t handle) { return find(handle); }
    // Figur zum Ändern (Schaden, Heilung: game/damage.h; Magie: game/magic.h). nullptr, wenn es sie nicht gibt.
    Actor* actor_mut(int32_t handle) { return find(handle); }
    // Magie und Effekte (game/magic.h, docs/module-magie.md).
    MagicSystem& magic() { return *magic_; }
    const MagicSystem& magic() const { return *magic_; }
    const std::vector<PartyMember>& party() const { return party_; }
    int primary() const { return primary_; }
    const Actor* primary_actor() const;
    const std::vector<RoomAnim>& room_anims() const { return room_anims_; }
    // Nach dem letzten Bildwechsel sortiert, das oberste Bild zuletzt.
    std::vector<const RoomAnim*> room_anims_in_draw_order() const;
    const std::string& music() const { return music_; }
    // Dialoge (docs/module-dialoge.md): Zustand für Darstellung und Tests.
    const DialogRunner& dialog() const { return *dialog_; }
    DialogRunner& dialog() { return *dialog_; }
    // Spricht ein Klick auf diese Figur sie an (Mund-Zeiger, Handbuch S. 15)?
    bool can_talk(int32_t handle) const;
    // Eingabesystem der Skripte (273/118): 4 während eines Dialogs; davhouse setzt 1, wenn der Spieler handeln soll,
    // und 2 in Zwischenszenen. Ob 2 die Eingabe sperrt, ist offen (docs/module-kampf.md); der Kern sperrt nicht.
    int32_t input_system() const { return input_system_; }
    // A script moves the camera (255, 256, 287, 288) and has not arrived yet.
    bool force_scrolling() const { return force_scroll_; }
    // Animation by name for the present shape of the figure. nullptr: none, a general human one does not fit the wolf.
    const AnimInfo* char_anim(const Actor& a, const std::string& name);
    // Plays an animation once, then the figure stands again.
    void play_once(Actor& a, const AnimInfo& info);
    GameVars& vars() { return vars_; }
    const GameVars& vars() const { return vars_; }
    CharacterLibrary& characters() { return chars_; }

    // Ausschnitt (linke obere Ecke in Hintergrundpixeln). Folgt dem primären Helden, Skripte können erzwingen.
    // Nur zum Zeichnen (game/wide_camera.h): anderen Ausschnitt einsetzen und danach mit demselben Aufruf zurück.
    void swap_view(Viewport& view, int& scroll_x, int& scroll_y) {
        std::swap(view_, view);
        std::swap(scroll_x_, scroll_x);
        std::swap(scroll_y_, scroll_y);
    }
    int scroll_x() const { return scroll_x_; }
    int scroll_y() const { return scroll_y_; }

    // Ausgang gesperrt? Türmerker (game/doors.cpp), Schloss, door_restriction_p (zeigt auf eine Liste von
    // Ausgangsnummern bis -1, davhouse act1: {0, 1, -1}; Handbuch S. 6: Tür mit Sperrzeichen) oder Ziel nicht in
    // levels.sct.
    bool exit_blocked(int exit) const;
    int32_t door_flags(int exit) const;  // Merkerwort des Ausgangs im laufenden Raum, 0 außerhalb 0..7
    // Lebende Gegner im Raum (Liste f, wie get_num_of_enemies) und ob der erste Held zu einem hinlaufen kann.
    std::vector<const Actor*> foes() const;
    bool reachable_by_party(const Actor& a) const;

    // Zähler je Skriptfunktion: von der Engine bedient / an einen Platzhalter (Sink) gegeben. Unbekanntes zählt
    // die NullApi (unhandled_counts).
    const std::map<uint32_t, uint64_t>& handled_counts() const { return handled_; }
    const std::map<uint32_t, uint64_t>& placeholder_counts() const { return placeholder_; }
    const std::map<uint32_t, uint64_t>& unhandled_counts() const;
    const ScriptVm& vm() const { return *vm_; }
    int room_changes() const { return room_changes_; }

    // Prüfsumme über den Zustand (Raum, Takt, Figuren, Gruppe, Ausschnitt, Spielvariablen) für Determinismus.
    uint64_t state_hash() const;

    // Kampf (Grundfassung CombatSystem, engine/game/combat.h; nullptr nur, wenn ein fremder Sink übergeben wurde).
    CombatSink& combat_sink() { return *sinks_.combat; }
    CombatSystem* combat() { return combat_; }
    const CombatSystem* combat() const { return combat_; }
    CharScripts& charscripts() { return *charscripts_; }  // Befehlslisten der Figuren (game/char_script.h)
    Generators& generators() { return *generators_; }     // Gegnergeneratoren (game/generators.h)
    AudioSink& audio_sink() { return *sinks_.audio; }

private:
    friend class GameApiImpl;
    friend class SaveAccess;
    friend class DialogRunner;
    friend class MagicSystem;
    friend class CharScripts;
    friend class Generators;
    friend class CombatSystem;
    friend class Story;
    friend class Camp;
    friend class CharHistory;

    void reset_state();
    void init_scene_fields();
    // change: Raumwechsel aus Skript, Karte oder Werkzeug (Zielzustand, feste Lage, Eingangstür), sonst nullptr.
    void enter_room(const std::string& name, int arrival_exit, bool place_party, const SceneChange* change = nullptr);
    void place_party(int arrival_exit);
    void place_party_at(const Vec3& pos);
    std::vector<int32_t> travellers() const;
    void apply(const Command& c);
    void use_exit(Actor& p, const Command& c);
    void select_hero(const Command& c);
    void cycle_hero();
    void set_shots(const Command& c);
    void update_actor(Actor& a);
    void steer(Actor& a);
    void step_along(Actor& a);
    void update_camera(bool snap);
    void update_room_anim_flags();
    // control_char_p der Skripte = gesteuerter Held (200 Fundstellen, rain/wiztower und der Chronist fragen danach).
    void update_control_char();
    bool is_foe(const Actor& a) const;
    void close_doors();   // Raumwechsel und neuer Gegner: kein Ausgang führt mehr (game/doors.cpp)
    void update_doors();  // je Takt
    // Geschoss fliegt von from nach to: true, wenn dort eine Fläche im Weg ist (game/room.h, shot_hit). Hat sie die
    // Art 18 bis 25, steht sie danach in global_collision_type.
    bool strike_along(const Vec3& from, const Vec3& to);
    void finish_path(Actor& a);
    void join_party(int32_t handle);  // not selected, before the guests
    void drop_guest(int32_t handle);
    void use_exit(const RoomExit& exit);
    void update_waiting_exit();
    void match_guest_levels();
    bool players_near(const RoomExit& exit) const;
    void set_anim(Actor& a, const std::string& path, uint32_t frames, bool one_shot);
    void stand(Actor& a);  // sets the standing animation of the present shape
    // backwards: the animation to play instead of the walk or run (backward_walk), nullptr for none
    void update_move_anim(Actor& a, const AnimInfo* backwards = nullptr);
    bool faces_point(const Actor& a) const;                          // game/hero_facing.cpp
    const AnimInfo* backward_walk(const Actor& a, const Vec3& way);  // game/hero_facing.cpp
    bool walk_to(Actor& a, const Vec3& target, bool straight = false);
    // He is turning into a werewolf or back: neither the player nor the fight moves him.
    bool held(const Actor& a) const;
    // handle 0 = neue Kennung, sonst die einer gemerkten Figur (game/char_history.h).
    Actor& create_actor(const std::string& id, const Vec3& pos, float yaw, int32_t enemy_type = -1, int32_t handle = 0);
    Actor* find(int32_t handle);
    int32_t david() const { return david_; }
    float speed(const Actor& a) const;

    const GameData& data_;
    Sinks sinks_;
    AudioSink null_audio_;
    CombatSink null_combat_;
    ItemSink null_items_;
    DialogSink null_dialog_;
    std::unique_ptr<CombatSink> own_combat_;  // CombatSystem, wenn kein Sink übergeben wurde
    CombatSystem* combat_ = nullptr;          // own_combat_ oder ein übergebenes CombatSystem
    MovieSink null_movie_;
    LevelTable levels_;
    CharacterLibrary chars_;
    GameVars vars_;
    std::unique_ptr<GameApiImpl> api_;
    std::unique_ptr<DialogRunner> dialog_;
    std::unique_ptr<MagicSystem> magic_;
    std::unique_ptr<Generators> generators_;    // Gegnergeneratoren (164, 165, game/generators.h)
    std::unique_ptr<CharScripts> charscripts_;  // Befehlslisten der Figuren (263, 277, game/char_script.h)
    std::unique_ptr<Story> story_;
    std::unique_ptr<Camp> camp_;
    std::unique_ptr<CharHistory> history_;
    std::unique_ptr<ScriptVm> vm_;
    std::unique_ptr<Room> room_;
    Viewport view_;

    std::map<int32_t, Actor> actors_;
    std::vector<PartyMember> party_;
    size_t party_limit_ = 3;
    int primary_ = 0;
    int32_t david_ = 0;
    int32_t next_handle_ = 1;
    int32_t next_handle_id_ = 1000;
    std::vector<Command> queue_;
    std::vector<RoomAnim> room_anims_;
    std::vector<Vec3> waypoints_;
    std::vector<HeroTeleport> teleports_;
    void use_teleport(Actor& a, Vec3 before);
    DoorWatch doors_;
    // Raumgedächtnis (7, 216, 77, 124, 191, 192): je Raum und Kennung drei Werte. Satz der Skripte: {id, a, b, c}
    // (docs/module-handlung.md). Gilt das ganze Spiel.
    std::map<std::pair<std::string, int32_t>, std::array<int32_t, 3>> room_memory_;
    std::string music_;
    // Laufende Töne in Schleife (play_loaded_sound mit Modus -1), damit ein geladener Spielstand die Raumgeräusche
    // wieder anwirft, ohne Skript 0 erneut auszuführen (docs/module-ablauf.md). Schlüssel: Kennung des Tons.
    struct LoopSound {
        int32_t set = 0, number = 0;
        bool has_pos = false;
        Vec3 pos;
    };
    std::map<int32_t, LoopSound> loop_sounds_;
    int64_t tick_ = 0;
    uint32_t seed_ = 1;
    int scroll_x_ = 0, scroll_y_ = 0;
    bool force_scroll_ = false;
    int force_x_ = 0, force_y_ = 0;
    int32_t force_speed_ = 0;   // Kamerafahrt 287/288: Pixel je Takt in 16.16, 0 = Zwangsrollen (255)
    int32_t force_follow_ = 0;  // Figur, hinter der die Fahrt herfährt
    int64_t local_timer_ = 0;   // Takt des letzten reset_local_timer (213, belegt 0x4a1570: ein Zähler für alles)
    int32_t input_system_ = 1;
    std::string pending_room_;
    int pending_arrival_ = -1;
    int waiting_exit_ = -1;
    int32_t waiting_hero_ = 0;
    int room_changes_ = 0;
    std::map<uint32_t, uint64_t> handled_, placeholder_;
};

}  // namespace silver::game

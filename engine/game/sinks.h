#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"

namespace silver {
class GameVars;
}

namespace silver::game {

// Schmale Schnittstellen vom Spielkern zu Bausteinen, die (noch) nicht zur Logik gehören. Die Logik ruft sie,
// bekommt aber nichts zurück, was ihren Ablauf bestimmt: so bleibt sie deterministisch und ohne Fenster
// (Koop-Vorarbeit, docs/xp-build.md). Jede Schnittstelle hat eine Grundfassung, die nur zählt.

// Ton und Musik. Kennungen vergibt die Logik (deterministisch), der Empfänger ordnet sie seinen eigenen zu.
class AudioSink {
public:
    virtual ~AudioSink() = default;
    // play_loaded_sound (162): Tonnummer `number` (ab 1) aus Satz `set`, `loop` bei Modus -1. `has_pos`/`pos`:
    // Ort im Raum, falls das Skript einen nennt (Bedeutung des vierten Arguments vermutet).
    virtual void play_sound(int32_t /*handle*/, int32_t /*set*/, int32_t /*number*/, bool /*loop*/, bool /*has_pos*/,
                            const Vec3& /*pos*/) {}
    // Ton nach Dateiname unter sound/ ("fireball", ohne Endung), für Zauber (engine/game/magic.h), deren Töne
    // nicht über sfxdefs.sct laufen (Zuordnung nach Dateinamen, vermutet).
    virtual void play_file(int32_t /*handle*/, const std::string& /*name*/, bool /*has_pos*/, const Vec3& /*pos*/) {}
    virtual void stop_sound(int32_t /*handle*/) {}
    virtual void set_volume(int32_t /*handle*/, int32_t /*volume*/) {}
    // play_bgm (200) mit Namen wie "VERDANTE", leerer Name = Musik aus (stop_bgm, 88).
    virtual void play_music(const std::string& /*name*/) {}
    // Raum verlassen: alle Raumgeräusche (nicht die Musik) beenden.
    virtual void stop_room_sounds() {}
    // Sprache einer Dialogzeile: WAV relativ zu silver/ (speech_file, docs/module-ton.md). Beenden mit stop_sound.
    // Die Logik rechnet die Dauer selbst aus dem Dateikopf (docs/module-dialoge.md), der Empfänger spielt nur.
    virtual void play_speech(int32_t /*handle*/, const std::string& /*path*/) {}
    // Kampfgeräusch: sound/<name>.wav (Schwert, Treffer, Schreie; Zuordnung in engine/game/combat_sounds.cpp).
    virtual void play_named(const std::string& /*name*/, bool /*has_pos*/, const Vec3& /*pos*/) {}
};

class GameSession;

// Kampf (docs/module-kampf.md). Anders als die übrigen Sinks gehört der Kampf zur Spiellogik: die Grundfassung
// ist CombatSystem (engine/game/combat.h), das GameSession selbst anlegt, wenn kein eigener Sink übergeben wird;
// Tests können eine abgeleitete Fassung übergeben. Die Session meldet Figuren, Takte und Befehle; Skriptfunktionen
// des Kampfs, die GameApiImpl nicht selbst bedient, landen in script_call.
class CombatSink {
public:
    virtual ~CombatSink() = default;
    // Einmal aus dem Konstruktor der Session.
    virtual void attach(GameSession& /*session*/) {}
    // Figurenname für einen Gegnertyp (create_enemy), wie ein create_char-Name ("fsgrunt"); leer = unsichtbar.
    virtual std::string enemy_character(int32_t /*enemy_type*/) { return std::string(); }
    // Figur angelegt (create_char, create_enemy, Gruppe). enemy_type -1 bei Figuren ohne Gegnertyp.
    virtual void actor_created(int32_t /*handle*/, int32_t /*enemy_type*/) {}
    // Angriff: Befehl des Spielers (Command::Action, Ziel 0 = automatisch) oder char_attack aus dem Skript
    // (action 0 = "greife an, bis anders befohlen").
    virtual void attack(int32_t /*attacker*/, int32_t /*target*/, int /*action*/) {}
    // Befehl mit Blickpunkt (klassisch: Strg plus Klick auf den Boden).
    virtual void attack_at(int32_t attacker, int32_t target, int action, const Vec3& /*point*/) {
        attack(attacker, target, action);
    }
    // F5 bis F8 (Handbuch S. 7, automatisches Feuern): Schüsse, die der Held selbst abgeben darf, solange der Spieler
    // einen anderen Helden führt; -1 unbegrenzt (F8), sonst 1, 3, 5.
    virtual void set_auto_shots(int32_t /*hero*/, int /*shots*/) {}
    virtual void effect(uint32_t /*function*/, const int32_t* /*args*/, size_t /*argc*/) {}
    // Neuer Raum betreten (alle Nicht-Helden sind entfernt).
    virtual void room_entered() {}
    // Ein Takt, vor dem Bewegen der Figuren.
    virtual void tick() {}
    // Skriptfunktion, die GameApiImpl nicht überschreibt: true und result, wenn der Kampf sie bedient.
    virtual bool script_call(uint32_t /*function*/, const int32_t* /*args*/, size_t /*argc*/, int32_t& /*result*/) {
        return false;
    }
};

class GameSession;
class GameApiImpl;
struct Actor;
struct Command;

// Gegenstände: Rucksack, Ausrüstung, Gegenstände im Raum, Schlösser (docs/module-gegenstaende.md). Anders als die
// übrigen Schnittstellen bestimmt sie den Ablauf der Skripte mit (create_item, get_char_item_if_equiped liefern
// Kennungen, auf die die Skripte verzweigen); die Umsetzung ItemSystem (game/items_system.h) ist darum selbst
// deterministisch und ohne Fenster. Grundfassung: nichts bedient, kein Schloss.
class ItemSink {
public:
    virtual ~ItemSink() = default;
    // Skriptfunktion der Gruppe Gegenstand. true = bedient, Rückgabe in result; false = der Kern zählt sie als
    // Platzhalter und gibt sie an die NullApi.
    virtual bool item_call(GameSession& /*s*/, const GameApiImpl& /*api*/, uint32_t /*function*/,
                           const int32_t* /*args*/, size_t /*argc*/, int32_t& /*result*/) {
        return false;
    }
    // create_char mit Vorsilbe i ("iapple"): keine Figur, sondern ein Gegenstand am Boden. model_name = Kennung ohne
    // das i, wie Wort 8 der item_table. Rückgabe Kennung des Gegenstands, 0 = keiner dieses Namens (dann bleibt es
    // eine Figur).
    virtual int32_t spawn_ground_item(GameSession& /*s*/, const std::string& /*model_name*/, const Vec3& /*pos*/) {
        return 0;
    }
    // Kampf (Karte 3294): Angriffscode des ausgerüsteten, aufgeladenen Spezialangriffs des Helden (0x30014 + Nummer),
    // 0 = keiner oder noch nicht geladen; special_fired entlädt ihn.
    virtual int special_code(const GameSession& /*s*/, const Actor& /*hero*/) const { return 0; }
    virtual void special_fired(GameSession& /*s*/, const Actor& /*hero*/) {}
    // Fernkampf: ein Schuss. false = keine Munition (der Held feuert nicht); gesperrt wird nur bei Helden.
    virtual bool consume_shot(GameSession& /*s*/, const Actor& /*hero*/, int /*ranged_item*/) { return true; }
    // Kugel einer Figur, die nicht zur Gruppe gehört (Skripte geben sie mit add_item_to_char): Nummer 0 bis 7 und
    // Stufe 0 bis 2, für die Zauber aus Raumskripten (30). false = sie trägt keine.
    virtual bool actor_orb(int32_t /*actor*/, int& /*orb*/, int& /*level*/) const { return false; }
    // The hero wears the amulet of the werewolf (flag 0x10000000 of the original): no orders for shots and spells.
    virtual bool hero_transformed(const GameSession& /*s*/, const Actor& /*hero*/) const { return false; }
    // He is changing his shape right now and obeys nobody (flag 0x8000000).
    virtual bool hero_changing(const GameSession& /*s*/, const Actor& /*hero*/) const { return false; }
    // The magic weapon in the hero's hand (items 73 to 75, hammer 100): None = he holds none, Ready = enough charge for
    // a shot (exe 0x5113f0). shot_charge takes the charge of one shot (0x5111e0) or gives it back (0x47c3d0).
    enum class WeaponCharge : uint8_t { None, Empty, Ready };
    virtual WeaponCharge weapon_charge(const GameSession& /*s*/, const Actor& /*hero*/) const {
        return WeaponCharge::None;
    }
    enum class ShotCharge : uint8_t { Take, GiveBack };
    virtual void shot_charge(GameSession& /*s*/, const Actor& /*hero*/, int /*item*/, ShotCharge /*what*/) {}
    // A hero dies or loses consciousness, before his animation.
    virtual void hero_falls(GameSession& /*s*/, Actor& /*hero*/) {}
    // Nach jedem Takt (Aufheben am Ziel, Anzeigen, Figuren, die mit Gegenständen verschwinden).
    virtual void tick(GameSession& /*s*/) {}
    // Order of a player about items (UseItem to CancelPickUp in game/command.h) for this hero. false: nothing happened.
    virtual bool order(GameSession& /*s*/, int32_t /*hero*/, const Command& /*c*/) { return false; }
    // Everything one hero carries goes to another (ItemSystem::hero_key), a co-op guest leaves.
    virtual void hand_over(const std::string& /*from*/, const std::string& /*to*/) {}
    // Neuer Gegner: die Gegenstände seines Typs (chartemp.sct), die er beim Tod fallen lässt.
    virtual void enemy_created(const GameSession& /*s*/, int32_t /*actor*/, int32_t /*enemy_type*/) {}
    // Neues Spiel, nach den Raumfeldern aus levels.sct: die Türen der Schlösser verschließen.
    virtual void lock_doors(GameVars& /*vars*/) const {}
    // Verschlossener Ausgang (Türmerker Bit 0).
    virtual bool exit_locked(const GameSession& /*s*/, int /*exit*/) const { return false; }
    // Klick auf einen verschlossenen Ausgang: true, wenn die Gruppe ihn jetzt aufschließen kann; at = Schloss.
    virtual bool unlock_point(GameSession& /*s*/, int /*exit*/, Vec3& /*at*/) { return false; }
    // Der Held ist am Schloss angekommen.
    virtual void unlock(GameSession& /*s*/, int32_t /*hero*/, int /*exit*/) {}
    // Spielstand (game/savegame.cpp): eigener Zustand als Binärform. save_state liefert false, wenn es nichts zu
    // speichern gibt; check_state wirft bei unlesbaren Daten, ohne etwas zu ändern; load_state setzt ihn.
    virtual bool save_state(std::vector<uint8_t>& /*out*/) const { return false; }
    virtual void check_state(ByteView /*in*/) const {}
    virtual void load_state(ByteView /*in*/) {}

    // Für den Kampf (game/combat.h): Ausrüstung eines Helden aus dem Rucksack. true = die Senke führt die Ausrüstung
    // dieser Figur (dann gilt nur sie, auch "nichts ausgerüstet"); false = der Kampf nimmt seine eigene (Grundwaffe aus
    // fn_84, Gegner aus chartemp.sct). Gegenstandsnummern -1 = keiner; shield_strength -1 = volle Stärke.
    struct HeroEquipment {
        int weapon = -1, ranged = -1, shield = -1;
        int shield_strength = -1;
    };
    virtual bool hero_equipment(const GameSession& /*s*/, const Actor& /*hero*/, HeroEquipment& /*out*/) const {
        return false;
    }
    // Der Schild des Helden hat im Kampf Stärke verloren (0 = zerbrochen, Handbuch S. 11).
    virtual void shield_worn(GameSession& /*s*/, const Actor& /*hero*/, int /*strength*/) {}
};

// Dialoge: Meldungen der Dialoglogik (game/dialog_runner.h, docs/module-dialoge.md). Der Zustand liegt in der
// Session (GameSession::dialog()), die Darstellung liest ihn je Bild; diese Meldungen sind für Protokoll, Tests und
// spätere Empfänger (Koop: an Mitspieler senden). Nichts davon wirkt auf die Logik zurück.
class DialogSink {
public:
    virtual ~DialogSink() = default;
    virtual void dialog_started(const std::string& /*event*/, const std::string& /*trigger*/,
                                const std::string& /*topic*/) {}
    // Neue Zeile: Antwortname, Sprecher, Sprachdatei (leer ohne Sprache).
    virtual void dialog_line(const std::string& /*reply*/, const std::string& /*speaker*/,
                             const std::string& /*speech*/) {}
    virtual void dialog_break(int32_t /*number*/) {}
    virtual void dialog_ended(const std::string& /*event*/) {}
};

// Filme und Spielende aus den Raumskripten (game/story.h, docs/module-handlung.md): play_movie (203, Smacker) und
// play_avi (204) melden den Film relativ zu silver/ ("intro/boat2.smk", "intro/out2.avi"); die Logik steht, bis die
// Ansicht GameSession::finish_movie() ruft (kein Takt, deterministisch). end_game (38) meldet das Ende; danach steht
// die Logik ganz. Der Spielablauf (app/game_shell, ShellFlow) spielt die Filme und zeigt nach dem Ende Abspann und
// Hauptmenü. Grundfassung: nichts (wer keine Filme zeigt, ruft finish_movie selbst).
class MovieSink {
public:
    virtual ~MovieSink() = default;
    virtual void play_movie(const std::string& /*rel*/) {}
    virtual void game_completed() {}
};

}  // namespace silver::game

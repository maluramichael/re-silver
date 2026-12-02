#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/vec3.h"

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
    virtual void play_sound(int32_t /*handle*/, int32_t /*set*/, int32_t /*number*/, bool /*loop*/, bool /*has_pos*/, const Vec3& /*pos*/) {}
    virtual void stop_sound(int32_t /*handle*/) {}
    virtual void set_volume(int32_t /*handle*/, int32_t /*volume*/) {}
    // play_bgm (200) mit Namen wie "VERDANTE", leerer Name = Musik aus (stop_bgm, 88).
    virtual void play_music(const std::string& /*name*/) {}
    // Raum verlassen: alle Raumgeräusche (nicht die Musik) beenden.
    virtual void stop_room_sounds() {}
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

// Gegenstände: Kreismenü, Inventar, Gegenstände im Raum. Platzhalter.
class ItemSink {
public:
    virtual ~ItemSink() = default;
    virtual void item_event(uint32_t /*function*/, const int32_t* /*args*/, size_t /*argc*/) {}
};

// Dialoge (start_dialog 75 und Verwandte). Platzhalter: die Oberfläche (engine/ui/dialog_box) wird in der
// nächsten Runde angebunden; bis dahin gilt ein Dialog als sofort beendet.
class DialogSink {
public:
    virtual ~DialogSink() = default;
    virtual void start_dialog(const std::string& /*event*/, const std::string& /*trigger*/) {}
    virtual void dialog_event(uint32_t /*function*/, const int32_t* /*args*/, size_t /*argc*/) {}
};

}  // namespace silver::game

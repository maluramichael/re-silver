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
};

// Kampf: Gegner anlegen, Angriffe, Effekte. Platzhalter, die nächste Runde füllt ihn (Gegnertabelle aus
// engine/gamedata). Rückgabe: Kennung einer Figur nach Art eines create_char-Namens ("fimp"), damit der Kern eine
// sichtbare Figur anlegen kann; leer = unsichtbare Figur (nur Lage, damit Skripte mit ihr weiterarbeiten).
class CombatSink {
public:
    virtual ~CombatSink() = default;
    virtual std::string enemy_character(int32_t /*enemy_type*/) { return std::string(); }
    virtual void attack(int32_t /*attacker*/, int32_t /*target*/, int /*action*/) {}
    virtual void effect(uint32_t /*function*/, const int32_t* /*args*/, size_t /*argc*/) {}
};

class GameSession;
class GameApiImpl;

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
    // Nach jedem Takt (Aufheben am Ziel, Anzeigen, Figuren, die mit Gegenständen verschwinden).
    virtual void tick(GameSession& /*s*/) {}
    // Ausgang mit Schloss, das noch nicht aufgeschlossen ist (chars/door_key.sct).
    virtual bool exit_locked(const GameSession& /*s*/, int /*exit*/) const { return false; }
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

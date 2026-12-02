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
    // Ton nach Dateiname unter sound/ ("fireball", ohne Endung), für Zauber (engine/game/magic.h), deren Töne
    // nicht über sfxdefs.sct laufen (Zuordnung nach Dateinamen, vermutet).
    virtual void play_file(int32_t /*handle*/, const std::string& /*name*/, bool /*has_pos*/, const Vec3& /*pos*/) {}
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

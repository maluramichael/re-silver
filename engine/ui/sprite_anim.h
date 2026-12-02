#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/sprite_sheet.h"

namespace silver::ui {

// Spielt das Animationsprogramm eines SPR ab (docs/module-oberflaeche.md, Abschnitt Animationen).
//
// Ein Animationsdatensatz ist: Bildzahl, Verzögerung, Indexzahl, erstes Bild, ?, dann die Indexliste. Die Liste
// ist ein Programm, Werte ab 0 sind Bildnummern, negative Werte Befehle. Gedeutet an allen 116 Programmen der
// 22 SPR mit Animationen (tests/test_ui.cpp zählt sie):
//   -1 n  Sprung zum Wort n des Datensatzes. Der Datensatz hat 5 Kopfwörter, n = 5 ist also der erste Eintrag
//         der Liste. Stimmig an allen 62 Vorkommen: 54-mal n = 5 hinter Listen ohne Vorspann, in glass.spr
//         8-mal n = 6 hinter dem Vorspann -7 (der Sprung übergeht ihn). Aufbau belegt, die Schleife vermutet.
//   -4    Halt: das letzte Bild bleibt stehen (52-mal, immer am Ende; vermutet).
//   -7    nur in glass.spr am Anfang aller 8 Programme, ohne Argument (Indexzahl 11 = -7 + 8 Bilder + -1 6).
//         Bedeutung offen; der Spieler übergeht ihn.
//   Ende ohne Befehl (piepower.spr, 2 Programme aus nur einem Bild): wie Halt.
// "Bildzahl" ist die Zahl der Bildeinträge ohne Befehle (belegt an allen; spinall.spr nennt 74 Einträge bei nur
// 30 Bildern, der Spieler zeigt für ungültige Nummern -1).
// Zeitbasis (vermutet): ein Bild bleibt "Verzögerung" Takte stehen, 60 Takte je Sekunde.
class SpriteAnimPlayer {
public:
    static constexpr double kTicksPerSecond = 60.0;

    SpriteAnimPlayer() = default;
    SpriteAnimPlayer(const SpriteAnim& anim, size_t frame_count);

    // Stellt die Animation auf Zeitpunkt t (Sekunden seit Start der Animation).
    void set_time(double seconds);
    // Rückt um eine Zahl von Takten weiter.
    void advance_ticks(uint64_t ticks);
    int frame() const { return frame_; }  // aktuelle Bildnummer, -1 wenn keine gültige
    bool halted() const { return halted_; }
    uint32_t delay() const { return delay_; }
    // Befehle, die beim Abspielen gesehen wurden (zur Prüfung): Wert -> Anzahl.
    const std::vector<int32_t>& unknown_commands() const { return unknown_; }

    // Führt das Programm bis zum nächsten Bild aus und gibt die Folge der ersten n Bilder zurück (Prüfhilfe).
    static std::vector<int> sequence(const SpriteAnim& anim, size_t frame_count, size_t n);

private:
    void restart();
    void step();  // zum nächsten Bild

    std::vector<int32_t> program_;
    size_t frames_in_sheet_ = 0;
    uint32_t delay_ = 1;
    size_t pc_ = 0;
    int frame_ = -1;
    bool halted_ = false;
    uint64_t tick_ = 0;
    uint64_t tick_in_frame_ = 0;
    std::vector<int32_t> unknown_;
};

}  // namespace silver::ui

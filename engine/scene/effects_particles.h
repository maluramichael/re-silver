#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/vec3.h"
#include "scene/effects_sprite.h"

namespace silver {

struct RoomGeometry;

// Teilchen-Effekte (docs/module-magie.md, Abschnitt 3D-Effekte): die Raumeffekte aus play_3d_fx (244) und
// set_door_particle_effect (64), der Teleporteffekt (232) und die Flächenzauber. Die Namen der 3D-Effekte stehen in
// den Raumskripten ("RAIN", "SNOW", "DRIP", "FIRE", "SJET", "FHOLE", ...; Liste der in der Exe bekannten Namen in
// silver-sct docs/catalog/3d_fx.md, nur gelesen). Wie das Original sie zeichnet, steht in keiner Datei (vermutet:
// fest in der Exe); Aussehen, Zahl, Geschwindigkeit und Dauer der Teilchen hier sind eigene Wahl, gebaut aus den
// Bildern der Effektblätter. Belegt ist nur, welche Argumente die Skripte übergeben (Test magic_script_effects).
//
// Ohne Zustand: jedes Teilchen ist eine Funktion von (Saat, Nummer, Alter in Takten), so dass dieselbe Lage zum
// selben Takt dasselbe Bild ergibt (Koop und Bildbelege reproduzierbar).
struct ParticleEmitter {
    std::string name;          // groß geschrieben wie im Skript, eigene: "AREA", "DOOR", "TELE", "HEAL"
    std::vector<Vec3> points;  // RAIN/SNOW: zwei Ecken eines Quaders; DRIP: Quellen; sonst Punkt 0
    Vec3 dir;                  // SJET: Richtung (Skript: {0, 100, 0}, {-47, 89, 0}, ...)
    int param = 0;             // viertes Argument von play_3d_fx; AREA: Kugel 0 bis 7; DOOR: Art 0 bis 3
    float radius = 0;          // AREA: Halbmesser in Raumeinheiten
    int intensity = 0;         // DOOR: Stärke (zweites Argument von 64)
    uint32_t seed = 1;
    int64_t age = 0;        // Takte seit Start (30 je Sekunde)
    int64_t duration = -1;  // Takte, -1 ohne Ende; nach dem Ende entstehen keine neuen Teilchen
};

// Effektnamen, für die es ein eigenes Teilchenbild gibt; andere zeigen ein allgemeines Funkeln.
bool known_particle_effect(const std::string& name);

// Erzeugt die Billboards und Striche zum Alter des Emitters. geo darf nullptr sein (dann fallen Tropfen und Regen
// 1.400 Einheiten tief).
void build_particles(const ParticleEmitter& e, EffectSprites& sheets, const RoomGeometry* geo,
                     std::vector<EffectSprite>& sprites, std::vector<EffectLine>& lines);

// Wie lange Teilchen nach dem Ende des Emitters noch sichtbar sind (Takte).
int64_t particle_tail_ticks(const std::string& name);

}  // namespace silver

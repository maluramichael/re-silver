#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace silver {

// Animation chars/**/*.anm und chars/david/*.an2 (gleicher Aufbau). Eigene Befunde, keine fremde Quelle
// (silvie liest ANM nicht), Belege in docs/module-figuren.md und tests/test_model_anim.cpp.
//   Kopf 14 x u32: Art (0 bis 6, Bedeutung offen), letzte Bildnummer, Schleife (0/1), Knotenzahl (vermutet:
//   Zahl der bewegten Knoten, nicht immer gleich dem CHR), Zahl der Lage-, Dreh- und Größenspuren, 7 x 0.
//   Dann drei Versatzlisten (je u32, relativ zum Datenanfang direkt hinter den Listen), dann die Spuren.
//   Spur: u8 Art (0 Lage, 1 Drehung, 2 Größe; gleich der Liste), u8 Knotenindex ins Skelett des CHR,
//   u8 Schlüsselzahl (höchstens 75 gesehen), u8 ? (0, nur in den drei knockdwn.anm Zeichenreste 'O' und 'T'),
//   dann die Schlüssel: u32 Bildnummer und
//     Lage, Größe: f32[3]
//     Drehung:     f32[3] Achse, s32 Winkel in 1/256 Grad, f32[4] Quaternion x, y, z, w (Länge 1, absolut).
//                  Achse und Winkel beschreiben die Drehung seit dem vorigen Schlüssel: q = q_vorher * Delta
//                  (Art der 3D-Studio-Schlüssel); gelesen wird nur das Quaternion.
// Abweichungen (alle belegt): 11 Dateien bestehen nur aus dem Kopf (keine Spuren), 4 Dateien in chars/pig
// haben einen anderen Aufbau (Feld 3 = 20, keine Versatzlisten).
// 86 files (gbee/beefly.anm, stag/strut.anm, chiaro/knockdwn.anm ...) hold every number that is a float elsewhere
// as 16.16 fixed point. Read that way all their rotations have length 1, read as float none has. Keys that fit neither
// are dropped, the game has none.
struct AnimVecKey {
    uint32_t frame = 0;
    float v[3] = {};
};

struct AnimRotKey {
    uint32_t frame = 0;
    float axis[3] = {};
    int32_t delta_angle = 0;    // 1/256 Grad, Drehung um axis seit dem vorigen Schlüssel
    float q[4] = {0, 0, 0, 1};  // x, y, z, w
};

struct AnimVecTrack {
    uint8_t node = 0;
    std::vector<AnimVecKey> keys;
};

struct AnimRotTrack {
    uint8_t node = 0;
    std::vector<AnimRotKey> keys;
};

struct Animation {
    uint32_t kind = 0;        // Kopffeld 0, Bedeutung offen
    uint32_t last_frame = 0;  // höchste Bildnummer (kein Schlüssel liegt dahinter, belegt)
    uint32_t loop = 0;        // 1 bei Dauerschleifen (stdstill, walk), vermutet
    uint32_t node_count = 0;
    std::vector<AnimVecTrack> positions;
    std::vector<AnimRotTrack> rotations;
    std::vector<AnimVecTrack> scales;
    bool fixed_point = false;      // numbers were stored as 16.16
    bool other_layout = false;     // chars/pig/*.anm: Aufbau unbekannt, keine Spuren gelesen
    size_t tracks_with_byte3 = 0;  // Spuren mit Byte 3 ungleich 0 (nur knockdwn.anm)
    size_t dropped_keys = 0;       // verworfene Schlüssel (NaN, kein Einheitsquaternion)
};

Animation parse_animation(ByteView file);

// Zustand eines Knotens zu einer (gebrochenen) Bildnummer: Lage und Größe linear, Drehung per Slerp zwischen
// den Schlüsseln; vor dem ersten und nach dem letzten Schlüssel gilt der jeweilige Randwert.
struct AnimSample {
    bool has_pos = false, has_rot = false, has_scale = false;
    float pos[3] = {};            // Lage wie in der Datei
    float pos_first[3] = {};      // Lage im ersten Schlüssel der Spur
    float rot[4] = {0, 0, 0, 1};  // in den Achsen der Engine (y oben), umgerechnet aus der Datei, siehe .cpp
    float scale[3] = {1, 1, 1};   // wie in der Datei (98 % gleichmäßig; Achsen bei ungleichmäßiger Größe offen)
};

// Je Knoten (Index ins CHR-Skelett) ein Zustand; Knoten ohne Spur haben has_* = false.
std::vector<AnimSample> sample_animation(const Animation& anim, size_t node_count, float frame);

}  // namespace silver

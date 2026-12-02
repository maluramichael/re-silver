#pragma once
#include <cstdint>
#include <vector>

#include "assets/room_data.h"

namespace silver {

// Laufdaten eines Raums aus Abschnitt 4 der PAK (Geometrie), eigene Deutung. Befunde und Belege:
// docs/module-navigation.md, Prüfung an allen 308 PAK in tests/test_navigation.cpp.
//
// Teile, die RoomGeometry (assets/room_data.h) roh aufbewahrt:
//   header_rest (ab 0x2c): u32 erste Türfläche, dann 8 feste Plätze zu 128 Byte für Türsätze (Zahl K bei 0x28,
//                          bei K > 8 nur 8 gespeichert: palace/s_room_2 hat K = 10)
//   tail (nach den Ecken): D Ebenennormalen (f32[3], D = Zahl bei 0x438, Index = RoomFace::group),
//                          E Sätze zu 60 Byte (E = Zahl bei 0x440, Inhalt offen),
//                          Kopf 11 x u32: Bodenzahl, Randkanten R, Stufen S, Übergänge P, 0, Zeiger
//                          P Übergänge zu 36 Byte, R Randkanten zu 40 Byte, S Stufen zu 48 Byte,
//                          danach Knotensätze je Boden (variabel lang, offen)
// Böden sind die Flächen mit Flag-Low-Byte 1 in Flächenreihenfolge; ihr Rang in dieser Folge ist die
// Bodennummer, auf die sich Übergänge und Stufen beziehen (belegt).

// Übergang zwischen zwei Böden über eine gemeinsame Kante (Eckindizes der Indexliste). Belegt: die Kante
// liegt in 14.733 von 14.734 Fällen auf einer Kante beider Böden, die Länge stimmt in 14.705.
struct WalkPortal {
    uint32_t v0 = 0, v1 = 0;
    Vec3 normal;              // waagrecht, Bedeutung der Richtung offen
    uint32_t floor_a = 0, floor_b = 0;
    uint32_t length = 0;      // Kantenlänge, ganzzahlig
    uint32_t flag = 0;        // 0 oder 1 (303-mal), offen
};

// Randkante eines Bodens: Wand oder Absatz. Belegt: Zahl R = Kanten, die nur zu einem Boden gehören (202 von
// 308 Räumen genau), Länge stimmt in 44.022 von 44.433. Normale waagrecht, zweiter Vektor senkrecht dazu.
struct WalkBoundary {
    uint32_t v0 = 0, v1 = 0;
    Vec3 normal;
    Vec3 tangent;
    uint32_t length = 0;
    uint32_t kind = 0;        // meist 1, auch 0, 2, 3 (offen)
};

// Stufe: Verbindung zweier Böden über je eine Randkante (Treppenstufen, Absätze). Belegt: Randkante edge_a liegt
// auf Boden floor_a und edge_b auf floor_b in allen 6.753 Sätzen. Ob jede Stufe in beide Richtungen begehbar
// ist, ist offen (vermutet: ja).
struct WalkStep {
    uint32_t floor_a = 0, floor_b = 0;
    uint32_t edge_a = 0, edge_b = 0;  // Index in RoomWalkData::boundaries
    Vec3 normal_a, normal_b;
    uint32_t unknown = 0;             // immer 0 gesehen
    uint32_t kind = 0;                // meist 2, auch 0 und 3 (offen)
};

// Türsatz (128 Byte): u32 Art (1 = Ausgang mit Türfläche, 0 = ohne; Plätze ohne Fläche sind oft 0), dann 31 x f32.
// Die Punkte liegen auf Böden des Raums (Mitte 609, Punkt B 617, Punkt C 618 von 619 Sätzen der Art 1, Prüfung
// mit Python), ihre genaue Rolle beim Gehen ist vermutet (docs/module-navigation.md).
struct DoorRecord {
    uint32_t kind = 0;
    float raw[31] = {};
    Vec3 point_a() const { return {raw[0], raw[1], raw[2]}; }     // nahe der Schwelle
    Vec3 point_b() const { return {raw[3], raw[4], raw[5]}; }     // meist jenseits der Schwelle (außen)
    Vec3 point_c() const { return {raw[9], raw[10], raw[11]}; }   // meist diesseits (im Raum)
    Vec3 center() const { return {raw[15], raw[16], raw[17]}; }   // Mitte der Schwelle
    Vec3 normal() const { return {raw[18], raw[19], raw[20]}; }   // waagrecht, Länge 1, Richtung uneinheitlich
    Vec3 edge0() const { return {raw[22], raw[23], raw[24]}; }
    Vec3 edge1() const { return {raw[25], raw[26], raw[27]}; }
    bool empty() const { return center().x == 0 && center().y == 0 && center().z == 0; }
};

// Türfläche (Flag-Low-Byte 3): RoomFace::unknown trägt das Ziel. Belegt (Python über alle 308 PAK, Kern im Test):
//   Byte 0 Zielgebiet (Index in die Gebietstabelle von levels/levels.sct), Byte 1 Zielraum (Index in dessen
//   Raumtabelle), Byte 2 Ausgangsnummer im Zielraum, Byte 3 untere 4 Bit eigene Ausgangsnummer, obere 4 Bit
//   Index des Türsatzes (in allen 308 Räumen eindeutig, in 286 genau 0 bis K-1).
// Gegenprobe: Ausgang A.n führt nach B.m und B.m zurück nach A.n in 631 von 698 Fällen.
struct DoorFace {
    uint32_t face = 0;       // Index in RoomGeometry::faces
    uint8_t target_zone = 0;
    uint8_t target_room = 0;
    uint8_t target_exit = 0;
    uint8_t exit = 0;        // eigene Ausgangsnummer (Argument von char_exit_door, vermutet nach silver-sct)
    uint8_t record = 0;      // Index in RoomWalkData::doors
};

struct RoomWalkData {
    std::vector<Vec3> plane_normals;    // je Gruppe (RoomFace::group); Ebene: normal . p + plane_d = 0 (belegt)
    std::vector<uint32_t> floor_faces;  // Flächenindex je Bodennummer
    std::vector<WalkPortal> portals;
    std::vector<WalkBoundary> boundaries;
    std::vector<WalkStep> steps;
    uint32_t first_door_face = 0;       // Wort bei 0x2c (in 292 Räumen die erste Türfläche)
    std::vector<DoorRecord> doors;      // höchstens 8
    std::vector<DoorFace> door_faces;
};

// Liest die Laufdaten aus einer gelesenen Geometrie; wirft std::runtime_error bei unplausiblen Zählern.
RoomWalkData parse_room_walk(const RoomGeometry& g);

}  // namespace silver

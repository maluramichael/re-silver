#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace silver {

struct RoomPak;

// Raumdaten aus den Abschnitten 3 bis 6 eines Raumarchivs (assets/room_pak.h). Eigene Deutung, silvie kennt
// diese Abschnitte nicht. Befunde, Belege und offene Punkte: docs/module-room.md. "Belegt" heißt: an allen
// 308 PAK geprüft (tests/test_room_data.cpp) oder am Bild gegengeprüft (Bilderordner, docs/module-room.md).

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// ---------------------------------------------------------------------------------------------------------
// Abschnitt 3: Verdeckung. Der Hintergrund ist in Kacheln zu 32 x 32 Pixel geteilt. Jede Kachel hat 0 bis n
// Tiefenlagen, von fern nach nah sortiert. Eine Lage ist eine 1-Bit-Maske der Kachel zur Tiefe v (Kameratiefe,
// 16.16-Festkomma): Bit gesetzt = der Hintergrund liegt an diesem Pixel hinter v, eine Figur in Tiefe v ist dort
// also sichtbar. Belegt: die Masken einer Kachel sind von fern nach nah ineinander enthalten (1.043.251
// Lagenpaare), die Tiefen passen zur Kamera aus Abschnitt 5 (docs/module-room.md).
//
// Aufbau (alle Werte u32, little-endian):
//   Kopf: Kacheln x, Kacheln y, Kachelgröße (32), 256 (Bedeutung offen), 0, 0, 0, Zusatzsätze k
//   k x Zusatzsatz: Versatz des ersten Kachelsatzes, Kachel x, Kachel y, Breite, Höhe (in Kacheln)
//   Tabellengröße in Byte, dann je Kachel ein Versatz in den Kachelbereich (erst alle Raumkacheln zeilenweise,
//   dann die Kacheln der Zusatzsätze zeilenweise)
//   Größe des Kachelbereichs, je Kachel: Lagenzahl n, n x (Tiefe s32 16.16, Versatz in den Maskenbereich)
//   Größe des Maskenbereichs, dann die Masken: je Maske u16 x, u16 y (Pixel der Kachel), dann 32 Zeilen zu
//   Läufen (s8, negativ = so viele Pixel frei, positiv = so viele gesetzt, Summe je Zeile 32). Zwischen zwei
//   Masken liegen 8 Byte ohne erkannte Bedeutung (Speicherreste, z. B. 0x3b9aca01).
// Der Versatz einer Maske zeigt auf ihr x/y.
struct OcclusionLayer {
    int32_t depth_fixed = 0;  // 16.16; Vergleiche als Differenz (Werte laufen in 5 Räumen über 2^31)
    uint32_t rows[32] = {};   // Bit x von Zeile y: Hintergrund liegt hinter der Tiefe
    float depth() const { return float(depth_fixed) / 65536.0f; }
    bool behind(int x, int y) const { return (rows[y] >> x) & 1u; }
};

struct OcclusionTile {
    int x = 0;  // linke obere Ecke in Hintergrundpixeln
    int y = 0;
    std::vector<OcclusionLayer> layers;  // fern nach nah
};

// Zusatzsatz: Ersatzkacheln für einen Ausschnitt (12 Räume, z. B. gno/courtyrd mit 19, palace/s_circle mit 45
// Sätzen). Vermutet: je ein Satz für ein Bild einer Raumanimation.
struct OcclusionSet {
    uint32_t record_offset = 0;  // = Tabelleneintrag seiner ersten Kachel (belegt)
    int tile_x = 0, tile_y = 0, tiles_w = 0, tiles_h = 0;
    std::vector<OcclusionTile> tiles;  // zeilenweise
};

struct RoomOcclusion {
    int tiles_x = 0;
    int tiles_y = 0;
    int tile_size = 32;
    uint32_t header_unknown = 0;  // immer 256
    std::vector<OcclusionTile> tiles;  // tiles_x * tiles_y, zeilenweise
    std::vector<OcclusionSet> sets;

    const OcclusionTile* tile_at(int px, int py) const;
    // Verdeckt der Hintergrund am Pixel eine Figur in der Kameratiefe depth? Regel (vermutet): Lage mit der
    // kleinsten Tiefe >= depth nehmen, sonst die fernste; Kachel ohne Lagen verdeckt nie.
    bool hides(int px, int py, float depth) const;
    // Untere Schranke der Hintergrundtiefe am Pixel: Tiefe der fernsten Lage, in der das Pixel gesetzt ist.
    // 0, wenn die Kachel keine Lagen hat; -1, wenn das Pixel in keiner Lage gesetzt ist (näher als alle Lagen).
    float depth_estimate(int px, int py) const;
};

RoomOcclusion parse_room_occlusion(ByteView section);

// ---------------------------------------------------------------------------------------------------------
// Abschnitt 4: 3D-Geometrie des Raums (Weltkoordinaten, y oben). Belegt: die Flächen liegen projiziert mit der
// Kamera aus Abschnitt 5 auf Boden und Wänden des Hintergrunds (Bilder), Eckenzahl und Indexliste stimmen in
// allen 308 Räumen überein. Folge von Blöcken (u32, f32 little-endian):
//   0x000 Hülle f32[6] (x min, x max, y min, y max, z min, z max)
//   0x018 Zahl A, Zeiger, Flächenzahl, Zeiger, Zahl K, dann bis 0x430 K Sätze (Inhalt offen) und Nullen
//   0x430 Eckenzahl, Zeiger, Zahl D, Zeiger, Zahl E, Zeiger, 512, Raster xz, Raster xyz, nx, ny, nz, 2 Zeiger,
//         Listenlänge L
//   0x46c Raster: A x 8 Byte, L x u16, Raster-xyz x u16 (Listen je auf 4 Byte aufgefüllt), Inhalt offen
//   Indexliste: u32 n, n x u16 Eckindex (auf 4 aufgefüllt), Flächen nacheinander
//   Dreiecksliste: u32 n (= 3 x Dreiecke, Dreiecke = Indizes - 2 x Flächen), n x 4 Byte (Inhalt offen)
//   Flächen: Flächenzahl x 48 Byte (s. RoomFace)
//   Block: u32 n, n x 12 Byte (Inhalt offen)
//   Ecken: Eckenzahl x f32[3]
//   Rest bis zum Ende: Flächennormalen, Wandkanten, Laufnetz (vermutet, offen)
// Die Zeiger sind Speicheradressen aus dem Programm, das die Datei schrieb, ohne Bedeutung.
struct RoomFace {
    float min[3] = {};  // Hülle der Ecken (x, y, z)
    float max[3] = {};
    float plane_d = 0;  // Abstand der Ebene (|d| = Abstand zum Ursprung, belegt an Achsenebenen)
    // Low-Byte 1: Bodenfläche (belegt: 95 % waagrecht, nur 4 von 18.685 steiler als 60 Grad; vermutet: begehbar),
    // sonst meist 2 (auch 3 und 4 gesehen). Höhere Bits offen.
    uint32_t flags = 0;
    uint32_t unknown = 0;
    uint16_t vertex_count = 0;
    uint16_t group = 0;    // oberes u16; größte Gruppe + 1 = Zahl D (belegt), Bedeutung offen

    uint32_t first_index = 0;  // in RoomGeometry::indices
    bool is_floor() const { return (flags & 0xff) == 1; }
};

struct RoomGeometry {
    float min[3] = {};
    float max[3] = {};
    uint32_t count_a = 0;
    uint32_t special_count = 0;
    uint32_t count_d = 0;
    uint32_t count_e = 0;
    uint32_t grid[3] = {};  // nx, ny, nz
    std::vector<Vec3> vertices;
    std::vector<uint16_t> indices;
    std::vector<RoomFace> faces;
    ByteView header_rest;     // 0x02c bis 0x430
    ByteView grid_data;       // Raster
    ByteView triangle_data;   // Dreiecksliste (ohne Zähler)
    ByteView block_after_faces;  // n x 12 Byte (ohne Zähler)
    ByteView tail;            // nach den Ecken
};

RoomGeometry parse_room_geometry(ByteView section);

// ---------------------------------------------------------------------------------------------------------
// Abschnitt 5: Kamera, mit der der Hintergrund gerendert wurde, 28 x f32 (nur die ersten 11 belegt, Rest 0):
// Brennweite (mm), Auge xyz, Ziel xyz, Rollwinkel (Grad), zwei Werte (meist 0 und 1000, vermutet
// Umgebungsbereich nah/fern aus 3D Studio), Filmbreite (mm). Projektion (belegt am Bild und an Abschnitt 3):
// linkshändig, Bildmitte = Hintergrundmitte, Brennweite in Pixeln = Breite x Brennweite / Filmbreite.
struct RoomCamera {
    float lens_mm = 0;
    Vec3 eye;
    Vec3 target;
    float roll_deg = 0;
    float env_near = 0;
    float env_far = 0;
    float film_mm = 0;
    float raw[28] = {};
};

RoomCamera parse_room_camera(ByteView section);

// Projektion für ein Hintergrundbild der Größe width x height.
struct CameraProjection {
    Vec3 eye, right, up, forward;
    float focal_px = 0;
    float cx = 0, cy = 0;
    // false, wenn der Punkt nicht vor der Kamera liegt (Tiefe <= near).
    bool project(const Vec3& p, float& sx, float& sy, float& depth, float near = 1.0f) const;
};

CameraProjection make_projection(const RoomCamera& cam, int width, int height);

// ---------------------------------------------------------------------------------------------------------
// Abschnitt 6: Farbwürfel 64 x 64 x 64 (262.144 Byte): Eintrag [r/4][g/4][b/4] ist der Palettenindex, dessen
// Farbe der Zellmitte (4i+2) am nächsten liegt (euklidisch). Belegt an allen 308 Räumen gegen die Raumpalette.
// Vermutet: damit werden gerechnete Farben (Figuren, Licht) auf die Raumpalette gebracht.
struct ColorCube {
    std::vector<uint8_t> table;
    uint8_t lookup(uint8_t r, uint8_t g, uint8_t b) const {
        return table[(size_t(r >> 2) << 12) | (size_t(g >> 2) << 6) | size_t(b >> 2)];
    }
};

ColorCube parse_color_cube(ByteView section);

// ---------------------------------------------------------------------------------------------------------
struct RoomData {
    RoomOcclusion occlusion;
    RoomGeometry geometry;
    RoomCamera camera;
    ColorCube colors;
};

// Liest die Abschnitte 3 bis 6 eines geladenen Raumarchivs; wirft bei Formatfehlern. Die ByteViews zeigen in
// pak.unpacked, pak muss also leben, solange sie gebraucht werden.
RoomData parse_room_data(const RoomPak& pak);

}  // namespace silver

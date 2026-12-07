#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace silver {

// 3D-Modell chars/<name>/<name>.chr (Figuren, Gegner, Gegenstände). Formatwissen aus silvie chr.c/chr.h
// (nur gelesen). Baum aus Abschnitten: je u32 Kennung, u32 Größe, Inhalt; die Größe muss das Ende genau treffen.
//   0x8000 Hülle mit genau einem 0x8001
//   0x8001 Wurzel mit 0x7f01, 0x7f03, 0x7f04, 0x7f05, 0x7f06 in dieser Reihenfolge
//   0x7f01 Materialversätze: u32 n, u32[n] (Spaltenversatz in die Textur, vermutet)
//   0x7f03 Netze: u32 n, u32 erste Netzkennung, dann n x 0x7f02
//   0x7f02 Netz: Index, Kennung, ?, Ecken-, Normalen-, Flächenzahl (u32), 2 x ?, Ursprung f32[3],
//          Matrix f32[16], Ecken f32[3n], Normalen f32[3n], Flächen
//   0x7f04 Textur: 0, Breite, Höhe, 1, Pixelbytes, Breite, Pixelversatz (= 48 + 4 x Höhe), 5 x ?, Höhe x u32,
//          Pixel. Die Größe des Abschnitts ist immer genau 8 Byte kleiner als dieser Inhalt (belegt an allen 388
//          CHR, auch bei der leeren Textur von lift.chr, wo dann zwei Kopffelder fehlen); silvie: das Spiel liest
//          die letzten 8 Byte aus dem nächsten Abschnitt. Hier werden sie mit 0 ergänzt.
//          Die 5 Felder und die Zeilenwerte sind Speicheradressen aus dem Speicherabbild, mit dem die Datei
//          geschrieben wurde (Zeilenwerte steigen um die Breite, dazwischen Maschinencode-Reste), ohne Bedeutung.
//   0x7f05 Knoten (Skelett): ?, u32 n, je s32 Elternindex, f32[3] Lage
//   0x7f06 Netzgruppen je Knoten: u32 Art (0 keine, 1 eine Netzkennung, 2 u32 n und n Kennungen)
// Fläche: u8 Flags (0x08 Farbindex statt Textur, 0x16 beidseitig, laut silvie), u8 Index, u8 Eckenzahl,
// u8 Materialversatz-Index, s32 ?, je Ecke: u32 Eckindex, s32 ?, u16 Farbindex, u16 u, s16 ?, u16 v.
struct ModelFaceVertex {
    uint32_t index = 0;
    int32_t unknown0 = 0;
    uint16_t color = 0;
    uint16_t u = 0;
    int16_t unknown1 = 0;
    uint16_t v = 0;
};

struct ModelFace {
    uint8_t flags = 0;
    uint8_t index = 0;
    uint8_t material = 0;
    int32_t unknown = 0;
    std::vector<ModelFaceVertex> vertices;
};

struct ModelMesh {
    uint32_t index = 0;
    uint32_t id = 0;           // aus der Datei; manche Dateien tragen falsche Kennungen (silvie), siehe resolved_id
    uint32_t resolved_id = 0;  // erste Netzkennung + Position
    uint32_t unknown0 = 0;
    int32_t unknown1 = 0;
    int32_t unknown2 = 0;
    float origin[3] = {};
    float matrix[16] = {};
    std::vector<float> vertices;  // x, y, z
    std::vector<float> normals;   // je Fläche eine
    std::vector<ModelFace> faces;
    // Bytes nach den Flächen bis zum Abschnittsende. Meist leer; in 93 Netzen aus 7 Dateien (mouse, item,
    // bipen, oldman, r_david, sgboss, uber) folgt ein unbekannter Zusatz, der Eckindex-Dreiergruppen enthält
    // (vermutet: Zerlegung nicht konvexer Flächen in Dreiecke). Offen, docs/formate.md.
    ByteView extra;
};

struct ModelTexture {
    int width = 0;
    int height = 0;
    uint32_t pixel_offset = 0;
    int32_t unknown[5] = {};
    std::vector<int32_t> rows;
    std::vector<uint8_t> pixels;  // Breite x Höhe Bytes (die letzten 8 mit 0 ergänzt)
};

struct ModelNode {
    int32_t parent = -1;
    float pos[3] = {};
};

struct ModelGroup {
    uint32_t kind = 0;
    std::vector<uint32_t> mesh_ids;
};

struct Model {
    std::vector<uint32_t> material_offsets;
    uint32_t first_mesh_id = 0;
    std::vector<ModelMesh> meshes;
    ModelTexture texture;
    int32_t nodes_unknown = 0;
    std::vector<ModelNode> nodes;
    std::vector<ModelGroup> groups;
    // Nur oldman.chr: Knotenabschnitt mit Knotenzahl 0, erstem Feld 18 und 246 Byte in anderem, unbekanntem
    // Aufbau (sonst ist das erste Feld 0 bis 6 und der Abschnitt genau 8 + 16 x Knotenzahl groß, belegt an allen
    // 388 CHR). Rohdaten von 0x7f05 und 0x7f06 bleiben hier, Knoten und Gruppen sind dann leer. Offen.
    ByteView nodes_raw;
    ByteView groups_raw;
};

Model parse_model(ByteView file);

}  // namespace silver

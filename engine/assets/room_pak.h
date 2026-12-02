#pragma once
#include <cstdint>
#include <vector>

#include "assets/image.h"
#include "core/bytes.h"

namespace silver {

// Raumarchiv levels/<gebiet>/<raum>/<raum>.pak: RNC-gepackt (core/rnc.h). Entpackt eine Folge von
// Abschnitten, jeder mit vorangestellter Länge (u32). Belegt an allen 308 PAK: genau 7 Abschnitte, die
// das Dateiende genau treffen (tests/test_assets.cpp). Reihenfolge nach silvie pak.c, Bedeutung:
//   0  RAW-Kopf (44 Byte, assets/image.h)        belegt
//   1  Palette (768 Byte)                         belegt
//   2  Hintergrundpixel (Breite x Höhe)           belegt (Bild sieht richtig aus)
//   3  Verdeckung (Kacheln mit Tiefenmasken)      assets/room_data.h, docs/module-room.md
//   4  Raumgeometrie                              assets/room_data.h
//   5  Kamera (112 Byte)                          assets/room_data.h
//   6  Farbwürfel 64x64x64                        assets/room_data.h
struct RoomPak {
    std::vector<uint8_t> unpacked;     // entpackter Inhalt, die Abschnitte zeigen hinein
    std::vector<ByteView> sections;
    RawImage background;
};

constexpr size_t kRoomPakSections = 7;

// Zerlegt einen entpackten Inhalt in längenpräfixierte Abschnitte bis zum Ende.
std::vector<ByteView> split_sections(ByteView data);

// Entpackt und zerlegt eine .pak-Datei; wirft bei Formatfehlern.
RoomPak parse_room_pak(ByteView file);

}  // namespace silver

#pragma once
#include <cstdint>
#include <vector>

#include "assets/image.h"
#include "core/bytes.h"

namespace silver {

// Spritesammlung sprites/*.spr (Mauszeiger, Schriften, Inventar, Zauber). Formatwissen aus silvie spr.c/spr.h
// (nur gelesen), Feldbreiten dort: "unsigned" = u16, "unsigned long" = u32. Belegt an allen SPR der GOG-Fassung
// (tests/test_assets.cpp: Größen, Bildkopf, Dateiende).
//
// Kopf 7 x u32: Dateigröße - 4, Kennung, Art (0 Lauflängen, 1 mit Maske, 2 roh), Bildzahl, ?, Animationszahl, ?.
// Je Bild 5 x u32: Datengröße, Breite, Höhe, links (s32), oben (s32).
// Gibt es Animationen: erst je Animation ein s32 (?), dann je Animation: Bildzahl, Verzögerung, Indexzahl,
// erstes Bild (s32), ? (s32), Indizes (s32).
// Danach je Bild: Datengröße (u32, gleich wie im Kopf) und die Daten.
enum class SpriteFormat : uint32_t { Rle = 0, Masked = 1, Plain = 2 };

struct SpriteFrame {
    int width = 0;
    int height = 0;
    int left = 0;
    int top = 0;
    ByteView data;  // zeigt in die Datei
};

// Die Indexliste ist ein kleines Programm (belegt an allen SPR): Werte >= 0 sind Bildnummern, negative Werte
// Befehle, teils mit einem Argument danach. Gesehen: "-1, 5" am Ende der meisten Listen, "-4" am Ende von
// Einzelbildern, "-7" am Anfang (glass.spr). Bedeutung vermutet: -1 n Sprung/Schleife, -4 Halt. Offen.
// frame_count zählt die Bilder ohne Befehle; Indexzahl ist meist frame_count + 2.
struct SpriteAnim {
    uint32_t frame_count = 0;
    uint32_t delay = 0;
    int32_t first_frame = 0;
    int32_t unknown = 0;
    std::vector<int32_t> indices;
};

struct SpriteSheet {
    uint32_t id = 0;
    SpriteFormat format = SpriteFormat::Rle;
    int32_t unknown0 = 0;
    int32_t unknown1 = 0;
    std::vector<SpriteFrame> frames;
    std::vector<int32_t> anim_unknown;
    std::vector<SpriteAnim> anims;
};

// Bild mit Farbindizes und Deckmaske (1 = sichtbar).
struct SpriteImage {
    IndexedImage image;
    std::vector<uint8_t> opaque;
    // Nur Art Masked: Bytes nach den Pixeln. Bei allen Maskenbildern vorhanden (7 bis 306 Byte), Aufbau
    // unbekannt, sieht nach Lauflängen mit Farbwerten aus (vermutet: Kantenglättung). Offen, docs/formate.md.
    ByteView trailer;
};

// Liest Kopf und Bildtabelle; die Bilddaten bleiben Sichten in `file` (muss leben, solange das Blatt lebt).
SpriteSheet parse_sprite_sheet(ByteView file);

// Dekodiert ein Bild:
//  Rle:    u16 Breite, u16 Höhe, je Zeile u16 Bytezahl, dann Läufe: s8 n < 0 überspringt -n Pixel
//          (durchsichtig), n >= 0 folgen n Farbbytes.
//  Masked: u16 Größe des Maskenteils, je Zeile u16 Laufzahl und Läufe s8 (n < 0 durchsichtig, sonst deckend),
//          danach Breite x Höhe Farbbytes (an acidorb.spr Zeile für Zeile geprüft), danach der Nachspann.
//  Plain:  Breite x Höhe Farbbytes, alles deckend (vermutet; silvie behandelt Index 0 als durchsichtig).
SpriteImage decode_sprite(const SpriteSheet& sheet, size_t index);

}  // namespace silver

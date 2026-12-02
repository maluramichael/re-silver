#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver {

// Dialogtexte levels/<gebiet>/<raum>/<raum>.eng. Formatwissen aus silvie eng.c (nur gelesen):
// Die ganze Datei ist mit einem Schlüssel verknüpft: Byte i XOR (k[i % 3] - 4 * (i / 3)) mit k = 52 a6 fa.
// Danach: Kopf 8 x u32 (Dateigröße, Ereignisse, Themen, Antworten, 4 x ?), dann Ereignisse, Themen, Antworten.
// Zeichenketten sind nullterminiert; in der deutschen Fassung Windows-1252 (vermutet, Umlaute noch prüfen).
// \f und \r im Text sind Steuerzeichen (vermutet: Seitenwechsel und Zeilenumbruch).
struct DialogEvent {
    int32_t unknown[5] = {};
    std::string name;
    std::string trigger;
    std::vector<std::string> topics;
};

struct DialogTopic {
    int32_t unknown[4] = {};
    std::string name;
    std::vector<std::string> replies;  // Name einer Antwort oder einer Aktion
};

struct DialogReply {
    std::string name;
    std::string character;
    std::string color;
    std::string anim;  // in silvie immer leer
    std::string text;
};

struct Dialog {
    int32_t unknown[4] = {};
    std::vector<DialogEvent> events;
    std::vector<DialogTopic> topics;
    std::vector<DialogReply> replies;
};

void unxor_dialog(std::vector<uint8_t>& data);
// Entschlüsselt eine Kopie und liest sie; prüft, dass das Größenfeld die Datei genau trifft.
Dialog parse_dialog(ByteView file);

}  // namespace silver

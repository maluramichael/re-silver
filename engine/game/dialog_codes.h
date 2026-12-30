#pragma once
#include <string>
#include <utility>
#include <vector>

namespace silver {
class GameData;
}

namespace silver::game {

// VORLÄUFIG (bis engine/gamedata charstat.sct liefert): Dreibuchstaben-Kürzel der Figuren für Dialognamen.
// Befund (docs/module-dialoge.md): ein Ereignis wie "DVDMAY" in burntedg.eng heißt "David spricht den Bürgermeister
// an"; 658 der 828 Ereignisse, die kein Skript per start_dialog nennt, setzen sich aus zwei solchen Kürzeln
// zusammen. Die Liste steht in chars/charstat.sct: Skript 0 setzt die Spielvariable tricode_names_pp auf ein Feld
// aus Zeigerpaaren (Kürzel, Figurname) bis 0 (Name der Spielvariable nach silver-sct gamevar.c, Aufbau am Skript
// gelesen). Die Namen haben teils Reste hinter dem eigentlichen Namen ("MAYORri", "CHRONICLpts", "JENNIFER180"):
// vermutet feste Felder, deren Rest nicht gelöscht wurde. Darum passt ein Name, wenn er der Anfang des Eintrags ist
// und danach kein Großbuchstabe folgt ("REBEL" passt zu "REBEL\c", nicht zu "REBELA4").
// Name and portrait a script gives a figure with function 265.
struct NameOverride {
    std::string name;
    int portrait = -1;  // frame in sprites/bigports.spr, -1 keeps the one of the figure
};

struct DialogCodes {
    std::vector<std::pair<std::string, std::string>> entries;  // (Kürzel, Name wie in der Datei)
    // char_override_names_pp of the same script: pairs (name, portrait) up to 0 (silver.exe 0x4ca4a0).
    std::vector<NameOverride> overrides;

    // Kürzel zu einem Figurnamen ("MAYOR" -> "MAY", "DAVID" -> "DVD"), leer wenn keiner.
    std::string code_for(const std::string& name) const;
    // Name zu einem Kürzel (erster Eintrag, Reste abgeschnitten), leer wenn keiner.
    std::string name_for(const std::string& code) const;
    bool has_code(const std::string& code) const;
};

// Liest chars/charstat.sct (Skript 0 in einer VM ohne Spiel). Wirft std::runtime_error, wenn die Liste fehlt.
DialogCodes load_dialog_codes(const GameData& data);

// Dialogname einer Figur aus ihrer create_char-Kennung: ohne Vorsilbe h/n/f/b/i, ohne angehängte . ! * und
// Ziffern, groß ("NMAYOR" -> "MAYOR", "nrebel1" -> "REBEL", "HDAVID" -> "DAVID"). Gleiche Regel wie der Modellordner
// in animation_set.h; `folder` (falls bekannt) hat Vorrang.
std::string dialog_name_for(const std::string& character_id, const std::string& folder);

// Die sechs spielbaren Helden (Handbuch S. 15, Gefährtenwahl): Kürzel der ersten Hälfte aller Gesprächsereignisse
// (belegt: DVD 187, SEK 107, VIV 103, JUG 94, CAG 84, CHI 83).
bool is_hero_code(const std::string& code);

}  // namespace silver::game

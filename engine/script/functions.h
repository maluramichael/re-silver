#pragma once
#include <cstdint>
#include <string>

namespace silver {

// Skriptfunktionen der Raumskripte (Aufruf `0 3 f n` in .sct, docs/module-script.md). Laut silver-reversing-sct
// kennt das Spiel 313 Funktionen (0 bis 312); in den 461 Dateien kommen 281 verschiedene vor, die höchste ist 308.
// Stand der Namen, Gruppen und Belege: docs/module-vm.md.
constexpr uint32_t kFunctionCount = 313;

// Eigene Einteilung für die Schnittstelle (engine/script/game_api.h).
enum class FunctionGroup { Figur, Raum, Gegenstand, Kampf, Ton, Kamera, Dialog, Sonstiges };

// Woher Name und Argumentzahl stammen.
enum class FunctionSource {
    Katalog,    // Name aus silver-sct docs/catalog/functions.md, Argumentzahl aus den Dateien
    Dateien,    // unbenannt (fn_<nr>), Argumentzahl aus den Dateien
    Unbekannt,  // kommt in keiner Datei vor, Argumentzahl unbekannt
};

struct FunctionInfo {
    uint16_t number;
    const char* name;      // Katalogname oder fn_<nr>
    int8_t args;           // Argumentzahl in allen Aufrufen der 461 Dateien (belegt), -1 wenn nie aufgerufen
    int8_t catalog_args;   // Argumentzahl laut Katalog, -1 ohne Angabe
    bool returns;          // Rückgabewert wird in mindestens einem Aufruf benutzt (belegt)
    FunctionSource source;
    FunctionGroup group;   // bei unbenannten vermutet
    const char* params;    // Parametertext laut Katalog (leer ohne Angabe)
};

// nullptr für Nummern ab kFunctionCount.
const FunctionInfo* function_info(uint32_t number);
const FunctionInfo* find_function(const std::string& name);
const char* function_group_name(FunctionGroup g);
const char* function_source_name(FunctionSource s);

}  // namespace silver

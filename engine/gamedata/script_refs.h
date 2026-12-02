#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "assets/script.h"

namespace silver {

// Argument eines Skriptaufrufs, wenn es fest im Code steht: eine Zahl (Glied "2 z") oder die Adresse einer
// Zeichenkette im Datenabschnitt (Operand "0 7 d"). Alles andere (Variablen, Rechnungen, Aufrufe) ist Dynamic.
struct ScriptArg {
    enum Kind { Dynamic, Int, String } kind = Dynamic;
    int32_t value = 0;   // Int: Zahl; String: Datenwort
    std::string text;    // String
};

struct ScriptCallRef {
    uint32_t function = 0;
    std::vector<ScriptArg> args;
};

// Ruft fn für jeden Funktionsaufruf im Anweisungsbaum (auch verschachtelt in Ausdrücken und Argumenten) einmal
// auf. Skripte, die im Block eines anderen liegen (lmetalon/black_in), werden nur über ihren äußeren Block besucht.
void visit_script_calls(const ScriptFile& file, const std::function<void(const ScriptCallRef&)>& fn);

std::string lower_name(const std::string& s);

}  // namespace silver

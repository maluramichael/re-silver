#pragma once
#include <string>

#include "assets/game_data.h"

namespace silver {

// -script-trace gebiet/raum: führt das Raumskript levels/<gebiet>/<raum>/<raum>.sct gegen die NullApi aus
// (Skript 0, dann `ticks` Takte Skript 1) und schreibt jeden Funktionsaufruf mit Namen, Argumenten und Ergebnis
// nach silver.log. Wirft std::runtime_error, wenn die Datei fehlt oder nicht lesbar ist.
void run_script_trace(const GameData& data, const std::string& room, int ticks = 50);

}  // namespace silver

#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace silver {
class GameData;
}

namespace silver::game {

// Effektskripte aus chars/fxscrdef.sct (docs/module-magie.md, Abschnitt Effektskripte).
//
// Skript 0 der Datei setzt acht Spielvariablen auf Listen von Effektskripten: area_fire_fx_scripts,
// area_earth_fx_scripts, area_light_fx_scripts, area_acid_fx_scripts, area_ice_fx_scripts,
// area_lightning_fx_scripts, char_gen_fx_scripts, misc_fx_scripts (Namen nach silver-sct gamevars.md und
// out/fxscrdef.tsct, nur gelesen; die Engine liest die Datei selbst über DataScript). Die Raumskripte starten Skripte
// aus char_gen und misc mit apply_effect_on_char (246): misc 6 in 46 Aufrufen (Regenräume), char_gen 8 in 48
// ("fade_chronicler").
//
// Aufbau eines Skripts (belegt im Test magic_fx_scripts: alle 104 Skripte der acht Listen enden genau so):
//   Wort 0 Element (1 Feuer, 2 Eis, 8 Blitz, 16 Erde, 32 Säure, 128 Licht, 0 allgemein; gleich dem Element der
//   Liste, in der das Skript steht), dann Befehle {Befehl, Argument, Takt}, Ende -1 -1 -1. Befehl 6 ist 6 Wörter
//   lang: fünf Argumente ohne Takt (sofort). Beleg für diese Lesart: so steigen die Takte in allen 104 Skripten
//   nie ab; liest man das fünfte Wort als Takt, fallen sie in 5 Skripten (misc 14, 16, 18, 31, 36; misc 14: "6 7 1 1 1
//   2000" gefolgt von Takt 0).
// Bedeutung der Befehle:
//   5 n   Ton: n = (Satz << 16) | Nummer in sound/sfxdefs.sct. Belegt über die Namen: Blitzfläche 146 "thunstrk"
//         und 143 "GROWELEC", Lichtfläche 175 "LAREAPT2", Säure 169 "ACIDA3" und 170 "ACIDPOP", Erscheinen 211
//         "fadein", Teleport 224 "tele5", Feuer 79:3 "fireexp" und 79:4 "firewave". Dass das der Ton ist, ist
//         vermutet, die Zuordnung passt bei allen Fundstellen zum Element.
//   7 n   Lichtstufe des Raums (vermutet): Lichtfläche 1 bis 7 und zurück über 100 Takte, misc 6 (Regenräume)
//         8, 4, 1, 10, 10, 9 ... 1 (Blitz im Gewitter), Blitzfläche 9 bis 1 in 16 Takten.
//   13 n  Ausblenden der Figur in 8 Stufen (vermutet): char_gen 8 ("fade_chronicler") 0 bis 7 in 84 Takten,
//         char_gen 6 7 bis 0 nach dem Ton "fadein".
//   11    vermutet Ende des Ausblendens (steht nach 13 0 in char_gen 6 und 9).
//   alle übrigen (0 bis 4, 6, 8 bis 10, 14, 16 bis 19, 21, 22, 25): offen, werden gelesen und übergangen.
// Takt: Logiktakte (20 je Sekunde, vermutet wie in docs/module-spiel.md).
enum class FxTable : uint8_t {
    AreaFire, AreaEarth, AreaLight, AreaAcid, AreaIce, AreaLightning, CharGen, Misc, Count
};
const char* fx_table_gamevar(FxTable t);  // "area_fire_fx_scripts", ...

struct FxCommand {
    int32_t op = 0;
    std::vector<int32_t> args;
    int32_t time = 0;
};

struct FxScript {
    uint32_t element = 0;
    std::vector<FxCommand> commands;
    bool terminated = false;  // endet mit -1 -1 -1
    int32_t length() const;   // letzter Takt + 1
};

struct FxScriptTables {
    std::vector<FxScript> tables[size_t(FxTable::Count)];
    std::vector<std::string> warnings;
    bool loaded = false;
    const FxScript* get(FxTable t, int index) const;
};

// Liest chars/fxscrdef.sct. Fehlt die Datei, bleiben die Tabellen leer (loaded false).
FxScriptTables load_fx_scripts(const GameData& data);

// Einmal geladene Tabellen je Spielverzeichnis (deterministisch, nur lesend).
const FxScriptTables& fx_scripts(const GameData& data);

// Zustand eines Skripts zum Takt t (Takte seit Start): letzte Lichtstufe und Ausblendstufe bis einschließlich t,
// -1 wenn noch keine. ended: t liegt hinter dem letzten Befehl.
struct FxState {
    int light = -1;
    int fade = -1;
    bool ended = false;
};
FxState fx_state_at(const FxScript& s, int32_t t);

}  // namespace silver::game

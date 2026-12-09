#pragma once
// Die Lua-Funktionen für Mods (Tabellen game, hero, ui), Teil von mods/mod_scripts.cpp. Die Liste api_functions() ist
// die einzige Quelle der Namen: aus ihr werden die Funktionen angelegt, und tests/test_mods_interface.cpp prüft sie
// gegen docs/modding.md.
#include <cstddef>
#include <string>
#include <vector>

#include "mods/mod_scripts.h"

namespace re {
class LuaHost;
struct LuaValue;
}  // namespace re

namespace silver::mods {

// Was eine API-Funktion sieht: das Spiel und die Liste der Texte des Schritts.
struct ApiContext {
    ModState* state = nullptr;
    std::vector<ModText>* texts = nullptr;
};

struct ApiFunction {
    const char* table;  // "game": Lua-Tabelle, Aufruf game.tick()
    const char* name;
    re::LuaValue (*call)(ApiContext& ctx, const std::vector<re::LuaValue>& args);
};
// Alle Funktionen in der Reihenfolge, in der sie angelegt werden.
const std::vector<ApiFunction>& api_functions();

// Grenzen der Überlagerung: Texte je Schritt und Zeichen je Text.
constexpr size_t kMaxTexts = 32;
constexpr size_t kMaxTextBytes = 200;

// Legt alle Funktionen von api_functions() in host an (vor load_script). ctx muss den Host überdauern.
void register_api(re::LuaHost& host, ApiContext& ctx);

// UTF-8 nach Windows-1252 (die Schrift des Spiels): Zeichen bis U+00FF behalten ihren Code, alles andere wird '?'.
std::string utf8_to_font_text(const std::string& utf8);

}  // namespace silver::mods

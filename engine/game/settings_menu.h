#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "re/menu.h"

namespace silver::game {

struct Settings;

// Einstellungen des internen Menüs (re/menu.h, docs/module-ablauf.md) als eine Tabelle: Reiter, Zeilen, ini-Abschnitt
// und Schlüssel von silver.ini, Vorgaben, Bereiche und die englischen Beschriftungen. Gezeichnet wird hier nichts
// (ui/menu_canvas.h und game/internal_menu.h). Die Vorgaben der Tabelle müssen die von Settings sein (Test
// menu_settings_roundtrip).
//
// Reiter Game, Graphics, Sound, Controls, Saves; der Reiter Dev (Entwicklerzeilen) erscheint nur nach
// Menu::set_developer. Die Zeilen load_game und save_game sind Aktionen (kein ini-Schlüssel), die Zeilen des Reiters
// Dev gelten nur für den laufenden Lauf und stehen nicht in silver.ini.
const std::vector<re::menu::Entry>& settings_menu_entries();

// Werte von Settings in die Zeilen mit ini-Schlüssel und zurück. Zurück ändert nur die Felder, die das Menü kennt.
void settings_to_menu(const Settings& s, re::menu::Menu& m);
void settings_from_menu(const re::menu::Menu& m, Settings& s);

// Englische Beschriftung zu einer Kennung (Zeile, Reiter, Name einer Auswahl, "on", "off"); unbekannt: die Kennung.
std::string menu_label(std::string_view id);

// Beschriftung und Tastennamen für Menu (game/key_names.h); act setzt der Aufrufer.
re::menu::Hooks settings_menu_hooks();

}  // namespace silver::game

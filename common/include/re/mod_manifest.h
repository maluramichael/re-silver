// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
#pragma once
// Mod-Manifest mod.ini (HANDBUCH.md Abschnitt 36), der Teil, den jedes Spiel gleich liest: Beschreibung für die
// Modloader-Liste im Launcher und der Einstieg für Lua (script, api).
//
//   [mod]
//   name = Lebensbalken
//   version = 1.0
//   author = Name
//   description = Ein Satz für die Liste im Launcher
//   min_engine = 0.15
//   script = main.lua
//   api = 1
//
// Schlüssel ohne Rücksicht auf Groß-/Kleinschreibung, Abschnittszeilen [..] und Kommentare (; #) werden
// übergangen, der erste Treffer eines Schlüssels gilt, umschließende Anführungszeichen fallen weg, ein
// UTF-8-BOM am Anfang ist erlaubt. Unbekannte Schlüssel stören nicht (ein Spiel darf eigene haben).
#include <string>

namespace re {

struct ModManifest {
    std::string name, version, author, description, min_engine;
    std::string script;  // Pfad der Lua-Datei im Mod-Ordner, leer: der Mod hat kein Skript
    std::string api;     // Version der Lua-Schnittstelle, für die der Mod geschrieben ist

    static ModManifest parse(const std::string& ini_text);
};

// Ob und wie ein Mod sein Skript laden darf.
enum class ScriptStatus {
    None,        // kein script: reiner Datenmod
    Ok,          // lädt
    BadPath,     // script ist kein Pfad innerhalb des Mod-Ordners (absolut, "..", Laufwerk, Gerätename ...)
    ApiMissing,  // script ohne api
    ApiInvalid,  // api ist keine Versionsnummer aus Zahlen und Punkten
    ApiTooNew,   // api ist neuer als die der Engine: nicht ladbar
};

// host_api: die Version der Lua-Schnittstelle dieser Engine. Ältere api lädt (die Schnittstelle wächst nur).
ScriptStatus script_status(const std::string& script, const std::string& api, const std::string& host_api);
// Kurzer englischer Text für Launcher und Log ("needs Lua API 2 (this is 1)"); leer bei None und Ok.
std::string script_status_text(ScriptStatus status, const std::string& api, const std::string& host_api);

// Vergleicht Versionsnummern aus Zahlen mit Punkten ("1" < "1.1" < "2"; fehlende Teile zählen 0, ab der ersten
// Nicht-Ziffer außer '.' ist Schluss). < 0, 0, > 0 wie strcmp.
int compare_versions(const std::string& a, const std::string& b);

// true für relative Pfade ohne "..", Laufwerk, ':', Wurzel, Gerätenamen (con, nul, ...) und ohne Punkt oder
// Leerzeichen am Ende eines Teils; '/' und '\\' trennen. Für Dateinamen, die ein Mod angibt.
bool is_safe_relative_path(const std::string& path);

}  // namespace re

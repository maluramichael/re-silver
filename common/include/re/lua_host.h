// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
#pragma once
// Lua-Host für Mods (HANDBUCH.md Abschnitt 36): eine eingebettete Lua-5.4-Maschine je Mod, abgeschottet,
// begrenzt und deterministisch. Unabhängig vom Spiel: was ein Spiel anbietet, kommt über add_function und die
// Ereignisse (emit) herein, nichts davon steht hier.
//
// Sandbox: geladen werden nur base (ohne dofile, loadfile, warn), coroutine, table, string (ohne dump), math (ohne
// random, randomseed) und utf8. Es gibt kein io, os, debug, package und kein require. load nimmt nur Text (Modus "t"),
// nie Bytecode. print und engine.log gehen an LuaHostOptions::log. Es gibt keine Uhr und kein Datum.
//
// Grenzen je Aufruf (load_script, emit): Befehle der Lua-Maschine (lua_sethook mit Zähler, Vorgabe 2 Mio.) und
// Speicher der ganzen Maschine (eigener Allokator, Vorgabe 48 MB). Überschreitet ein Mod eine Grenze oder wirft er
// einen Fehler, meldet der Host das genau einmal (LuaHostOptions::report) und stoppt diesen Mod (faulted); andere
// Mods und das Spiel laufen weiter. Ein Mod, der den Fehler mit pcall fängt, wird trotzdem gestoppt, wenn er eine
// Grenze verletzt hat.
//
// Deterministisch: der Zufall kommt vom Spiel (engine.random), die Saat der Zeichenketten-Hashes und der Pivot von
// table.sort sind fest (third_party/lua/re_lua_user.h). Offen: pairs() über Schlüssel, die Tabellen oder Funktionen
// sind, folgt Adressen und kann von Lauf zu Lauf anders sein; tostring(tabelle) und string.format("%p") zeigen
// Adressen. Mods dürfen ihr Verhalten nicht davon abhängig machen.
//
// Lua-API für Mods (Tabelle engine):
//   engine.register_handler(name, fn)   fn wird bei emit(name, ...) mit den Argumenten aufgerufen
//   engine.random([m [, n]])            wie math.random, aber aus dem Zufall des Spiels
//   engine.log(...)                     wie print
//   engine.api                          Version der Schnittstelle (LuaHostOptions::api_version)
//   dazu alles, was add_function anlegt
//
// Hinweise: Muster-Suche (string.find und Verwandte) und table.sort laufen in C ohne Befehlszähler; ein bösartiger
// Mod kann damit länger rechnen, als die Befehlsgrenze erlaubt. Gegen Speicherverbrauch schützt die Speichergrenze.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace re {

// Ein Wert über die Grenze zwischen C++ und Lua: nil, Wahrheitswert, ganze Zahl, Gleitkommazahl, Zeichenkette.
struct LuaValue {
    enum class Type { Nil, Boolean, Integer, Number, String };
    Type type = Type::Nil;
    bool boolean = false;
    int64_t integer = 0;
    double number = 0;
    std::string text;

    static LuaValue make_bool(bool v);
    static LuaValue make_int(int64_t v);
    static LuaValue make_number(double v);
    static LuaValue make_text(std::string v);
};

enum class LuaFault { None, Error, InstructionLimit, MemoryLimit };

// Ein Fehler eines Mods. where: "load" oder "emit <ereignis>". message: Text von Lua samt Aufrufliste.
struct LuaReport {
    LuaFault kind = LuaFault::None;
    std::string where;
    std::string message;
};

// Eine vom Spiel bereitgestellte Funktion für Mods: bekommt die Argumente (nur einfache Werte), liefert einen Wert.
// Wirft sie eine Ausnahme, wird daraus ein Lua-Fehler. Sie darf nicht in den Host zurückrufen (emit, load_script).
using LuaNative = std::function<LuaValue(const std::vector<LuaValue>&)>;

struct LuaHostOptions {
    std::string name;                     // Name des Mods, für Meldungen
    std::string api_version = "1";        // engine.api
    uint64_t max_instructions = 2000000;  // Befehle je Aufruf, 0 = unbegrenzt
    size_t max_memory = 48u << 20;        // Bytes der ganzen Maschine, 0 = unbegrenzt
    size_t max_script_bytes = 1u << 20;   // größter Quelltext für load_script
    size_t max_handlers_per_event = 64;
    // Erlaubte Ereignisnamen für register_handler; leer: jeder Name (Tippfehler fallen dann nicht auf).
    std::vector<std::string> known_events;
    // Zufall des Spiels, gleichverteilt über 32 Bit. Leer: eigene Folge aus random_seed (nur für Tests und Werkzeuge).
    std::function<uint32_t()> random;
    uint32_t random_seed = 1;
    std::function<void(const std::string&)> log;   // print und engine.log, höchstens 100 Zeilen je Aufruf
    std::function<void(const LuaReport&)> report;  // genau einmal je gestopptem Mod
};

struct LuaEmitResult {
    bool ok = false;       // false: Mod gestoppt oder schon vorher gestoppt
    size_t called = 0;     // aufgerufene Handler
    LuaValue last_result;  // erster Rückgabewert des letzten Handlers (nil, wenn keiner lief)
};

class LuaHost {
public:
    explicit LuaHost(LuaHostOptions options = {});
    ~LuaHost();
    LuaHost(const LuaHost&) = delete;
    LuaHost& operator=(const LuaHost&) = delete;

    // Legt table.name an (table leer: globale Funktion; die Tabelle wird bei Bedarf angelegt). Vor load_script.
    // table und name bestehen aus Buchstaben, Ziffern und '_'.
    bool add_function(const std::string& table, const std::string& name, LuaNative fn);

    // Führt den Text als Hauptteil des Mods aus (Chunk-Name chunk_name, nur Text). false bei Fehler oder Grenze.
    bool load_script(const std::string& chunk_name, const std::string& source);

    // Ruft alle Handler von event in der Reihenfolge der Anmeldung auf. Ohne Handler: ok, called 0.
    LuaEmitResult emit(const std::string& event, const std::vector<LuaValue>& args = {});

    size_t handler_count(const std::string& event) const;

    bool usable() const;  // Maschine da und nicht gestoppt
    bool faulted() const;
    const LuaReport& fault() const;  // der Grund, solange faulted()

    // Bytes aller Lua-Maschinen dieses Prozesses zusammen, für Tests: nach dem Zerstören aller Hosts 0 (die
    // Leckprüfung von tools/check.ps1 sieht den Allokator von Lua sonst nur als Ganzes).
    static size_t total_memory_in_use();
    size_t memory_used() const;  // Bytes der Maschine jetzt
    size_t memory_peak() const;
    // Ausnahmen, die Rückrufe des Spiels (log, report, random) geworfen haben und die der Host abgefangen hat.
    unsigned callback_errors() const;
    uint64_t last_instructions() const;  // Befehle des letzten Aufrufs (auf den Zähltakt gerundet)

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace re

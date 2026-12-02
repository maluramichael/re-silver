#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/script.h"
#include "script/game_vars.h"
#include "script/null_api.h"
#include "script/vm.h"

namespace silver {

class GameData;

// Datenskript: ein .sct, dessen Skripte nur Spielvariablen auf Tabellen im eigenen Datenabschnitt setzen
// (chars/anims/gen_anim.sct, chars/items/weapons.sct, chars/chartemp.sct, chars/charstat.sct, chars/damage.sct,
// chars/extra.sct, Figurenskripte chars/<name>/<name>.sct). Ausgewertet wird es mit der vorhandenen VM
// (engine/script/vm.h) gegen eine NullApi: Skript 0 und 1 laufen einmal (bei den Figurenskripten setzt Skript 0
// die Werte der Figur, Skript 1 die Animationstabellen, siehe silver-sct out/albert.tsct, nur gelesen). Danach
// stehen die Tabellen als Datenadressen in den Spielvariablen und werden über read_word/read_string gelesen.
//
// Beleg für den Weg: alle Figurenskripte laufen so ohne Ausnahme und ohne Datenzugriff außerhalb
// (tests/test_gamedata.cpp, gamedata_char_scripts).
class DataScript {
public:
    // Objektkennung, die als script_object gesetzt wird (frei gewählt, Figurenskripte schreiben ihre Werte
    // über Art-4-Spielvariablen an dieses Objekt).
    static constexpr int32_t kObject = 0x00c00001;
    // Startwert von global_selected_weapon vor dem Lauf, damit "nicht gesetzt" von 0 zu unterscheiden ist.
    static constexpr int32_t kUnset = -0x7ffffff0;

    // Liest und führt aus. rel ist der Pfad unter silver/ ("chars/items/weapons.sct"). Wirft bei Lesefehlern.
    DataScript(const GameData& data, const std::string& rel);
    DataScript(const DataScript&) = delete;
    DataScript& operator=(const DataScript&) = delete;

    const std::string& rel() const { return rel_; }
    const ScriptFile& file() const { return file_; }
    ScriptVm& vm() { return *vm_; }
    const ScriptVm& vm() const { return *vm_; }
    GameVars& vars() { return vars_; }
    const NullApi& api() const { return api_; }
    // Zahl der Skripte, die ausgeführt wurden (0 bis 2), und ob einer abbrach.
    int scripts_run() const { return scripts_run_; }
    bool aborted() const { return aborted_; }
    uint64_t bad_data() const { return vm_->stats().bad_data; }

    // Globale Spielvariable nach Katalogname (engine/script/game_vars.h, global_var_name), -1 wenn unbekannt.
    static int global_index(const char* name);
    int32_t global(const char* name) const;
    // Objektfeld des Figurenobjekts: Zeiger (Art 4 a) und Byteversatz.
    int32_t field(uint32_t ptr, uint32_t offset) const { return vars_.object_field(kObject, ptr, offset); }

    bool is_address(int32_t v) const { return vm_->is_data_address(v); }
    int32_t word(int32_t address, int32_t index = 0) const { return vm_->read_word(address, index); }
    std::string str(int32_t address) const { return vm_->read_string(address); }
    // Wortnummer einer Datenadresse (für Belege "Datenwort n").
    static uint32_t word_of(int32_t address) { return uint32_t((address - ScriptVm::kDataBase) / 4); }
    // Liest ab address Wörter bis zum Endwert (eingeschlossen ist er nicht), höchstens limit.
    std::vector<int32_t> words_until(int32_t address, int32_t end_value, size_t limit = 100000) const;

private:
    std::string rel_;
    std::vector<uint8_t> bytes_;
    ScriptFile file_;
    NullApi api_;
    GameVars vars_;
    std::unique_ptr<ScriptVm> vm_;
    int scripts_run_ = 0;
    bool aborted_ = false;
};

// Gleitkommazahl aus einem Datenwort (Tabellen enthalten f32 wie 1.25 = 0x3fa00000, belegt an
// weapons.sct magic_upgrade_data).
float word_as_float(int32_t w);

}  // namespace silver

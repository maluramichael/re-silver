#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "assets/script.h"
#include "script/game_api.h"
#include "script/game_vars.h"

namespace silver {

// Interpreter für die Raumskripte (.sct, Leser in engine/assets/script.h). Führt den Anweisungsbaum direkt aus.
// Grundlage und Stand (belegt/vermutet/offen): docs/module-vm.md.
//
// Werte sind 32-Bit-Zahlen mit Überlauf wie im Original-x86 (vermutet). Adressen im Datenabschnitt sind
// Byteadressen ab kDataBase (Skripte rechnen mit ihnen in Bytes: "var &init_position + int 36" in silver-sct
// out/*.tsct), Feldzugriffe `0 5 d [i]` zählen in Wörtern (vermutet). Datenwörter mit Verweis 0xc0 werden beim
// Laden auf solche Adressen umgerechnet, wie es das Original mit echten Zeigern tun muss.
//
// Ablauf (laut silver-sct docs/sct/format.md, vermutet): Skript 0 beim Betreten des Raums, Skript 1 in jedem Takt,
// Skript 2 beim Verlassen. Ein Lauf ist unterbrechbar: ruft eine Funktion als Anweisung vm().request_wait() auf,
// hält der Lauf vor dieser Anweisung an und wiederholt sie im nächsten Takt (die Argumente werden neu berechnet).
// Die Originalskripte brauchen das nicht: sie warten selbst über Zustände in Skript 1 (if is_char_standing ...),
// siehe docs/module-vm.md.
class ScriptVm {
public:
    static constexpr int32_t kDataBase = 0x0da00000;       // Byteadresse von Datenwort 0 (frei gewählt)
    static constexpr int32_t kFuncRefBase = 0x0f000000;    // Wert eines Funktionsverweises `0 8 f x`: Basis + f
    static constexpr uint32_t kMaxWhileIterations = 1000;  // silver-sct: while bricht nach endlich vielen Läufen ab
    static constexpr uint32_t kMaxScriptDepth = 32;        // verschachtelte Skriptaufrufe
    static constexpr uint64_t kMaxSteps = 1000000;         // Anweisungen je Lauf, danach Abbruch (Schutz)

    enum class Status { Done, Waiting, Aborted, Idle };

    struct Stats {
        uint64_t runs = 0, statements = 0, calls = 0;
        uint64_t while_limits = 0;     // while nach kMaxWhileIterations abgebrochen
        uint64_t aborted = 0;          // Lauf nach kMaxSteps abgebrochen
        uint64_t depth_limits = 0;     // Skriptaufruf über kMaxScriptDepth verworfen
        uint64_t bad_script = 0;       // Skriptaufruf mit unbekannter Nummer
        uint64_t bad_data = 0;         // Datenzugriff außerhalb des Abschnitts
        uint64_t div_zero = 0;         // Division oder Rest durch 0 (Ergebnis 0)
        uint64_t stray_break = 0;      // break außerhalb von while/switch
        uint64_t else_without_if = 0;  // else, vor dem im selben Block keine If-Anweisung lief
        uint64_t bad_game_var = 0;     // unbekannte Spielvariable
        uint64_t waits = 0;            // angehaltene Läufe
        std::map<uint32_t, uint64_t> calls_per_function;
        std::map<uint32_t, std::map<size_t, uint64_t>> argc_per_function;
    };

    struct CallTrace {
        uint32_t function;
        const int32_t* args;
        size_t argc;
        int32_t result;
        int32_t script;  // Skript, in dem der Aufruf steht
    };

    ScriptVm(GameApi& api, GameVars& vars);
    ScriptVm(const ScriptVm&) = delete;
    ScriptVm& operator=(const ScriptVm&) = delete;

    // Raumskript übernehmen (file muss leben, solange die VM es benutzt). room ist "gebiet/raum" (Schlüssel der
    // Raumvariablen), level das Gebiet. Die Daten werden frisch kopiert (Datenvariablen gelten je Raumbesuch,
    // vermutet), dahinter liegen die Namen von Gebiet und Raum als Zeichenketten, auf die CURRENT_LEVEL und
    // CURRENT_SCENE zeigen (vermutet: Skripte geben sie wie "gno", "boilarea" an Funktionen weiter).
    void load(const ScriptFile& file, const std::string& room, const std::string& level);
    bool loaded() const { return file_ != nullptr; }
    const std::string& room() const { return room_; }
    const std::string& level() const { return level_; }

    // Betreten: script_time = 0, Skript 0 starten.
    Status enter();
    // Ein Takt: script_time += step; setzt einen angehaltenen Lauf fort, sonst Skript 1.
    Status tick(int32_t time_step = 1);
    // Verlassen: verwirft einen angehaltenen Lauf und führt Skript 2 ohne Warten bis zum Ende aus.
    Status leave();
    // Beliebiges Skript sofort ausführen (Figurenskripte, Tests). Ein angehaltener Lauf bleibt angehalten und wird
    // von diesem Aufruf nicht berührt; wartet das Skript selbst, wird der Aufruf ohne Warten fortgesetzt.
    Status run(uint32_t script);
    // Calls a function outside of a script, with addresses of this script as arguments (command lists of figures).
    int32_t call(uint32_t function, const int32_t* args, size_t argc);
    bool waiting() const { return !pending_.frames.empty(); }

    // Für GameApi während eines Aufrufs: Lauf vor dieser Anweisung anhalten, im nächsten Takt wiederholen.
    void request_wait() { wait_requested_ = true; }

    // Daten des Raumskripts.
    uint32_t data_words() const { return uint32_t(data_.size()); }
    static int32_t data_address(uint32_t word) { return kDataBase + int32_t(word) * 4; }
    bool is_data_address(int32_t v) const;
    int32_t data_var(uint32_t word) const;
    void set_data_var(uint32_t word, int32_t v);
    // Wort an Adresse + 4 * index (0 und Zähler bad_data, wenn außerhalb).
    int32_t read_word(int32_t address, int32_t index = 0) const;
    void write_word(int32_t address, int32_t index, int32_t v);
    // Nullterminierte Zeichenkette an einer Datenadresse (leer, wenn keine).
    std::string read_string(int32_t address) const;
    // Für Protokolle: Zeichenkette in Anführungszeichen, "&wort" für andere Datenadressen, "fn:<nr>" für
    // Funktionsverweise, sonst die Zahl.
    std::string describe(int32_t v) const;

    GameVars& vars() { return vars_; }
    GameApi& api() { return api_; }
    const Stats& stats() const { return stats_; }
    // Rückruf nach jedem Funktionsaufruf (Protokoll, -script-trace).
    void set_trace(std::function<void(const CallTrace&)> trace) { trace_ = std::move(trace); }

private:
    enum class FrameKind { Script, Block, If, While, Switch };

    struct Frame {
        const std::vector<ScriptStmt>* body = nullptr;
        size_t pc = 0;
        FrameKind kind = FrameKind::Block;
        const ScriptStmt* loop = nullptr;  // While: die Schleife
        uint32_t iterations = 0;
        int32_t script = -1;  // Script: Nummer
        int8_t last_if = -1;  // Ergebnis der letzten If-Anweisung in diesem Block (-1 keine)
    };

    struct Thread {
        std::vector<Frame> frames;
        uint32_t depth = 0;  // Script-Rahmen im Stapel
    };

    Status start(Thread& t, uint32_t script, bool allow_wait);
    Status execute(Thread& t, bool allow_wait);
    void push_script(Thread& t, uint32_t script);
    void finish_frame(Thread& t);
    void do_break(Thread& t);
    void do_return(Thread& t);

    int32_t eval(const ScriptExpr& e);
    int32_t operand(const ScriptOperand& o);
    int32_t call(const ScriptOperand& o);
    void assign(const ScriptStmt& s);
    bool data_index(int64_t word, uint32_t& out) const;
    int32_t current_script(const Thread& t) const;

    GameApi& api_;
    GameVars& vars_;
    const ScriptFile* file_ = nullptr;
    std::string room_, level_;
    std::vector<int32_t> data_;
    Thread pending_;
    int32_t calling_script_ = -1;
    bool wait_requested_ = false;
    mutable Stats stats_;  // auch aus lesenden Zugriffen gezählt (bad_data)
    std::function<void(const CallTrace&)> trace_;
};

}  // namespace silver

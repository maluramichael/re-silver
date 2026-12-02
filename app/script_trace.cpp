#include "script_trace.h"

#include <stdexcept>
#include <string>
#include <vector>

#include "assets/script.h"
#include "core/file.h"
#include "core/log.h"
#include "script/functions.h"
#include "script/null_api.h"
#include "script/vm.h"

namespace silver {

void run_script_trace(const GameData& data, const std::string& room, int ticks) {
    size_t slash = room.find('/');
    if (slash == std::string::npos) throw std::runtime_error("-script-trace erwartet gebiet/raum, nicht " + room);
    const std::string level = room.substr(0, slash), name = room.substr(slash + 1);
    const std::string rel = "levels/" + room + "/" + name + ".sct";
    std::vector<uint8_t> bytes = read_file(data.path(rel));
    ScriptFile file = parse_script({bytes.data(), bytes.size()});

    NullApi api;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(file, room, level);
    int tick = 0;
    vm.set_trace([&](const ScriptVm::CallTrace& t) {
        const FunctionInfo* fi = function_info(t.function);
        std::string line = fi ? fi->name : "fn_" + std::to_string(t.function);
        line += "(";
        for (size_t i = 0; i < t.argc; ++i) line += (i ? ", " : "") + vm.describe(t.args[i]);
        line += ") = " + vm.describe(t.result);
        log_line("Skript %s Takt %3d S%-2d %3u %s", room.c_str(), tick, t.script, t.function, line.c_str());
    });
    log_line("Skript %s: %s, %zu Skripte, %u Datenwörter; Skript 0, dann %d Takte Skript 1 gegen die NullApi",
             room.c_str(), rel.c_str(), file.scripts.size(), file.data_words(), ticks);
    vm.enter();
    for (tick = 1; tick <= ticks; ++tick) vm.tick();
    const ScriptVm::Stats& s = vm.stats();
    log_line("Skript %s: %llu Anweisungen, %llu Aufrufe von %zu Funktionen; while-Grenze %llu, Abbruch %llu, "
             "Daten außerhalb %llu, room_state %d, is_room_cleared %d",
             room.c_str(), (unsigned long long)s.statements, (unsigned long long)s.calls, s.calls_per_function.size(),
             (unsigned long long)s.while_limits, (unsigned long long)s.aborted, (unsigned long long)s.bad_data,
             vars.scene_field(room, GameVars::kRoomState), vars.scene_field(room, GameVars::kRoomCleared));
}

}  // namespace silver

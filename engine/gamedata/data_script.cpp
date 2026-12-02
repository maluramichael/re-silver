#include "gamedata/data_script.h"

#include <cstring>

#include "assets/game_data.h"
#include "core/file.h"

namespace silver {

DataScript::DataScript(const GameData& data, const std::string& rel) : rel_(rel) {
    bytes_ = read_file(data.path(rel));
    file_ = parse_script({bytes_.data(), bytes_.size()});
    vm_.reset(new ScriptVm(api_, vars_));
    vm_->load(file_, rel, "");
    vars_.set_global(GameVars::kScriptObject, kObject);
    const int sel = global_index("global_selected_weapon");
    if (sel >= 0) vars_.set_global(uint32_t(sel), kUnset);
    // Skript 0 setzt Werte, Skript 1 (wo vorhanden) die Tabellen der Figur. Beides ohne Warten (run()).
    for (uint32_t s = 0; s < 2 && s < file_.scripts.size(); ++s) {
        ScriptVm::Status st = vm_->run(s);
        ++scripts_run_;
        if (st == ScriptVm::Status::Aborted) aborted_ = true;
    }
}

int DataScript::global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::strcmp(n, name) == 0) return int(b);
    }
    return -1;
}

int32_t DataScript::global(const char* name) const {
    int b = global_index(name);
    return b < 0 ? 0 : vars_.global(uint32_t(b));
}

std::vector<int32_t> DataScript::words_until(int32_t address, int32_t end_value, size_t limit) const {
    std::vector<int32_t> out;
    if (!is_address(address)) return out;
    for (size_t i = 0; i < limit; ++i) {
        if (!is_address(address + int32_t(i) * 4)) break;
        int32_t w = word(address, int32_t(i));
        if (w == end_value) break;
        out.push_back(w);
    }
    return out;
}

float word_as_float(int32_t w) {
    float f;
    std::memcpy(&f, &w, 4);
    return f;
}

}  // namespace silver

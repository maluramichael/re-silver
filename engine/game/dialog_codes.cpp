#include "game/dialog_codes.h"

#include <cctype>
#include <stdexcept>

#include "assets/game_data.h"
#include "assets/script.h"
#include "core/file.h"
#include "script/game_vars.h"
#include "script/null_api.h"
#include "script/vm.h"

namespace silver::game {

namespace {

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool matches(const std::string& entry, const std::string& name) {
    if (name.empty() || entry.size() < name.size() || entry.compare(0, name.size(), name) != 0) return false;
    if (entry.size() == name.size()) return true;
    const char next = entry[name.size()];
    return !(next >= 'A' && next <= 'Z');
}

}  // namespace

std::string DialogCodes::code_for(const std::string& name) const {
    const std::string n = upper(name);
    for (const auto& e : entries)
        if (matches(e.second, n)) return e.first;
    return std::string();
}

std::string DialogCodes::name_for(const std::string& code) const {
    const std::string c = upper(code);
    for (const auto& e : entries) {
        if (e.first != c) continue;
        std::string n;
        for (char ch : e.second) {
            if (!(ch >= 'A' && ch <= 'Z')) break;
            n += ch;
        }
        return n;
    }
    return std::string();
}

bool DialogCodes::has_code(const std::string& code) const {
    const std::string c = upper(code);
    for (const auto& e : entries)
        if (e.first == c) return true;
    return false;
}

DialogCodes load_dialog_codes(const GameData& data) {
    std::vector<uint8_t> bytes = read_file(data.path("chars/charstat.sct"));
    ScriptFile file = parse_script({bytes.data(), bytes.size()});
    NullApi api;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(file, "chars", "chars");
    vm.enter();
    static const uint32_t var = global_index("tricode_names_pp");
    if (var >= GameVars::kGlobalCount)
        throw std::runtime_error("charstat.sct: Spielvariable tricode_names_pp unbekannt");
    const int32_t list = vars.global(var);
    if (!vm.is_data_address(list)) throw std::runtime_error("charstat.sct: tricode_names_pp nicht gesetzt");
    DialogCodes out;
    for (int32_t i = 0; i < 4096; i += 2) {
        const int32_t code = vm.read_word(list, i);
        if (!vm.is_data_address(code)) break;  // 0 am Ende
        const int32_t name = vm.read_word(list, i + 1);
        out.entries.push_back({upper(vm.read_string(code)), vm.is_data_address(name) ? vm.read_string(name) : ""});
    }
    if (out.entries.empty()) throw std::runtime_error("charstat.sct: Kürzelliste leer");
    static const uint32_t overrides_var = global_index("char_override_names_pp");
    const int32_t overrides = vars.global(overrides_var);
    for (int32_t i = 0; vm.is_data_address(overrides) && i < 64; i += 2) {
        const int32_t name = vm.read_word(overrides, i);
        if (!vm.is_data_address(name)) break;
        out.overrides.push_back({vm.read_string(name), vm.read_word(overrides, i + 1)});
    }
    return out;
}

std::string dialog_name_for(const std::string& character_id, const std::string& folder) {
    if (!folder.empty()) return upper(folder);
    std::string s = upper(character_id);
    while (!s.empty() && (s.back() == '.' || s.back() == '!' || s.back() == '*')) s.pop_back();
    if (!s.empty() && std::string("HNFBI").find(s[0]) != std::string::npos) s = s.substr(1);
    while (!s.empty() && std::isdigit(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

bool is_hero_code(const std::string& code) {
    const std::string c = upper(code);
    return c == "DVD" || c == "SEK" || c == "VIV" || c == "JUG" || c == "CAG" || c == "CHI";
}

}  // namespace silver::game

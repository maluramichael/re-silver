#include "game/magic_fx.h"

#include <algorithm>
#include <map>
#include <memory>

#include "assets/game_data.h"
#include "gamedata/data_script.h"

namespace silver::game {

namespace {
const char* const kGamevars[] = {
    "area_fire_fx_scripts", "area_earth_fx_scripts",     "area_light_fx_scripts", "area_acid_fx_scripts",
    "area_ice_fx_scripts",  "area_lightning_fx_scripts", "char_gen_fx_scripts",   "misc_fx_scripts",
};
constexpr int kMaxScriptWords = 2000;
constexpr int kMaxScripts = 200;
}  // namespace

const char* fx_table_gamevar(FxTable t) {
    const size_t i = size_t(t);
    return i < size_t(FxTable::Count) ? kGamevars[i] : "";
}

int32_t FxScript::length() const {
    int32_t t = -1;
    for (const FxCommand& c : commands) t = std::max(t, c.time);
    return t + 1;
}

const FxScript* FxScriptTables::get(FxTable t, int index) const {
    const size_t i = size_t(t);
    if (i >= size_t(FxTable::Count) || index < 0 || size_t(index) >= tables[i].size()) return nullptr;
    return &tables[i][size_t(index)];
}

FxScriptTables load_fx_scripts(const GameData& data) {
    FxScriptTables out;
    std::unique_ptr<DataScript> ds;
    try {
        ds.reset(new DataScript(data, "chars/fxscrdef.sct"));
    } catch (const std::exception& e) {
        out.warnings.push_back(std::string("fxscrdef.sct: ") + e.what());
        return out;
    }
    for (size_t t = 0; t < size_t(FxTable::Count); ++t) {
        const int32_t list = ds->global(kGamevars[t]);
        if (!ds->is_address(list)) {
            out.warnings.push_back(std::string(kGamevars[t]) + " nicht gesetzt");
            continue;
        }
        // Die Liste ist eine Folge von Zeigern; sie endet, wo das nächste Wort kein Zeiger ist (dort beginnt der
        // erste Datensatz des nächsten Effekts).
        for (int k = 0; k < kMaxScripts; ++k) {
            const int32_t p = ds->word(list, k);
            if (!ds->is_address(p)) break;
            FxScript s;
            s.element = uint32_t(ds->word(p, 0));
            int i = 1;
            while (i < kMaxScriptWords) {
                const int32_t op = ds->word(p, i);
                if (op == -1) {
                    s.terminated = ds->word(p, i + 1) == -1 && ds->word(p, i + 2) == -1;
                    break;
                }
                // Befehl 6: fünf Wörter ohne Takt (sofort); sonst ein Argument und der Takt.
                const int n = op == 6 ? 6 : 3;
                FxCommand c;
                c.op = op;
                if (op == 6) {
                    for (int a = 1; a < n; ++a) c.args.push_back(ds->word(p, i + a));
                    c.time = 0;
                } else {
                    c.args.push_back(ds->word(p, i + 1));
                    c.time = ds->word(p, i + 2);
                }
                s.commands.push_back(c);
                i += n;
            }
            if (!s.terminated)
                out.warnings.push_back(std::string(kGamevars[t]) + " " + std::to_string(k) + ": kein Ende -1 -1 -1");
            out.tables[t].push_back(std::move(s));
        }
    }
    out.loaded = true;
    return out;
}

const FxScriptTables& fx_scripts(const GameData& data) {
    static std::map<std::string, std::unique_ptr<FxScriptTables>> cache;
    std::unique_ptr<FxScriptTables>& p = cache[data.root()];
    if (!p) p.reset(new FxScriptTables(load_fx_scripts(data)));
    return *p;
}

FxState fx_state_at(const FxScript& s, int32_t t) {
    FxState st;
    for (const FxCommand& c : s.commands) {
        if (c.time > t) continue;
        if (c.op == 7 && !c.args.empty()) st.light = c.args[0];
        if (c.op == 13 && !c.args.empty()) st.fade = c.args[0];
    }
    st.ended = t >= s.length();
    return st;
}

}  // namespace silver::game

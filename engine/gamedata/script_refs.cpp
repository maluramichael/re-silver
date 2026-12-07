// Statische Verweise aus den Raumskripten: Aufrufe mit festen Argumenten (Zahl oder Zeichenkette aus dem
// Datenabschnitt). Funktionsnummern und Argumentlage nach silver-sct docs/catalog/functions.md (nur gelesen),
// Argumentzahl je Funktion belegt in engine/script/functions.cpp.
#include "gamedata/script_refs.h"

#include <cctype>

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Walker {
    const ScriptFile& file;
    const std::function<void(const ScriptCallRef&)>& fn;

    ScriptArg arg(const ScriptExpr& e) const {
        ScriptArg a;
        if (e.items.size() != 1) return a;
        const ScriptExprItem& it = e.items[0];
        if (it.kind == ScriptItemKind::Int) {
            a.kind = ScriptArg::Int;
            a.value = it.value;
        } else if (it.kind == ScriptItemKind::Operand && it.operand.kind == ScriptOperandKind::AddrOf &&
                   !it.operand.negated) {
            a.kind = ScriptArg::String;
            a.text = file.data_string(it.operand.value);
            a.value = int32_t(it.operand.value);
        }
        return a;
    }

    void operand(const ScriptOperand& o) const {
        if (o.kind == ScriptOperandKind::Call) {
            ScriptCallRef c;
            c.function = o.value;
            for (const ScriptExpr& e : o.args) c.args.push_back(arg(e));
            fn(c);
        }
        for (const ScriptExpr& e : o.args) expr(e);
    }

    void expr(const ScriptExpr& e) const {
        for (const ScriptExprItem& it : e.items) {
            if (it.kind == ScriptItemKind::Operand) operand(it.operand);
            for (const ScriptExpr& r : it.rhs) expr(r);
        }
    }

    void stmts(const std::vector<ScriptStmt>& body) const {
        for (const ScriptStmt& s : body) {
            if (s.kind == ScriptStmtKind::Call || s.kind == ScriptStmtKind::Assign) operand(s.target);
            expr(s.expr);
            stmts(s.body);
        }
    }
};

}  // namespace

void visit_script_calls(const ScriptFile& file, const std::function<void(const ScriptCallRef&)>& fn) {
    Walker w{file, fn};
    for (const Script& s : file.scripts)
        if (s.parent < 0) w.stmts(s.body);
}

std::string lower_name(const std::string& s) {
    return lower(s);
}

}  // namespace silver

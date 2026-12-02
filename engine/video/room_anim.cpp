#include "video/room_anim.h"

namespace silver {
namespace {

struct Walker {
    const ScriptFile& file;
    uint32_t script = 0;
    int x = -1, y = -1;
    std::vector<RoomAnimPlacement> out;

    static bool single_int(const ScriptExpr& e, int32_t& v) {
        if (e.items.size() != 1 || e.items[0].kind != ScriptItemKind::Int) return false;
        v = e.items[0].value;
        return true;
    }

    void operand(const ScriptOperand& op) {
        for (const ScriptExpr& a : op.args) expr(a);
        if (op.kind != ScriptOperandKind::Call || op.value != kScriptFnPlay2dAnim || op.args.empty()) return;
        const ScriptExpr& name = op.args[0];
        if (name.items.size() != 1 || name.items[0].kind != ScriptItemKind::Operand ||
            name.items[0].operand.kind != ScriptOperandKind::AddrOf)
            return;
        RoomAnimPlacement p;
        p.name = file.data_string(name.items[0].operand.value);
        p.x = x;
        p.y = y;
        p.script = script;
        int32_t r = -1;
        p.repeat = op.args.size() > 1 && single_int(op.args[1], r) ? r : -1;
        out.push_back(p);
    }

    void expr(const ScriptExpr& e) {
        for (const ScriptExprItem& it : e.items) {
            if (it.kind == ScriptItemKind::Operand) operand(it.operand);
            for (const ScriptExpr& r : it.rhs) expr(r);
        }
    }

    void stmts(const std::vector<ScriptStmt>& body) {
        for (const ScriptStmt& s : body) {
            expr(s.expr);
            if (s.kind == ScriptStmtKind::Call) operand(s.target);
            if (s.kind == ScriptStmtKind::Assign) {
                const ScriptOperand& t = s.target;
                int32_t v = 0;
                if (t.kind == ScriptOperandKind::GameVar && t.value == 2 && s.assign == ScriptAssignOp::Set &&
                    single_int(s.expr, v)) {
                    if (t.b == kGameVarSmackerX) x = v;
                    if (t.b == kGameVarSmackerY) y = v;
                }
            }
            stmts(s.body);
        }
    }
};

}  // namespace

std::vector<RoomAnimPlacement> find_room_anims(const ScriptFile& script) {
    Walker w{script};
    for (size_t i = 0; i < script.scripts.size(); ++i) {
        if (script.scripts[i].parent >= 0) continue;  // verschachtelt: steckt schon im umgebenden Block
        w.script = uint32_t(i);
        w.x = w.y = -1;
        w.stmts(script.scripts[i].body);
    }
    return w.out;
}

}  // namespace silver

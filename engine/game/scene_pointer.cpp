#include "game/scene_pointer.h"

#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "script/game_vars.h"

namespace silver::game {

ScenePointer scene_pointer(const GameSession& g) {
    if (g.force_scrolling()) return ScenePointer::Watch;
    const bool cutscene = g.input_system() == 2, dialog = g.input_system() == 4;
    if (!cutscene && !dialog) return ScenePointer::Free;
    if (g.vars().global(GameVars::kOutroActive) != 0) return ScenePointer::Hidden;
    const ui::DialogStep* line = dialog ? g.dialog().line() : nullptr;
    return line && line->prompt ? ScenePointer::Choose : ScenePointer::Watch;
}

}  // namespace silver::game

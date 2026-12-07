// Autopilot (engine/game/autopilot): klickt Dialoge und Filme durch, ohne etwas zu spielen. Die Handlungstests
// (test_story) benutzen denselben Code.
#include <string>

#include "assets/game_data.h"
#include "check.h"
#include "game/autopilot.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/story.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

SILVER_TEST_DATA(autopilot_new_game) {
    GameData data(game_dir);
    GameSession plain(data), piloted(data);
    plain.new_game();
    piloted.new_game();
    Autopilot pilot;
    int lines = 0;
    uint32_t serial = 0;
    for (int i = 0; i < 6000 && piloted.room().name != GameSession::kHomeRoom; ++i) {
        pilot.step(piloted);
        piloted.tick();
        if (piloted.dialog().serial() != serial) serial = piloted.dialog().serial(), ++lines;
    }
    check(piloted.room().name == GameSession::kHomeRoom, "Vorspiel durchgeklickt bis davhouse (" +
                                                             std::to_string(piloted.ticks()) + " Takte, " +
                                                             std::to_string(lines) + " Dialogschritte)");
    for (int64_t i = 0; i < piloted.ticks(); ++i) plain.tick();
    check(plain.room().name == "verdante/dockside" && plain.dialog().active(),
          "ohne Autopilot wartet das Vorspiel auf einen Klick");
}

// Schnappschüsse (engine/game/snapshots): an beliebigen Takten angefordert, geschrieben sobald das Spiel speichern
// kann, je Raumwechsel einer in einen Ordner; die Dateien sind gewöhnliche Spielstände.
#include <windows.h>

#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/savegame.h"
#include "game/snapshots.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

SILVER_TEST_DATA(snapshot_write_load_and_rooms) {
    GameData data(game_dir);
    const std::string dir = path_join(exe_directory(), "snapshot_test");
    const std::string file = path_join(dir, "stand.sav");
    const std::vector<std::string> rooms = {path_join(dir, "001-gno_boilarea.sav"),
                                            path_join(dir, "002-verdante_davhouse.sav")};
    for (const std::string& f : rooms) DeleteFileA(f.c_str());
    DeleteFileA(file.c_str());

    GameSession s(data);
    s.start_in("gno/boilarea");
    Snapshots snaps(dir);
    for (int i = 0; i < 20; ++i) {
        s.tick();
        if (i == 10) snaps.request(file);
        snaps.step(s);
        if (i == 10) check(snaps.waiting() == 0 && file_exists(file), "angefordert und im selben Takt geschrieben");
    }
    check(file_exists(rooms[0]), "ein Stand für den ersten Raum");
    GameSession loaded(data);
    const SaveGame g = read_save_file(file);
    load_session(loaded, {g.session.data(), g.session.size()});
    check(g.info.ticks == 11 && loaded.room().name == "gno/boilarea", "geladen: Raum und Takt des Schnappschusses");
    for (int i = 11; i < 20; ++i) loaded.tick();
    check(loaded.state_hash() == s.state_hash(), "von dort weitergerechnet: derselbe Zustand");

    // Mitten in einem Dialog geht kein Spielstand: die Anforderung wartet.
    s.debug_goto("verdante/davhouse");
    bool waited = false;
    std::string late = path_join(dir, "spaet.sav");
    DeleteFileA(late.c_str());
    for (int i = 0; i < 6000 && !file_exists(late); ++i) {
        s.tick();
        if (s.dialog().active() && !waited) {
            snaps.request(late);
            waited = true;
        }
        if (s.dialog().phase() == DialogPhase::Line && i % 20 == 0)
            s.submit(Command::simple(Command::Kind::DialogNext));
        if (s.dialog().phase() == DialogPhase::Question && i % 20 == 0) s.submit(Command::dialog_answer(true));
        snaps.step(s);
        if (s.dialog().active() && file_exists(late)) break;
    }
    check(waited && file_exists(late) && !s.dialog().active(), "im Dialog angefordert, danach geschrieben");
    check(file_exists(rooms[1]), "ein Stand für den zweiten Raum");

    for (const std::string& f : rooms) DeleteFileA(f.c_str());
    DeleteFileA(file.c_str());
    DeleteFileA(late.c_str());
    RemoveDirectoryA(dir.c_str());
}

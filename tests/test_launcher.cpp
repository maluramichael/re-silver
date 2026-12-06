// Launcher (launcher/launcher_logic.*, docs/launcher.md) ohne Fenster: Kommandozeile aus den Schaltern.
#include <string>

#include "check.h"
#include "launcher_logic.h"

using namespace silver::launcher;
using silver::test::check;

SILVER_TEST(launcher_command_line) {
    Prefs p;
    check(build_command_line(p) == L"-shell", "ohne alles: Spielablauf");
    p.game_dir = L"C:\\GOG Games\\Silver";
    check(build_command_line(p) == L"-shell -data \"C:\\GOG Games\\Silver\"", "Spielordner in Anführungszeichen");
    p.game_dir = L"D:\\Spiele\\Silver\\";
    check(build_command_line(p) == L"-shell -data \"D:\\Spiele\\Silver\\.\"", "Backslash am Ende gesichert");
    p.game_dir = L"C:\\g";
    p.skip_intro = true;
    p.mute = true;
    p.background = true;
    p.combat_bot = true;
    check(build_command_line(p) == L"-shell -data \"C:\\g\" -skipintro -combat-bot -mute -background", "Schalter des Spielablaufs");
    p.play_intro = true;
    check(build_command_line(p).find(L"-playintro") != std::wstring::npos &&
              build_command_line(p).find(L"-skipintro") == std::wstring::npos,
          "-playintro schlägt -skipintro");
    p.room = L"gno/boilarea";
    p.shot = L"C:\\bild.bmp";
    p.shot_at = 2.5;
    p.quit_after = 4;
    p.extra = L"-scale 2";
    check(build_command_line(p) == L"-game gno/boilarea -data \"C:\\g\" -mute -background -shot \"C:\\bild.bmp\" -shot-at 2.5 -quit 4 -scale 2",
          "Startraum: -game, Aufnahme, Zeitlimit, weitere Schalter");
    check(valid_room(L"gno/boilarea") && valid_room(L"rain/cld_rd_3") && !valid_room(L"gno") && !valid_room(L"a/b/c") &&
              !valid_room(L"gno/boil area") && !valid_room(L"gno/x -quit") && !valid_room(L"/x") && !valid_room(L""),
          "Raumname: gebiet/raum, nichts einschleusbar");
    Prefs bad;
    bad.room = L"gno/x -mute";
    check(build_command_line(bad) == L"-shell", "ungültiger Raum wird ignoriert");
}

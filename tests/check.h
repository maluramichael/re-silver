#pragma once
// Testrahmen: re/test.h aus anvil (re-playbook Abschnitt 27), hier nur unter den Namen dieses Projekts.
// Jede tests/test_*.cpp registriert Fälle mit SILVER_TEST(name) { ... } und prüft mit check(bedingung, text). Fälle
// bekommen das Spielverzeichnis als game_dir. SILVER_TEST_DATA(name): Fall braucht Spieldaten; fehlt
// <spielverzeichnis>/fixed.pal (GitHub-Runner, leerer Ordner), wird er übersprungen und gemeldet.
// main() liefert anvil (src/test_main.cpp bzw. test_main_posix.cpp, tests/CMakeLists.txt, re_test_main):
//   silver_test.exe <spielverzeichnis> [filter]
// Ohne Filter entsteht test-results.json neben der Exe (Grundlage von tools/progress.py). Der Lauf begrenzt seinen
// Speicher (SILVER_TEST_MEM_MB, Vorgabe 4096, 0 aus) und läuft im Hintergrundmodus. Im Leck-Build von
// tools/check.ps1 läuft jeder Fall zweimal, Fälle müssen also wiederholbar sein.
#include "re/test.h"

#define SILVER_TEST RE_TEST
#define SILVER_TEST_DATA RE_TEST_DATA

namespace silver::test {

using re::test::check;
using re::test::progress;

// Nach dem Betreten eines Raums führt jeder Ausgang erst nach 32 Takten (engine/game/doors.cpp).
template <class Session>
void wait_doors(Session& s) {
    for (int i = 0; i < 40; ++i) s.tick();
}

}  // namespace silver::test

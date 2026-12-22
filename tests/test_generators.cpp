// Gegnergeneratoren (game/generators.*, docs/module-kampf.md, Karte 3293) ohne Fenster.
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>

#include "assets/game_data.h"
#include "check.h"
#include "game/game_session.h"
#include "game/generators.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {
std::string fmt(const char* f, double a = 0, double b = 0) {
    char buf[200];
    std::snprintf(buf, sizeof(buf), f, a, b);
    return buf;
}
}  // namespace

// rain/adesew02: der Raum startet mit run_enemy_generator (zwei Wellen zu vier Skaven an den Türen A, B, A, Pause
// 50 bis 150 Takte, neue Welle bei weniger als 4 Gegnern). Die Gegner erscheinen über Zeit, nie mehr als acht auf
// einmal.
SILVER_TEST_DATA(generators_enemy_waves) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("rain/adesew02", -1, 1);
    check(s.handled_counts().count(164) == 1, "run_enemy_generator (164) bedient");
    std::set<int32_t> seen;
    int peak = 0;
    for (int i = 0; i < 1800; ++i) {
        s.tick();
        int n = 0;
        for (const auto& kv : s.actors())
            if (kv.second.enemy && !kv.second.dead) {
                ++n;
                seen.insert(kv.second.handle);
            }
        peak = std::max(peak, n);
    }
    check(seen.size() >= 4, fmt("Gegner erscheinen über Zeit: %.0f verschiedene", double(seen.size())));
    check(peak <= 8, fmt("höchstens acht Gegner gleichzeitig (Spitze %.0f)", peak));
    check(s.generators().count() == 1, "ein Generator läuft");
}

// Spielstand mitten im Lauf: der Generator wird mit gespeichert (Version 8); nach dem Laden läuft der Raum gleich
// weiter.
SILVER_TEST_DATA(generators_savegame_roundtrip) {
    GameData data(game_dir);
    GameSession a(data);
    a.start_in("rain/adesew02", -1, 1);
    for (int i = 0; i < 300; ++i) a.tick();
    std::vector<uint8_t> blob;
    a.generators().write_state(blob);
    GameSession b(data);
    b.start_in("rain/adesew02", -1, 1);
    b.generators().read_state(ByteView(blob.data(), blob.size()), true);
    std::vector<uint8_t> again;
    b.generators().write_state(again);
    check(blob == again && !blob.empty(),
          fmt("Generatorzustand hin und zurück gleich (%.0f Byte)", double(blob.size())));
    bool threw = false;
    try {
        b.generators().read_state(ByteView(blob.data(), blob.size() / 2), false);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "abgeschnittene Daten werfen");
}

// Version 23 adds the loot (rain/btmstair: three items). A state from before ends each generator at its members and
// still loads, without loot.
SILVER_TEST_DATA(generators_savegame_loot) {
    GameData data(game_dir);
    GameSession a(data);
    a.start_in("rain/btmstair", -1, 1);
    a.tick();
    a.tick();
    std::vector<uint8_t> blob, again, old;
    a.generators().write_state(blob);
    GameSession b(data);
    b.start_in("rain/btmstair", -1, 1);
    b.generators().read_state(ByteView(blob.data(), blob.size()), true);
    b.generators().write_state(again);
    check(a.generators().count() == 1 && blob == again, "loot survives the round trip");
    const size_t loot_bytes = 4 * (1 + 3 + 1);  // count, three items, mask
    old.assign(blob.begin(), blob.end() - std::ptrdiff_t(loot_bytes));
    b.generators().read_state(ByteView(old.data(), old.size()), true, false);
    again.clear();
    b.generators().write_state(again);
    check(again.size() == old.size() + 8 && std::equal(old.begin(), old.end(), again.begin()),
          "a state of version 22 loads without loot");
}

// haven/pathend: run_wandering_generator stellt eine Gruppe an Lagen auf, die erst angreift, wenn ein Held in die Nähe
// kommt (oder sofort ohne Bedingung); is_wandering_generator_finished (10) ist erst 1, wenn alle tot sind.
SILVER_TEST_DATA(generators_wandering) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("haven/pathend", -1, 1);
    for (int i = 0; i < 120; ++i) s.tick();
    check(s.handled_counts().count(165) == 1, "run_wandering_generator (165) bedient");
    int enemies = 0;
    for (const auto& kv : s.actors())
        if (kv.second.enemy && !kv.second.dead) ++enemies;
    check(s.generators().count() >= 1 && enemies >= 1,
          fmt("Wanderer aufgestellt: %.0f Gegner, %.0f Generatoren", enemies, double(s.generators().count())));
    check(!s.generators().finished(Generators::kBase + 16), "nicht fertig, solange Gegner leben");
}

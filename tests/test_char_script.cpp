// Befehlslisten der Figuren (263, 277, game/char_script.h): jede Liste, die irgendein Raumskript übergibt, besteht nur
// aus bekannten Opcodes und endet mit 8 (so prüft auch die Original-Exe beim Setzen, 0x468410). Mit SILVER_SURVEY=1
// schreibt der Test jede Liste aus.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

#include "assets/game_data.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "game/char_script.h"
#include "gamedata/script_refs.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

SILVER_TEST_DATA(charscript_lists) {
    const GameData data(game_dir);
    const bool survey = std::getenv("SILVER_SURVEY") != nullptr;
    size_t calls = 0, dynamic = 0, bad = 0;
    std::map<int, int> ops;
    for (const std::string& path : data.find("sct")) {
        const std::vector<uint8_t> bytes = read_file(path);
        const ScriptFile sf = parse_script({bytes.data(), bytes.size()});
        const std::string name = path.substr(path.find_last_of("/\\") + 1);
        visit_script_calls(sf, [&](const ScriptCallRef& c) {
            if ((c.function != 263 && c.function != 277) || c.args.size() < 2) return;
            ++calls;
            if (c.args[1].kind != ScriptArg::String) {  // Adresse nicht fest im Code
                ++dynamic;
                return;
            }
            uint32_t w = uint32_t(c.args[1].value);
            if (survey) std::printf("     %s %u @%u:", name.c_str(), c.function, w);
            bool ok = false;
            while (w < sf.data_words()) {
                const int op = sf.data_word(w);
                const int argc = CharScripts::argc_of(op);
                if (argc < 0 || w + argc >= sf.data_words()) break;
                ++ops[op];
                if (survey) {
                    std::printf(" %d", op);
                    for (int i = 0; i < argc; ++i)
                        std::printf("%c%d", i ? ',' : '(', sf.data_word(w + 1 + i));
                    if (argc) std::printf(")");
                }
                if (op == 8) {
                    ok = true;
                    break;
                }
                w += uint32_t(argc) + 1;
            }
            if (survey) std::printf("\n");
            if (!ok) ++bad, std::printf("     %s: Liste @%d unlesbar\n", name.c_str(), c.args[1].value);
        });
    }
    std::printf("     %zu Aufrufe, %zu mit berechneter Adresse, Opcodes:", calls, dynamic);
    for (const auto& kv : ops) std::printf(" %d(x%d)", kv.first, kv.second);
    std::printf("\n");
    check(calls > 300, "Aufrufe von 263 und 277 gefunden: " + std::to_string(calls));
    check(bad == 0, "jede Liste besteht aus bekannten Opcodes und endet mit 8, unlesbar: " + std::to_string(bad));
}

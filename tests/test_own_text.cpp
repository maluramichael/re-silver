// Eigene Texte (engine/ui/own_text): jeder hat eine englische Fassung, die Zeichenschicht hat keine deutschen Texte an
// der Tabelle vorbei, und die russischen Schriften bekommen u und v.
#include <regex>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "game/key_bindings.h"
#include "gfx/surface.h"
#include "ui/own_text.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::ui;
using silver::test::check;

namespace {

bool ascii(const std::string& s) {
    for (const char c : s)
        if (static_cast<unsigned char>(c) >= 0x80) return false;
    return true;
}

// Texte, die ein Zeichenaufruf in engine/ui und app/game_*.cpp direkt nennt, obwohl sie ein Wort enthalten, und
// Latin-1-Escapes (so stehen deutsche Texte für die Spielschrift im Quelltext).
std::vector<std::string> literal_texts(const std::string& line) {
    static const std::regex latin1(R"("[^"]*\\x[c-fC-F][0-9a-fA-F][^"]*")");
    static const std::regex call(R"((\bdraw\w*\(|set_message\(|emplace_back\(|\brow\(|\bline\(|\btitle\())");
    static const std::regex not_text(R"((\b(sprites|font|get)\("[^"]*"\)|\{"[^"]*", ?\d+\}))");
    static const std::regex word(R"("[^"]*[A-Z]?[a-z]{2}[^"]*")");
    const std::string code = line.substr(0, line.find("//"));
    std::vector<std::string> out;
    std::smatch m;
    if (std::regex_search(code, m, latin1)) out.push_back(m.str());
    const std::string rest = std::regex_replace(code, not_text, "");
    if (out.empty() && std::regex_search(rest, call) && std::regex_search(rest, m, word) && m.str() != "\"Name: \"")
        out.push_back(m.str());
    return out;
}

// Erste und letzte Zeile, in der das Zeichen etwas zeichnet.
std::pair<int, int> drawn_rows(const Font& f, const Palette& pal, const std::string& text) {
    Surface s(40, 40);
    s.clear(0);
    f.draw(s, pal, 2, 2, text);
    int first = 40, last = -1;
    for (int i = 0; i < 40 * 40; ++i)
        if (s.pixels()[i] != 0) first = std::min(first, i / 40), last = std::max(last, i / 40);
    return {first, last};
}

}  // namespace

SILVER_TEST(own_text_english) {
    for (int i = 0; i < static_cast<int>(Own::Count); ++i) {
        const OwnText& t = own_entry(Own(i));
        const std::string n = "eigener Text " + std::to_string(i);
        check(static_cast<int>(t.id) == i, n + ": Reihenfolge wie Own");
        check(t.en && *t.en && ascii(t.en), n + ": englisch vorhanden, ASCII");
        check(t.de && (*t.de || t.id == Own::ErrorBox), n + ": deutsch vorhanden");
        const std::string ru = own_text(t.id, Lang::Russian);
        check(ru.find_first_of("uv") == std::string::npos, n + ": russisch ohne u und v der Spieldaten");
    }
    for (int i = 0; i < game::kKeyActionCount; ++i) {
        const game::KeyAction a = game::KeyAction(i);
        const std::string en = game::action_label(a, Lang::English);
        check(!en.empty() && ascii(en), "Taste " + game::action_ini_name(a) + ": englisch vorhanden");
        check(game::action_label(a, Lang::Russian).find_first_of("uv") == std::string::npos,
              "Taste " + game::action_ini_name(a) + ": russisch ohne u und v");
    }
    check(own_text(Own::Defaults, Lang::German) == "Standard" && own_text(Own::Defaults, Lang::English) == "Defaults",
          "Sprache wählt die Spalte");
    check(parse_language("German\r\n") == Lang::German && parse_language("") == Lang::German &&
              parse_language("English\r\n") == Lang::English && parse_language("Russian\r\n") == Lang::Russian &&
              parse_language("French") == Lang::English,
          "silver/language");
}

SILVER_TEST(own_text_no_literals) {
    check(literal_texts("    font.draw(s, t, 1, 2, \"H\\xe4ndler\");").size() == 1 &&
              literal_texts("    row(kX, on ? \"Modern\" : \"x\");").size() == 1 &&
              literal_texts("    sys.draw(s, p, 1, 2, assets_.sprites(\"slider\"), t.get(\"BACK\"));").empty(),
          "Probe: deutscher und nackter Text fallen auf, Schlüssel und Blattnamen nicht");
    std::string list;
    size_t files = 0;
    for (const char* dir : {"engine/ui", "app"}) {
        for (const DirEntry& e : list_directory(std::string(SILVER_SOURCE_DIR) + "/" + dir)) {
            // app: nur die Dateien des Spiels, die Ansichten (-font, -dialog, ...) sind Werkzeuge.
            const bool game_file = std::string(dir) != "app" || e.name.rfind("game_", 0) == 0;
            if (e.is_directory || !game_file || e.name == "own_text.cpp") continue;
            ++files;
            const std::vector<uint8_t> raw = read_file(std::string(SILVER_SOURCE_DIR) + "/" + dir + "/" + e.name);
            const std::string text(raw.begin(), raw.end());
            size_t start = 0;
            for (int number = 1; start < text.size(); ++number) {
                const size_t end = std::min(text.find('\n', start), text.size());
                const std::string line = text.substr(start, end - start);
                start = end + 1;
                if (line.find("log_line") != std::string::npos) continue;
                for (const std::string& found : literal_texts(line))
                    list += "\n     " + std::string(dir) + "/" + e.name + ":" + std::to_string(number) + " " + found;
            }
        }
    }
    check(files > 10 && list.empty(),
          "eigene Texte stehen in ui/own_text.cpp: " + std::to_string(files) + " Dateien" + list);
}

SILVER_TEST_DATA(own_text_latin_uv) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    for (const char* name : {"font", "systfont"}) {
        Font f = assets.font(name);
        f.add_latin_uv();
        const std::string n = name, u(1, char(kLatinU)), v(1, char(kLatinV));
        check(f.text_width(u) == f.text_width("n"), n + ": u so breit wie n");
        check(f.text_width(v) > 0 && f.text_width(v) < f.text_width("V"), n + ": v schmaler als V");
        const std::pair<int, int> low = drawn_rows(f, assets.palette(), "n");
        check(drawn_rows(f, assets.palette(), u) == low, n + ": u steht in den Zeilen von n");
        check(drawn_rows(f, assets.palette(), v) == low, n + ": v steht in den Zeilen von n");
    }
}

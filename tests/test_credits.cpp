// Abspann-Bildschirm: Programm aus der silver.exe (nur Anzahlen, keine Texte), Ablauf und Bildpunkte kopflos.
// Filter: silver_test.exe <spiel> credits
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "assets/credits_script.h"
#include "assets/game_data.h"
#include "assets/image.h"
#include "check.h"
#include "core/file.h"
#include "gfx/surface.h"
#include "ui/credits.h"

using namespace silver;
using silver::test::check;

namespace {

std::vector<uint32_t> drawn(const ui::Credits& c) {
    Surface s(640, 480);
    c.draw(s);
    return std::vector<uint32_t>(s.pixels(), s.pixels() + 640 * 480);
}

}  // namespace

SILVER_TEST_DATA(credits_screen) {
    GameData data(game_dir);
    // Programm aus der Exe der GOG-Fassung: neun Bilder in dieser Folge, 88 Textzeilen, 172 Zeilen.
    const std::vector<uint8_t> exe = read_file(path_join(data.root(), "silver.exe"));
    const CreditsScript script = parse_exe_credits({exe.data(), exe.size()});
    const CreditsScript fallback = pictures_only_credits();
    bool same = script.pictures.size() == 9 && fallback.pictures.size() == 9;
    for (size_t i = 0; same && i < 9; ++i)
        same = script.pictures[i].file == fallback.pictures[i].file && script.pictures[i].x == fallback.pictures[i].x &&
               script.pictures[i].y == fallback.pictures[i].y;
    check(same, "Bildtabelle der Exe: neun Einträge wie im Ersatz");
    int texts = 0, newlines = 0;
    std::vector<int> marks;
    for (const CreditsOp& op : script.ops) {
        texts += op.kind == CreditsOp::Kind::Text;
        newlines += op.kind == CreditsOp::Kind::NewLine;
        if (op.kind == CreditsOp::Kind::Picture) marks.push_back(op.arg);
    }
    check(texts == 88 && newlines == 172, "Programm: 88 Textzeilen, 172 Zeilen");
    check(marks == std::vector<int>({0, 1, 2, 3, 4, 5, 6, 7, 8, -1}), "Bildmarken 0 bis 8, dann alles ausblenden");

    ui::Credits credits(data);
    check(credits.has_text() && credits.line_height() == 33, "Texte aus der Exe, Zeilenabstand 33");
    std::vector<uint32_t> px = drawn(credits);
    check(std::count(px.begin(), px.end(), 0u) == 640 * 480, "Anfang: schwarz");

    // Die erste Marke (17. Zeile) erscheint nach 32 Bildern, dann 128 Bilder Ausblenden und 128 Einblenden.
    while ((credits.picture() != 0 || credits.fading()) && credits.ticks() < 400) credits.tick();
    check(credits.picture() == 0 && !credits.fading() && credits.ticks() >= 288 && credits.ticks() <= 296,
          "erstes Bild eingeblendet nach " + std::to_string(credits.ticks()) + " Bildern");
    const std::vector<uint8_t> file = read_file(data.path("levels/credit/david"));
    const RawImage david = parse_raw({file.data(), file.size()});
    px = drawn(credits);
    // Alle Punkte sind das Bild in seiner Palette, außer dort, wo Schrift liegt.
    int equal = 0, text = 0;
    for (int i = 0; i < 640 * 480; ++i) {
        if (px[size_t(i)] == david.palette.color(david.image.pixels[size_t(i)])) {
            ++equal;
            continue;
        }
        bool font_colour = false;  // Schriftfarben sind die ersten 32 Plätze
        for (int c = 0; c < 32 && !font_colour; ++c) font_colour = px[size_t(i)] == david.palette.color(uint8_t(c));
        text += font_colour;
    }
    check(equal > 640 * 480 * 9 / 10, "Bild und Palette: " + std::to_string(equal) + " Punkte gleich");
    check(text > 500 && equal + text == 640 * 480, "Rest ist Schrift in den Schriftfarben: " + std::to_string(text));

    // Jede Marke kommt einmal und in Reihenfolge, am Ende ist alles schwarz.
    std::vector<int> order{credits.picture()};
    std::vector<uint32_t> last;
    while (!credits.done() && credits.ticks() < 20000) {
        credits.tick();
        if (credits.picture() != order.back()) order.push_back(credits.picture());
        if (credits.ticks() == 11300) last = drawn(credits);
    }
    check(order == std::vector<int>({0, 1, 2, 3, 4, 5, 6, 7, 8}), "neun Bilder nacheinander");
    // Ende, wenn die 172. Zeile oben hinaus ist: 172 * 33 Pixel zu je zwei Bildern.
    check(credits.done() && credits.ticks() == 172 * 33 * 2,
          "Ende nach " + std::to_string(credits.ticks()) + " Bildern");
    check(!last.empty() && std::count(last.begin(), last.end(), 0u) == 640 * 480, "vor dem Ende alles ausgeblendet");

    // Ohne lesbare Exe: nur Bilder, derselbe Ablauf.
    bool refused = false;
    try {
        const uint8_t junk[64] = {'M', 'Z'};
        parse_exe_credits({junk, sizeof junk});
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "fremde Datei wird abgelehnt");
    int fallback_texts = 0;
    for (const CreditsOp& op : fallback.ops) fallback_texts += op.kind == CreditsOp::Kind::Text;
    check(fallback_texts == 0 && fallback.ops.back().kind == CreditsOp::Kind::End, "Ersatz ohne Text, mit Ende");
}

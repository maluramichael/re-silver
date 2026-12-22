// Eingabefolge (engine/game/input_script, -input): eine Sprache, eine Zeitbasis in Logiktakten.
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "game/input_script.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

struct Tick {
    InputFrame in;
    std::string typed;
    std::vector<InputEvent> rest;
};

std::vector<Tick> play(const std::string& script, int ticks) {
    InputPlayer p(parse_input_script(script));
    std::vector<Tick> out;
    for (int t = 0; t < ticks; ++t) {
        Tick x;
        p.step(t, x.in, x.typed, x.rest);
        out.push_back(x);
    }
    return out;
}

}  // namespace

SILVER_TEST(input_script_timing) {
    // wait in Sekunden zu 30 Takten, ticks in Takten; click drückt und lässt im nächsten Takt los.
    const std::vector<Tick> t = play("wait,1;click,100,200;shot,a.bmp;ticks,5;quit", 40);
    check(!t[29].in.ui.left_down && t[30].in.ui.left_pressed && t[30].in.ui.left_down && t[30].in.ui.mouse_x == 100 &&
              t[30].in.ui.mouse_y == 200,
          "click nach wait,1 bei Takt 30");
    check(t[31].in.ui.left_released && !t[31].in.ui.left_down && !t[32].in.ui.left_released, "losgelassen bei Takt 31");
    check(t[32].rest.size() == 1 && t[32].rest[0].kind == InputKind::Shot && t[32].rest[0].text == "a.bmp",
          "shot nach dem Klick (Takt 32)");
    check(t[38].rest.size() == 1 && t[38].rest[0].kind == InputKind::Quit, "ticks,5 nach dem shot: quit bei Takt 38");

    const std::vector<Tick> d = play("dclick,5,6", 5);
    check(d[0].in.ui.left_pressed && d[1].in.ui.left_released && d[2].in.ui.left_pressed && d[3].in.ui.left_released,
          "dclick: zwei Drücke im Abstand von 2 Takten");

    const std::vector<Tick> m = play("ctrl,1;down,10,10;drag,40,10;up;ctrl,0;key,j", 5);
    check(m[0].in.ctrl && m[0].in.ui.left_pressed && m[1].in.ctrl && m[1].in.ui.left_down && m[1].in.ui.mouse_x == 40 &&
              m[2].in.ui.left_released && !m[3].in.ctrl && m[3].in.ui.key('J') && m[3].typed == "j",
          "Kampfgeste: Strg halten, ziehen, loslassen, Taste");
    const std::vector<Tick> h = play("hold,w;ticks,2;release,w;ctrlclick,1,2", 5);
    check(h[0].in.key_down['W'] && h[1].in.key_down['W'] && !h[2].in.key_down['W'] && h[2].in.ctrl &&
              h[2].in.ui.left_pressed && !h[3].in.ctrl,
          "hold/release dauern 0 Takte, ctrlclick hält Strg nur beim Drücken");
    const std::vector<Tick> ty = play("type, Anfang;key,esc;key,f5", 3);
    check(ty[0].typed == " Anfang" && ty[1].in.ui.key(ui::kKeyEscape) && ty[2].in.ui.key(0x74),
          "type, Tasten esc und f5");
}

// The game moves the pointer (ring menu near an edge): it stays there until the script moves it.
SILVER_TEST(input_script_pointer_moved) {
    InputPlayer p(parse_input_script("rclick,5,5;ticks,2;click,30,40"));
    std::vector<InputEvent> rest;
    std::string typed;
    std::vector<InputFrame> f(5);
    p.step(0, f[0], typed, rest);
    p.set_mouse(100, 120);
    for (int t = 1; t < 5; ++t) p.step(t, f[size_t(t)], typed, rest);
    check(f[0].ui.mouse_x == 5 && f[0].ui.right_pressed, "right click at 5,5");
    check(f[1].ui.mouse_x == 100 && f[1].ui.mouse_y == 120 && f[1].ui.right_released, "then at 100,120");
    check(f[4].ui.mouse_x == 30 && f[4].ui.mouse_y == 40 && f[4].ui.left_pressed, "the next click has its own place");
}

SILVER_TEST(input_script_events_and_file) {
    const std::vector<InputEvent> e =
        parse_input_script("goto,gno/boilarea,2;var,5,-1;map;orb,3;exit,rain;exit,2;walk,1,2,3;snapshot,s.sav");
    check(e.size() == 8 && e[0].text == "gno/boilarea" && e[0].x == 2 && e[1].x == 5 && e[1].y == -1 && e[3].y == -1 &&
              e[4].x == -1 && e[4].text == "rain" && e[5].x == 2 && e[6].point.z == 3 &&
              e[7].kind == InputKind::Snapshot && e[7].tick == 7,
          "Werkzeuge: ein Takt je Befehl, Werte gelesen");
    bool threw = false;
    try {
        parse_input_script("wait,1;fly,1");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "unbekannter Befehl ist ein Fehler");

    const char* path = "input_script_test.txt";
    const std::string text = "# Probelauf\r\nwait,1\r\n  # noch ein Kommentar\r\nclick,1,2;key,esc\r\n\r\nquit\r\n";
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
    const std::vector<InputEvent> f = parse_input_script(read_input_script(std::string("@") + path));
    std::remove(path);
    check(f.size() == 4 && f[0].kind == InputKind::Press && f[0].tick == 30 && f[2].kind == InputKind::Key &&
              f[3].kind == InputKind::Quit && f[3].tick == 33,
          "@datei: Zeilen und ';' trennen, '#' ist Kommentar");
    check(read_input_script("wait,1") == "wait,1", "ohne @: das Argument selbst");
}

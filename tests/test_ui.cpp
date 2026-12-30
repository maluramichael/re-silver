// Oberfläche (Meilenstein 5): Schriften gegen alle ENG, Umbruch, Widgets, Animationsprogramme, Dialogablauf,
// Kartenorte, Menütexte. Filter: silver_test.exe <spiel> ui
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/script.h"
#include "assets/sprite_sheet.h"
#include "check.h"
#include "core/file.h"
#include "gfx/surface.h"
#include "ui/dialog_box.h"
#include "ui/font.h"
#include "ui/hud.h"
#include "ui/main_menu.h"
#include "ui/small_text.h"
#include "ui/speaker_portraits.h"
#include "ui/sprite_anim.h"
#include "ui/ui_assets.h"
#include "ui/widgets.h"
#include "ui/world_map.h"

using namespace silver;
using namespace silver::ui;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

struct EngFile {
    std::string path;
    Dialog dialog;
};

const std::vector<EngFile>& all_eng(const GameData& data) {
    static std::vector<EngFile> files;
    if (files.empty())
        for (const std::string& f : data.find("eng")) files.push_back({f, parse_dialog(view(read_file(f)))});
    return files;
}

std::string base_name(const std::string& p) {
    return p.substr(p.find_last_of("\\/") + 1);
}

UiInput mouse_at(int x, int y) {
    UiInput in;
    in.mouse_x = x;
    in.mouse_y = y;
    return in;
}

}  // namespace

// Zeichen in den ENG: nur druckbares ASCII, \f, \r und die sieben deutschen Zeichen in Windows-1252.
SILVER_TEST_DATA(ui_eng_charset) {
    GameData data(game_dir);
    std::map<int, size_t> high;
    size_t ff = 0, cr = 0, other = 0, replies = 0;
    for (const EngFile& e : all_eng(data))
        for (const DialogReply& r : e.dialog.replies) {
            ++replies;
            for (char ch : r.text) {
                const uint8_t c = uint8_t(ch);
                if (c == 0x0c)
                    ++ff;
                else if (c == 0x0d)
                    ++cr;
                else if (c >= 128)
                    ++high[c];
                else if (c < 32 || c == 127)
                    ++other;
            }
        }
    std::printf("     %zu Antworten, \\f %zu, \\r %zu\n", replies, ff, cr);
    for (const auto& h : high) std::printf("     0x%02x: %zu\n", h.first, h.second);
    check(all_eng(data).size() == 119, "119 ENG");
    check(replies == 2483, "2.483 Antworten (" + std::to_string(replies) + ")");
    check(ff == 710 && cr == 35 && other == 0, "Steuerzeichen nur \\f (710) und \\r (35)");
    const std::set<int> german = {0xc4, 0xd6, 0xdc, 0xdf, 0xe4, 0xf6, 0xfc};  // Ä Ö Ü ß ä ö ü in Windows-1252
    bool only_german = true;
    for (const auto& h : high) only_german = only_german && german.count(h.first);
    check(only_german && high.size() == 7, "Zeichen ab 128 sind genau Ä Ö Ü ß ä ö ü (Windows-1252)");
    check(high[0xfc] == 953 && high[0xe4] == 662 && high[0xdf] == 542, "Häufigkeit ü 953, ä 662, ß 542");
}

// Jede Schrift gegen jedes Zeichen aller ENG-Texte; Fehlende werden gezählt und als Stand festgehalten.
SILVER_TEST_DATA(ui_font_coverage) {
    GameData data(game_dir);
    UiAssets assets(data);
    // Stand: Zahl der fehlenden Zeichen (Vorkommen) und verschiedene fehlende Zeichen je Schrift.
    struct Expect {
        const char* font;
        size_t missing;
        size_t distinct;
    };
    const Expect expect[] = {
        {"font", 0, 0},            // alles vorhanden
        {"systfont", 2, 2},        // * und + (nur global.eng: "Ziffernblock *", "Ziffernblock +")
        {"smalfont", 123247, 29},  // a-z, ä, ö, ü (Großbuchstaben und Ä Ö Ü ß vorhanden)
        {"mapfont", 7191, 23},     // Ziffern und Satzzeichen ! & * + , - . / : < = > ?
        {"sysfont2", 3071, 14},    // ' * + / < = > und alle Umlaute samt ß
        {"medfont", 143328, 72},   // nur Ziffern und +
    };
    for (const Expect& ex : expect) {
        const Font& f = assets.font(ex.font);
        std::map<int, size_t> missing;
        size_t total = 0;
        for (const EngFile& e : all_eng(data))
            for (const DialogReply& r : e.dialog.replies)
                for (char ch : r.text) {
                    const uint8_t c = uint8_t(ch);
                    if (c < 32) continue;
                    ++total;
                    if (!f.has_glyph(c)) ++missing[c];
                }
        size_t count = 0;
        std::string list;
        for (const auto& m : missing) {
            count += m.second;
            char buf[16];
            std::snprintf(buf, sizeof(buf), m.first >= 32 && m.first < 127 ? "%c" : "<%02x>", m.first);
            list += buf;
        }
        std::printf("     %-9s %zu von %zu Zeichen fehlen, %zu verschiedene: %s\n", ex.font, count, total,
                    missing.size(), list.c_str());
        check(count == ex.missing && missing.size() == ex.distinct,
              std::string(ex.font) + ": " + std::to_string(count) + " fehlende Zeichen, " +
                  std::to_string(missing.size()) + " verschiedene");
    }
}

SILVER_TEST_DATA(ui_font_mapping) {
    GameData data(game_dir);
    UiAssets assets(data);
    const Font& font = assets.font("font");
    check(font.glyph('A') == 65 && font.glyph(0xc4) == 196 && font.glyph(0xdf) == 223,
          "font.spr: Bild = Zeichencode (A, Ä, ß)");
    check(font.glyph(128) == -1, "font.spr: 128 ist ein Platzhalter");
    const Font& s2 = assets.font("sysfont2");
    check(
        s2.glyph('A') == 0 && s2.glyph('a') == 26 && s2.glyph('0') == 52 && s2.glyph('?') == 62 && s2.glyph('-') == 71,
        "sysfont2: A 0, a 26, 0 52, ? 62, - 71");
    check(s2.glyph(0xe4) == -1, "sysfont2: kein ä");
    const Font& med = assets.font("medfont");
    check(med.glyph('0', 0) == 11 && med.glyph('+', 0) == 21 && med.glyph('5', 4) == 60 && med.glyph('9', 5) == 75,
          "medfont: Ziffern in sechs Farben ab Bild 11");
    const Font& small = assets.font("smalfont");
    check(small.glyph('A') == 65 && small.glyph('a') == -1, "smalfont: Großbuchstaben, keine Kleinbuchstaben");
    check(font.text_width("AA") == 2 * font.advance('A') && font.text_width("A\fA") == font.text_width("AA"),
          "Breite zählt Steuerzeichen nicht");
    check(font.line_height() > font.ascent(), "Zeilenhöhe größer als Oberlänge");
}

SILVER_TEST_DATA(ui_wrap) {
    GameData data(game_dir);
    UiAssets assets(data);
    const Font& f = assets.font("font");
    std::vector<TextPage> p = layout_text(f, "Hallo...? \fIst hier jemand?", 500);
    check(
        p.size() == 2 && p[0].lines.size() == 1 && p[0].lines[0] == "Hallo...?" && p[1].lines[0] == "Ist hier jemand?",
        "\\f teilt Seiten, Leerzeichen am Rand fallen weg");
    p = layout_text(f, "eins zwei\rdrei", 500);
    check(p.size() == 1 && p[0].lines.size() == 2 && p[0].lines[1] == "drei", "\\r bricht die Zeile");
    std::vector<std::string> w = wrap_line(f, "aaa bbb ccc ddd", f.text_width("aaa bbb") + 2);
    check(w.size() == 2 && w[0] == "aaa bbb" && w[1] == "ccc ddd", "Umbruch an Leerzeichen");
    w = wrap_line(f, "Donaudampfschifffahrtsgesellschaft", 60);
    bool fits = w.size() > 1;
    for (const std::string& l : w) fits = fits && f.text_width(l) <= 60;
    check(fits, "überlanges Wort wird hart geteilt");
    // Alle Antworten aller ENG im Dialogfeld: jede Zeile passt.
    size_t lines = 0, pages = 0, too_wide = 0;
    for (const EngFile& e : all_eng(data))
        for (const DialogReply& r : e.dialog.replies)
            for (const TextPage& pg : layout_text(f, r.text, DialogPanel::kText.w)) {
                ++pages;
                for (const std::string& l : pg.lines) {
                    ++lines;
                    if (f.text_width(l) > DialogPanel::kText.w) ++too_wide;
                }
            }
    std::printf("     %zu Seiten, %zu Zeilen bei %d Pixel Breite\n", pages, lines, DialogPanel::kText.w);
    check(too_wide == 0, "alle Zeilen aller Antworten passen ins Dialogfeld");
}

SILVER_TEST(ui_widgets_hit) {
    Button b(1, Rect{100, 100, 80, 20}, "x");
    check(b.hit(100, 100) && b.hit(179, 119) && !b.hit(180, 100) && !b.hit(99, 110),
          "Knopf: Rechteck mit offenem Rand");
    UiInput in = mouse_at(120, 110);
    in.left_down = in.left_pressed = true;
    check(!b.update(in) && b.pressed(), "Knopf: Drücken löst noch nicht aus");
    in.left_down = in.left_pressed = false;
    in.left_released = true;
    check(b.update(in), "Knopf: Loslassen über dem Knopf löst aus");
    in = mouse_at(120, 110);
    in.left_down = in.left_pressed = true;
    b.update(in);
    in = mouse_at(300, 300);
    in.left_released = true;
    check(!b.update(in), "Knopf: Loslassen daneben löst nicht aus");

    ListBox l(2, Rect{10, 10, 100, 60}, 20);
    l.set_items({"a", "b", "c", "d", "e"});
    check(l.visible_rows() == 3 && l.row_at(20, 10) == 0 && l.row_at(20, 69) == 2 && l.row_at(20, 70) == -1,
          "Liste: Zeile unter der Maus");
    UiInput down;
    down.key_pressed[kKeyDown] = true;
    for (int i = 0; i < 4; ++i) l.update(down);
    check(l.selected() == 3 && l.first() == 1 && l.row_at(20, 10) == 1, "Liste: Pfeil rollt mit der Auswahl");

    Slider s(3, 200, 100, 100, 50);
    check(s.value_at(0) == 0 && s.value_at(1000) == 100 && s.value_at(200) >= 49 && s.value_at(200) <= 51,
          "Schieber: Wert aus der Lage, Mitte = halb");
    check(s.hit(200, 100) && !s.hit(200, 130), "Schieber: Trefferfläche");
}

SILVER_TEST_DATA(ui_sprite_hit) {
    GameData data(game_dir);
    UiAssets assets(data);
    const SpriteSet& mouse = assets.sprites("mouse");
    // Pfeil nach oben (Bild 1, 16x19, Anker -7,0): Spitze am Anker, Ecke links oben durchsichtig
    check(mouse.bounds(1, 100, 100).x == 93 && mouse.bounds(1, 100, 100).y == 100, "mouse.spr Bild 1: Lage am Anker");
    check(hit_sprite(mouse, 1, 100, 100, 100, 101) && !hit_sprite(mouse, 1, 100, 100, 93, 100),
          "pixelgenau: Spitze deckend, Ecke durchsichtig");
    check(mouse.placeholder(25) && mouse.placeholder(28) && !mouse.placeholder(0),
          "mouse.spr: Bilder 25 bis 28 sind 1x1");
}

// Alle Animationsprogramme aller SPR.
SILVER_TEST_DATA(ui_anim_programs) {
    GameData data(game_dir);
    size_t programs = 0, loops5 = 0, loops6 = 0, halts = 0, open_end = 0, minus7 = 0, other = 0, frame_count_ok = 0;
    for (const std::string& f : data.find("spr")) {
        std::vector<uint8_t> file = read_file(f);
        SpriteSheet s = parse_sprite_sheet(view(file));
        for (const SpriteAnim& a : s.anims) {
            ++programs;
            size_t images = 0;
            for (size_t i = 0; i < a.indices.size(); ++i) {
                int32_t v = a.indices[i];
                if (v == -1) {
                    int32_t n = i + 1 < a.indices.size() ? a.indices[i + 1] : -999;
                    if (n == 5)
                        ++loops5;
                    else if (n == 6)
                        ++loops6;
                    else
                        ++other;
                    ++i;
                } else if (v == -4) {
                    ++halts;
                } else if (v == -7) {
                    ++minus7;
                } else if (v < 0) {
                    ++other;
                } else {
                    ++images;
                }
            }
            bool has_end = false;
            for (int32_t v : a.indices) has_end = has_end || v == -1 || v == -4;
            if (!has_end) ++open_end;
            if (images == a.frame_count) ++frame_count_ok;
            // Jedes Programm läuft ohne Fehler 200 Bilder weit.
            SpriteAnimPlayer::sequence(a, s.frames.size(), 200);
        }
    }
    std::printf("     %zu Programme: -1 5 %zu, -1 6 %zu, -4 %zu, ohne Befehl %zu, -7 %zu, anderes %zu\n", programs,
                loops5, loops6, halts, open_end, minus7, other);
    check(programs == 116 && loops5 == 54 && loops6 == 8 && halts == 52 && open_end == 2 && minus7 == 8 && other == 0,
          "116 Programme: 54x -1 5, 8x -1 6, 52x -4, 2 ohne Befehl, 8x -7");
    check(frame_count_ok == programs, "Bildzahl = Zahl der Bildeinträge in allen Programmen");

    SpriteSheet mouse = parse_sprite_sheet(view(read_file(data.path("sprites/mouse.spr"))));
    std::vector<int> seq = SpriteAnimPlayer::sequence(mouse.anims[0], mouse.frames.size(), 9);
    check(seq == std::vector<int>({25, 26, 27, 28, 27, 26, 25, 26, 27}), "mouse.spr: 25 26 27 28 27 26 und von vorn");
    SpriteSheet glass = parse_sprite_sheet(view(read_file(data.path("sprites/glass.spr"))));
    seq = SpriteAnimPlayer::sequence(glass.anims[0], glass.frames.size(), 10);
    check(seq == std::vector<int>({0, 1, 2, 3, 4, 5, 6, 7, 0, 1}),
          "glass.spr: -7 übergangen, -1 6 springt hinter den Vorspann");
    SpriteSheet misc = parse_sprite_sheet(view(read_file(data.path("sprites/misc.spr"))));
    seq = SpriteAnimPlayer::sequence(misc.anims[0], misc.frames.size(), 10);
    check(seq == std::vector<int>({0, 1, 2, 3}), "misc.spr: -4 hält auf dem letzten Bild");
    SpriteAnimPlayer p(misc.anims[0], misc.frames.size());
    p.set_time(10.0);
    check(p.halted() && p.frame() == 3, "Halt bleibt auf Bild 3");
    SpriteSheet orbs = parse_sprite_sheet(view(read_file(data.path("sprites/orbs.spr"))));
    SpriteAnimPlayer o(orbs.anims[0], orbs.frames.size());
    o.set_time(4.0 * 5 / SpriteAnimPlayer::kTicksPerSecond);  // Verzögerung 4: nach 5 Bildlängen Bild 5
    check(o.frame() == 5, "Zeitbasis: Verzögerung in Takten");
    SpriteSheet spin = parse_sprite_sheet(view(read_file(data.path("sprites/spinall.spr"))));
    seq = SpriteAnimPlayer::sequence(spin.anims[0], spin.frames.size(), 32);
    check(seq[29] == 29 && seq[30] == -1, "spinall.spr: Bild 30 fehlt, der Spieler liefert -1");
}

SILVER_TEST_DATA(ui_text_colors) {
    GameData data(game_dir);
    std::map<std::string, size_t> colors;
    size_t unknown = 0;
    for (const EngFile& e : all_eng(data))
        for (const DialogReply& r : e.dialog.replies) {
            ++colors[r.color];
            if (!parse_text_color(r.color, nullptr)) ++unknown;
        }
    for (const auto& c : colors) std::printf("     %s %zu\n", c.first.c_str(), c.second);
    check(colors.size() == 8 && unknown == 0, "genau 8 Farbnamen, alle bekannt");
    check(colors["RED"] == 907 && colors["BLUE2"] == 790 && colors["BLUE1"] == 4, "RED 907, BLUE2 790, BLUE1 4");
    Palette base;
    for (int i = 0; i < 768; ++i) base.rgb[i] = uint8_t(i);
    Palette red = text_palette(base, TextColor::Red);
    check(red.color(15) == base.color(28) && red.color(2) == base.color(16) && red.color(1) == base.color(1),
          "Rot: Grau 2..15 wird Rampe 16..28, Index 1 bleibt");
}

SILVER_TEST_DATA(ui_dialog_structure) {
    GameData data(game_dir);
    size_t events = 0, built = 0, actions = 0, questions = 0, questions_ok = 0, plus = 0, dollar = 0, bad_actions = 0;
    for (const EngFile& e : all_eng(data)) {
        for (const DialogEvent& ev : e.dialog.events) {
            ++events;
            for (size_t t = 0; t < ev.topics.size(); ++t) {
                DialogScript s = build_dialog(e.dialog, ev.name, ev.trigger, t);
                ++built;
                for (const DialogStep& st : s.steps) {
                    if (st.kind == DialogStep::Action) {
                        ++actions;
                        if (st.name.compare(0, 5, "BREAK") != 0 && st.name.compare(0, 6, "INTERU") != 0) ++bad_actions;
                    }
                }
            }
        }
        for (const DialogReply& r : e.dialog.replies) {
            if (r.name.empty()) continue;
            if (r.name[0] == '?') {
                ++questions;
                std::string t = r.text;
                while (!t.empty() && (t.back() == ' ' || t.back() == '\r' || t.back() == '\f')) t.pop_back();
                if (!t.empty() && t.back() == '?') ++questions_ok;
            }
            if (r.name[0] == '+') ++plus;
            if (r.name[0] == '$') ++dollar;
        }
    }
    std::printf("     %zu Ereignisse, %zu Themenabläufe, %zu Aktionen\n", events, built, actions);
    check(bad_actions == 0, "Einträge ohne Antwort sind nur BREAKn, INTERUPT, INTERUPn");
    // 17 enden mit "?", die übrigen 16 sind Angebote ("Schaut euch meine Waren an!", "Für nur 30 Goldstücke.")
    check(questions == 33 && questions_ok == 17,
          "33 Antworten mit ?, davon 17 mit Fragezeichen am Ende, sonst Angebote");
    check(plus == 10 && dollar == 4, "10 Gefährtenwahlen (+), 4 Händler ($)");

    // gno/boilintr: Ereignis S_DVDJAN, Skript ruft "S_DvdJan"
    Dialog d = parse_dialog(view(read_file(data.path("levels/gno/boilintr/boilintr.eng"))));
    DialogScript s = build_dialog(d, "S_DvdJan", "NULL");
    check(s.topic == "DVDJAN" && s.steps.size() == 11 && s.steps[8].kind == DialogStep::Action &&
              s.steps[8].name == "BREAK1",
          "boilintr S_DvdJan: 11 Schritte, BREAK1 an 9. Stelle");
    check(s.steps[0].speaker == "DAVID" && s.steps[0].color == TextColor::Blue2 && s.steps[1].color == TextColor::Red,
          "boilintr: David BLUE2, Hauswart RED");

    UiAssets assets(data);
    DialogPanel box(assets);
    box.start(s);
    check(box.active() && box.page_count() == 2 && box.current_page().lines[0] == "Hallo...?",
          "erste Antwort: zwei Seiten");
    size_t clicks = 0, action_seen = 0;
    UiInput click;
    click.left_pressed = true;
    while (box.active() && clicks < 100) {
        DialogAction a = box.update(click);
        if (a.kind == DialogAction::Action && a.name == "BREAK1") ++action_seen;
        ++clicks;
    }
    check(!box.active() && action_seen == 1,
          "Durchklicken bis zum Ende meldet BREAK1 (" + std::to_string(clicks) + " Takte)");

    Dialog camp = parse_dialog(view(read_file(data.path("levels/haven/h_camptp/h_camptp.eng"))));
    DialogScript q = build_dialog(camp, "DVDBUZ", "ACT_9");
    box.start(q);
    while (box.active() && !box.asking()) box.advance();
    check(box.asking() && box.script().steps[box.step()].name == "?BUZZZ", "Händlerfrage ?BUZZZ wartet auf Ja/Nein");
    UiInput yes = mouse_at(box.yes_rect().x + 5, box.yes_rect().y + 5);
    yes.left_pressed = true;
    DialogAction a = box.update(yes);
    check(a.kind == DialogAction::Answer && a.yes && a.name == "?BUZZZ", "Klick auf den Haken: Antwort ja");
}

SILVER_TEST_DATA(ui_map_locations) {
    GameData data(game_dir);
    UiAssets assets(data);
    ScriptFile map = parse_script(view(read_file(data.path("levels/map.sct"))));
    std::vector<MapLocation> locs = parse_map_locations(map);
    bool inside = true, named = true, entry = true, rooms = true;
    for (const MapLocation& l : locs) {
        inside = inside && l.x >= 0 && l.y >= 0 && l.x < 960 && l.y < 720;
        named = named && assets.strings().has(l.name_key);
        entry = entry && l.entry >= 0 && l.entry <= 3;
        rooms = rooms && file_exists(data.path("levels/" + l.area + "/" + l.room + "/" + l.room + ".sct"));
    }
    check(locs.size() == 29, "29 Kartenorte");
    check(locs[0].area == "haven" && locs[0].room == "h_campbt" && locs[0].name_key == "REB_CAMP" && locs[0].x == 526 &&
              locs[0].y == 326 && locs[0].entry == 3,
          "erster Ort: haven/h_campbt REB_CAMP bei 526,326, Wort 2 = 3");
    check(inside, "alle Orte im Kartenbild 960x720");
    check(named, "alle Namen stehen in global.eng");
    check(entry, "Wort 2 ist 0 bis 3");
    check(rooms, "alle Räume haben ein Skript");
    bool zeros = true;
    for (uint32_t w = 0; w < 29 * 9; w += 9)
        zeros = zeros && map.data_word(w + 4) == 0 && map.data_word(w + 7) == 0 && map.data_word(w + 8) == 0;
    check(zeros, "Wörter 4, 7 und 8 sind immer 0");
    WorldMap wm(assets);
    wm.set_scroll(0, 0);
    Rect r = wm.label_rect(0);
    check(wm.location_at(r.x + 2, r.y + 2) == 0, "Beschriftung trifft ihren Ort");
}

SILVER_TEST_DATA(ui_menu) {
    GameData data(game_dir);
    UiAssets assets(data);
    const UiStrings& t = assets.strings();
    check(t.get("START") == "Neues Spiel" && t.get("LOAD") == "Laden" && t.get("OPTIONS") == "Optionen" &&
              t.get("QUIT") == "Spiel beenden" &&
              t.get("BACK") ==
                  "Zur\xfc"
                  "ck",
          "global.eng: Menütexte");
    std::printf("     %zu Texte in global.eng\n", t.size());
    MainMenu menu(assets);
    check(
        menu.buttons().size() == 5 && menu.buttons()[0].label() == "Neues Spiel" && menu.buttons()[2].label() == "Koop",
        "Hauptmenü: 5 Einträge");
    const Rect r = menu.buttons()[0].rect();
    UiInput in = mouse_at(r.x + r.w / 2, r.y + r.h / 2);
    in.left_down = in.left_pressed = true;
    menu.update(in);
    in.left_down = in.left_pressed = false;
    in.left_released = true;
    check(menu.update(in).kind == MenuAction::NewGame, "Klick auf Neues Spiel liefert NewGame");
    const Rect q = menu.buttons()[4].rect();
    in = mouse_at(q.x + q.w / 2, q.y + q.h / 2);
    in.left_down = in.left_pressed = true;
    menu.update(in);
    in.left_down = in.left_pressed = false;
    in.left_released = true;
    menu.update(in);
    check(menu.page() == MainMenu::Page::ConfirmQuit, "Spiel beenden fragt nach");
    UiInput esc;
    esc.key_pressed[kKeyEscape] = true;
    menu.update(esc);
    check(menu.page() == MainMenu::Page::Main, "Esc geht zurück");
}

// Karte #3299: Zeile "Steuerung" auf der Einstellungsseite (klassisch/modern), Klick schaltet um und meldet
// SettingsChanged.
SILVER_TEST_DATA(ui_menu_controls) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    MainMenu menu(assets);
    menu.open(MainMenu::Page::Prefs);
    const Button* row = nullptr;
    for (const Button& b : menu.buttons())
        if (b.label() == "Klassisch") row = &b;
    check(row != nullptr && !menu.settings().modern_controls, "Einstellungen: Zeile Steuerung zeigt Klassisch");
    if (!row) return;
    const Rect r = row->rect();
    UiInput in = mouse_at(r.x + r.w / 2, r.y + r.h / 2);
    in.left_down = in.left_pressed = true;
    menu.update(in);
    in.left_down = in.left_pressed = false;
    in.left_released = true;
    const MenuAction a = menu.update(in);
    bool modern_row = false;
    for (const Button& b : menu.buttons()) modern_row = modern_row || b.label() == "Modern";
    check(a.kind == MenuAction::SettingsChanged && menu.settings().modern_controls && modern_row,
          "Klick schaltet auf Modern und meldet die Änderung");
    Surface s(640, 480);
    menu.draw(s);  // Seite mit sechs Zeilen und Zurück-Knopf zeichnet ohne Ausnahme
}

// Karte #3386: Seite "Tastatur konfigurieren": Zeile anklicken, Taste drücken, Esc bricht ab, Standard stellt zurück.
SILVER_TEST_DATA(ui_menu_keys) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    MainMenu menu(assets);
    KeyRows rows;
    rows.labels = {"Eins", "Zwei"};
    rows.defaults = {'1', '2'};
    rows.name = [](int vk) { return std::string(1, char(vk)); };
    rows.bindable = [](int vk) { return vk != kKeyEscape; };
    menu.set_key_rows(rows);
    MenuSettings st = menu.settings();
    st.keys = {'1', '2'};
    menu.set_settings(st);
    menu.open(MainMenu::Page::Options);
    check(menu.buttons()[2].enabled(), "Tastatur konfigurieren ist mit Zeilen freigeschaltet");
    menu.open(MainMenu::Page::Keys);
    auto click = [&](size_t i) {
        const Rect r = menu.buttons()[i].rect();
        UiInput in = mouse_at(r.x + r.w / 2, r.y + r.h / 2);
        in.left_down = in.left_pressed = true;
        menu.update(in);
        in.left_down = in.left_pressed = false;
        in.left_released = true;
        return menu.update(in);
    };
    click(0);
    check(menu.buttons()[0].label() == "Eins:  ...", "Klick auf die Zeile wartet auf eine Taste");
    UiInput esc;
    esc.key_pressed[kKeyEscape] = true;
    menu.update(esc);
    check(menu.page() == MainMenu::Page::Keys && menu.settings().keys[0] == '1', "Esc bricht das Warten ab");
    click(1);
    UiInput k;
    k.key_pressed['1'] = true;  // die Taste der ersten Zeile: Tausch
    const MenuAction a = menu.update(k);
    check(a.kind == MenuAction::SettingsChanged && menu.settings().keys[1] == '1' && menu.settings().keys[0] == '2',
          "Taste gewählt: gespeichert, die andere Zeile bekommt die alte");
    click(2);  // Standard
    check(menu.settings().keys[0] == '1' && menu.settings().keys[1] == '2', "Standard stellt die Vorgaben wieder her");
    Surface s(640, 480);
    menu.draw(s);
}

SILVER_TEST_DATA(ui_hud_bars) {
    check(health_bar_frame(1.0) == 23 && health_bar_frame(0.5) == 25 && health_bar_frame(0.1) == 27,
          "Leben grün bis dunkelrot");
    check(magic_bar_frame(1.0) == 18 && magic_bar_frame(0.0) == 22, "Magie weiß bis dunkelblau");
    GameData data(game_dir);
    UiAssets assets(data);
    const SpriteSet& panel = assets.sprites("c_panel");
    check(
        panel.size() == 30 && panel.frame(17).width == 22 && panel.frame(18).width == 20 && panel.frame(28).width == 20,
        "c_panel: Hintergrund 22 breit, Füllungen 20 breit");
    Hud hud(assets);
    PartyView p;
    p.heroes.resize(2);
    Rect r = hud.portrait_rect(1);
    UiInput in = mouse_at(r.x + 3, r.y + 3);
    in.left_pressed = true;
    HudAction a = hud.update(in, p);
    check(a.kind == HudAction::SelectHero && a.hero == 1, "Klick aufs Porträt wählt den Helden");
}

// Karte #3560: deutsche Sprechernamen aus global.eng, in Versalien; ß bleibt (Bild des Originals: GROßVATER).
SILVER_TEST_DATA(ui_dialog_speaker_names) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const DialogPanel names(assets);
    check(names.display_name("GRANDAD") == "GRO\xdfVATER" && names.display_name("chronicl") == "SCHREIBER" &&
              names.display_name("REBEL") == "REBELL" && names.display_name("VIVIENNE") == "VIVIENNE",
          "Sprechernamen aus global.eng, sonst der Name der ENG");
    check(assets.font("smalfont").has_glyph(0xdf), "smalfont hat ein \xdf");
}

// Die Suche und die Abdeckung: jeder Sprecher der Dialogdaten hat ein Porträt aus der Tabelle des Originals.
SILVER_TEST_DATA(ui_dialog_speaker_portraits) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    check(speaker_portrait("VILLAGER2") == 20 && speaker_portrait("david") == 1 && speaker_portrait("FRAME") == -1 &&
              speaker_portrait("NIEMAND") == -1 && speaker_portrait("") == -1,
          "Suche: Ziffer am Ende fällt weg, erster Treffer, der Rahmen ist kein Porträt");
    std::set<std::string> speakers;
    for (const EngFile& e : all_eng(data))
        for (const DialogReply& r : e.dialog.replies) speakers.insert(r.character);
    const std::set<std::string> gaps = {"SILV_ORB"};  // steht nicht in der Tabelle des Originals
    const SpriteSet& ports = assets.sprites("bigports");
    std::string missing;
    int with_portrait = 0;
    for (const std::string& speaker : speakers) {
        const int frame = speaker_portrait(speaker);
        if (frame > 0 && ports.valid(frame))
            ++with_portrait;
        else if (!gaps.count(speaker))
            missing += " " + speaker;
    }
    check(missing.empty(), std::to_string(speakers.size()) + " Sprecher, " + std::to_string(with_portrait) +
                               " mit Porträt, ohne:" + missing);
}

// Das Porträtfeld ändert sich gegenüber einem Sprecher ohne Bild, und der Name steht auch ohne Bild da.
SILVER_TEST_DATA(ui_dialog_portraits) {
    const GameData data(game_dir);
    UiAssets assets(data);
    auto draw_line = [&](const std::string& speaker) {
        DialogPanel p(assets);
        DialogScript sc;
        DialogStep st;
        st.speaker = speaker;
        st.text = "Test";
        sc.steps.push_back(st);
        p.start(sc);
        Surface s(640, 480);
        s.clear(0);
        p.draw(s);
        return s;
    };
    const Surface none = draw_line("NIEMAND");
    const Surface nobody = draw_line("");
    int name_only = 0;
    for (int y = 0; y < 100; ++y)
        for (int x = 570; x < 640; ++x) name_only += none.pixels()[y * 640 + x] != nobody.pixels()[y * 640 + x];
    check(name_only > 0, "Sprecher ohne Porträt: der Name steht trotzdem da");
    for (const char* who : {"DAVID", "GRANDAD", "JENNIFER"}) {
        size_t lines = 0;
        for (const EngFile& e : all_eng(data))
            for (const DialogReply& r : e.dialog.replies) lines += r.character == who;
        const Surface s = draw_line(who);
        int changed = 0;
        // oben rechts (Original, Karte #3560): Bild 52x80 mit Name darunter
        for (int y = 0; y < 100; ++y)
            for (int x = 570; x < 640; ++x) changed += s.pixels()[y * 640 + x] != none.pixels()[y * 640 + x];
        check(lines > 0 && changed > 1000, std::string(who) + ": " + std::to_string(lines) +
                                               " Zeilen in den Dialogdaten, Porträt oben rechts zeichnet " +
                                               std::to_string(changed) + " Pixel");
    }
}

namespace {
// Smallest rectangle around everything drawn between the rows top and bottom.
Rect drawn_bounds(const Surface& s, int top, int bottom) {
    int x0 = 640, y0 = 480, x1 = 0, y1 = 0;
    for (int y = top; y < bottom; ++y)
        for (int x = 0; x < 640; ++x) {
            if (!s.pixels()[y * 640 + x]) continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x + 1);
            y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
        }
    return {x0, y0, x1 - x0, y1 - y0};
}
}  // namespace

// Popup of a spoken line as in the original (silver.exe 0x504a00, 0x504cf0, 0x505360).
SILVER_TEST_DATA(ui_dialog_popup_place) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const auto popup = [&](const std::string& speaker, int y) {
        DialogPanel p(assets);
        DialogScript sc;
        DialogStep st;
        st.speaker = speaker;
        st.text = "Test";
        sc.steps.push_back(st);
        p.start(sc);
        Surface s(640, 480);
        s.clear(0);
        p.draw(s, DialogPanel::Subtitles::Hide, y);
        return s;
    };
    const auto is = [](const Rect& r, int x, int y, int w, int h) {
        return r.x == x && r.y == y && r.w == w && r.h == h;
    };
    const auto text = [](const Rect& r) {
        return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
    };
    // The outermost pixels of the pictures are black, so 44x60 shows as 42x58, as in the picture of the original.
    const Surface top = popup("GRANDAD", DialogPanel::kPopupY);
    const Rect face = drawn_bounds(top, 0, 71), name = drawn_bounds(top, 71, 480);
    check(is(face, 588, 12, 42, 58), "GRANDAD: portrait without a frame at " + text(face));
    check(is(name, 581, 73, 54, 7), "GRANDAD: name on one line at " + text(name));
    const Surface low = popup("GRANDAD", DialogPanel::kPopupOutroY);
    const Rect low_face = drawn_bounds(low, 0, 199);
    check(is(low_face, 588, 140, 42, 58), "end sequence: portrait at " + text(low_face));
    const Rect card = drawn_bounds(popup("NIEMAND", DialogPanel::kPopupY), 0, 480);
    check(card.w > 0 && card.bottom() <= 64, "no portrait: card with the name right below it, " + text(card));

    const auto word_lines = [&](const char* words) {
        Surface s(640, 480);
        s.clear(0);
        SmallText(s, assets).draw_centered_words(DialogPanel::kPopupX, 76, words);
        std::vector<Rect> lines(4);
        for (int i = 0; i < 4; ++i) lines[size_t(i)] = drawn_bounds(s, 73 + 7 * i, 80 + 7 * i);
        return lines;
    };
    const std::vector<Rect> lines = word_lines("ab ab-ab");
    check(lines[0].w > 0 && lines[1].x == lines[0].x - 3 && lines[1].w > lines[0].w && lines[2].x == lines[0].x &&
              lines[2].w == lines[0].w && lines[3].w <= 0,
          "one word per line, centred, the hyphen stays with its word");
    // 12 letters are 36 pixels to each side: the centre moves from 608 to 601 and stays there.
    const std::vector<Rect> moved = word_lines("abababababab ab");
    check(moved[0].right() <= 640 && moved[1].x == lines[0].x - 7, "a long word moves the centre away from the edge");
}

// Box with the text beside the figure that speaks (silver.exe 0x4a2110, 0x4a2350, 0x4a2430).
SILVER_TEST_DATA(ui_dialog_box_at_speaker) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const auto start = [&](const std::optional<SpeakerAnchor>& speaker, const std::string& name) {
        DialogPanel p(assets);
        DialogScript sc;
        DialogStep st;
        st.speaker = "GRANDAD";
        st.text = "Test";
        st.color = TextColor::Red;
        st.prompt = name[0] == '?' ? '?' : char(0);
        sc.steps.push_back(st);
        p.start(sc, speaker);
        return p;
    };
    const auto text = [](const Rect& r) {
        return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
    };
    const auto drawn = [](const DialogPanel& p) {
        Surface s(640, 480);
        s.clear(0);
        p.draw(s);
        return s;
    };

    const Rect middle = start(SpeakerAnchor{320, 250, 400}, "LINE").box();
    check(middle.w == 515 && middle.x == 320 - 515 / 2 && middle.bottom() == 250 - 12,
          "in the middle: centred above the head, " + text(middle));
    const DialogPanel at_left = start(SpeakerAnchor{40, 250, 400}, "LINE");
    const DialogPanel at_right = start(SpeakerAnchor{600, 250, 400}, "LINE");
    check(at_left.box().x == 8 && at_right.box().right() == 632, "left and right: 8 pixels off the edge");
    const Rect below = start(SpeakerAnchor{320, 90, 250}, "LINE").box();
    check(below.y == 250 + 12, "no room above: below the feet, " + text(below));
    const Rect high = start(SpeakerAnchor{320, 90, 460}, "LINE").box();
    const Rect low = start(SpeakerAnchor{320, 70, 380}, "LINE").box();
    check(high.y == 68 && low.bottom() == 472,
          "no room at all: at the end with more room, " + text(high) + " and " + text(low));
    const Rect outro = start(SpeakerAnchor{320, 330, 400, true}, "LINE").box();
    check(outro.y >= 196 && outro.bottom() <= 344, "end sequence: between the black bars, " + text(outro));

    DialogPanel moved = start(SpeakerAnchor{40, 250, 400}, "LINE");
    moved.move_box({320, 250, 400});
    check(moved.box().x == middle.x && moved.box().y == middle.y, "the camera rolls: the box goes along");

    // Everything lies inside the box, the portrait on the left, or on the right at the right edge.
    const Surface left = drawn(at_left), right = drawn(at_right);
    const Rect seen = drawn_bounds(left, 0, 480);
    const Rect& box = at_left.box();
    check(seen.x == box.x && seen.y == box.y && seen.w == box.w && seen.h == box.h,
          "no portrait at the top right, all inside the box, " + text(seen));
    const uint32_t fill = assets.palette().color(21);
    const auto covered = [&](const Surface& s, int x, int y) {
        int n = 0;
        for (int row = y; row < y + 60; ++row)
            for (int col = x; col < x + 44; ++col) n += s.pixels()[row * 640 + col] != fill;
        return n;
    };
    const int y = box.y + 14, from_left = 10, from_right = 34 + 22;
    check(covered(left, box.x + from_left, y) > 2000 && covered(left, box.right() - from_right, y) == 0,
          "portrait on the left, red fill");
    check(covered(right, at_right.box().x + from_left, y) < 1500 &&
              covered(right, at_right.box().right() - from_right, y) > 2000,
          "right edge: portrait on the right");

    // Question: both answers inside the box, away from the portrait, and a click on the tick says yes.
    for (const int x : {40, 600}) {
        DialogPanel p = start(SpeakerAnchor{x, 250, 400}, "?LINE");
        p.advance();
        const Rect yes = p.yes_rect(), no = p.no_rect();
        const int limit = x == 600 ? p.box().right() - 60 : p.box().right();
        check(p.asking() && no.x > p.box().x && no.right() <= yes.x && yes.right() <= limit &&
                  yes.bottom() <= p.box().bottom(),
              "answers inside the box: " + text(no) + ", " + text(yes));
        UiInput in;
        in.left_pressed = true, in.mouse_x = yes.x + 5, in.mouse_y = yes.y + 5;
        const DialogAction a = p.update(in);
        check(a.kind == DialogAction::Answer && a.yes, "click on the tick: yes");
    }

    const DialogPanel nobody = start(std::nullopt, "LINE");
    const Rect& old = nobody.box();
    check(old.x == 20 && old.y == 340 && old.w == 600 && old.h == 128, "no figure in the room: field at the bottom");
    const Surface popup = drawn(nobody);
    check(drawn_bounds(popup, 0, 100).x >= 570, "no figure in the room: portrait at the top right");
}

// Untertitel aus: Porträt bleibt, das Textfeld unten fehlt.
SILVER_TEST_DATA(ui_dialog_portrait_without_subtitles) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    DialogPanel p(assets);
    DialogScript sc;
    DialogStep st;
    st.speaker = "DAVID";
    st.text = "Test";
    sc.steps.push_back(st);
    p.start(sc);
    Surface with(640, 480), without(640, 480);
    with.clear(0);
    without.clear(0);
    p.draw(with, DialogPanel::Subtitles::Show);
    p.draw(without, DialogPanel::Subtitles::Hide);
    int box_with = 0, box_without = 0, top_same = 0;
    for (int y = DialogPanel::kBox.y; y < DialogPanel::kBox.bottom(); ++y)
        for (int x = DialogPanel::kBox.x; x < DialogPanel::kBox.right(); ++x) {
            box_with += with.pixels()[y * 640 + x] != 0;
            box_without += without.pixels()[y * 640 + x] != 0;
        }
    for (int y = 0; y < 100; ++y)
        for (int x = 570; x < 640; ++x) top_same += with.pixels()[y * 640 + x] == without.pixels()[y * 640 + x];
    check(box_with > 1000 && box_without == 0 && top_same == 100 * 70,
          "ohne Untertitel: Porträt bleibt, Textfeld fehlt (" + std::to_string(box_with) + "/" +
              std::to_string(box_without) + ")");
}

// Karte #3559: Hinweise (Ereignis SYSTEM) im dunkelblauen Kasten oben, ohne Porträt und ohne Feld unten.
SILVER_TEST_DATA(ui_dialog_hint) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    DialogPanel p(assets);
    DialogScript sc;
    sc.event = "SYSTEM";
    DialogStep st;
    st.speaker = "GRANDAD";
    st.text =
        "Halten Sie gleichzeitig die STRG- und die LINKE Maustaste gedr\xfc"
        "ckt, und bewegen Sie den Cursor in "
        "einer schnellen Vertikalbewegung nach OBEN.";
    sc.steps.push_back(st);
    p.start(sc);
    check(
        p.is_hint() && p.page_count() == 1 && p.current_page().lines.size() >= 2 && p.current_page().lines.size() <= 4,
        "Hinweis: eine Seite mit zwei bis vier Zeilen (" + std::to_string(p.current_page().lines.size()) + ")");
    // Ein langer Hinweis (Übung "attack", fünf Zeilen) bleibt eine Seite und wird ganz gezeigt, ohne Blättern.
    DialogScript lang = sc;
    lang.steps[0].text = std::string(
        "Halten Sie die STRG-Taste gedrueckt, bewegen Sie den Cursor in die gewuenschte Angriffsrichtung, und klicken "
        "Sie die LINKE Maustaste. Die Spielfigur dreht sich daraufhin in die jeweilige Richtung und fuehrt den "
        "Angriff aus.");
    DialogPanel q(assets);
    q.start(lang);
    check(q.page_count() == 1 && q.current_page().lines.size() >= 5,
          "langer Hinweis: eine Seite mit allen Zeilen (" + std::to_string(q.current_page().lines.size()) + ")");
    Surface s(640, 480);
    s.clear(0);
    p.draw(s);
    const auto at = [&](int x, int y) { return s.pixels()[y * 640 + x]; };
    check(at(DialogPanel::kHint.x + 8, DialogPanel::kHint.y + 8) != 0, "Hinweis: Kasten oben links gef\xfcllt");
    check(at(DialogPanel::kHint.x, DialogPanel::kHint.y) == 0, "Hinweis: Ecke abgerundet");
    const auto edge = at(DialogPanel::kHint.x + 100, DialogPanel::kHint.y);
    check(edge != 0 && edge != at(DialogPanel::kHint.x + 8, DialogPanel::kHint.y + 8), "Hinweis: Rand hebt sich ab");
    check(q.current_page().lines.size() * DialogPanel::kHintLine + 16 <= size_t(DialogPanel::kHint.h),
          "Hinweis: fünf Zeilen passen in den Kasten der Exe");
    int bottom = 0, right_of_box = 0;
    for (int y = DialogPanel::kBox.y; y < 480; ++y)
        for (int x = 0; x < 640; ++x) bottom += at(x, y) != 0;
    for (int y = 0; y < 120; ++y)
        for (int x = DialogPanel::kHint.right(); x < 640; ++x) right_of_box += at(x, y) != 0;
    check(bottom == 0 && right_of_box == 0, "Hinweis: weder Feld unten noch Porträt oben rechts");
}

// Karte 3296: eine Zuordnung Figur -> Porträt (c_ports.spr) für Leiste und Dialog; Sekune hatte in der Leiste Viviennes
// Bild.
SILVER_TEST(ui_hero_portrait) {
    const char* const names[] = {"cagen", "chiaro", "david", "vivienne", "jug", "sekune"};
    std::set<int> seen;
    for (int i = 0; i < 6; ++i) {
        check(silver::ui::hero_portrait(names[i]) == i, std::string("Porträt ") + names[i]);
        seen.insert(silver::ui::hero_portrait(names[i]));
    }
    check(seen.size() == 6, "sechs Helden, sechs verschiedene Porträts");
    check(silver::ui::hero_portrait("sekune") == 5 && silver::ui::hero_portrait("vivienne") == 3,
          "Sekune 5, Vivienne 3");
    check(silver::ui::hero_portrait("tyronis") == -1, "Nicht-Held: kein Porträt");
}

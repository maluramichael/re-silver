// Dialoge im Spiel (engine/game/dialog_runner, docs/module-dialoge.md) ohne Fenster: Kürzel aus charstat.sct, alle
// Dialogaufrufe der Raumskripte gegen die ENG, ein echter Dialog per Skript (gno/boilintr, Hauswart mit BREAK1 und
// resume_conversation), ein Klickdialog (verdante/burntedg, Bürgermeister), eine Ja/Nein-Frage (rain/rayalley).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "game/dialog_codes.h"
#include "game/dialog_runner.h"
#include "game/dialog_speaker.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/savegame.h"
#include "game/scene_pointer.h"
#include "game/story.h"
#include "old_state.h"
#include "script/game_vars.h"
#include "ui/dialog_box.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

struct RecordAudio : AudioSink {
    std::vector<std::string> speech;
    std::vector<int32_t> stopped;
    void play_speech(int32_t, const std::string& path) override { speech.push_back(path); }
    void stop_sound(int32_t h) override { stopped.push_back(h); }
};

struct RecordDialog : DialogSink {
    std::vector<std::string> log;
    void dialog_started(const std::string& e, const std::string& t, const std::string&) override {
        log.push_back("start " + e + ":" + t);
    }
    void dialog_line(const std::string& r, const std::string&, const std::string&) override { log.push_back(r); }
    void dialog_break(int32_t n) override { log.push_back("BREAK" + std::to_string(n)); }
    void dialog_ended(const std::string& e) override { log.push_back("ende " + e); }
};

const Actor* find_id(const GameSession& s, const std::string& id) {
    for (const auto& kv : s.actors())
        if (upper(kv.second.id) == upper(id)) return &kv.second;
    return nullptr;
}

uint32_t global(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b)
        if (global_var_name(b) && std::string(global_var_name(b)) == name) return b;
    return 0;
}

// Aufrufe von Spielfunktionen mit ihren Zeichenkettenargumenten (leer, wenn ein Argument keine feste Zeichenkette ist).
struct CallSite {
    std::string room;
    uint32_t function = 0;
    std::vector<std::string> args;
    std::vector<bool> literal;
};

void visit_expr(const ScriptExpr& e, const ScriptFile& f, const std::string& room, std::vector<CallSite>& out);

void visit_operand(const ScriptOperand& o, const ScriptFile& f, const std::string& room, std::vector<CallSite>& out) {
    if (o.kind == ScriptOperandKind::Call) {
        CallSite c;
        c.room = room;
        c.function = o.value;
        for (const ScriptExpr& a : o.args) {
            bool lit = a.items.size() == 1 && a.items[0].kind == ScriptItemKind::Operand &&
                       a.items[0].operand.kind == ScriptOperandKind::AddrOf;
            std::string s;
            if (lit) {
                try {
                    s = f.data_string(a.items[0].operand.value);
                } catch (...) {
                    lit = false;
                }
            }
            c.args.push_back(s);
            c.literal.push_back(lit);
        }
        out.push_back(c);
    }
    for (const ScriptExpr& a : o.args) visit_expr(a, f, room, out);
}

void visit_expr(const ScriptExpr& e, const ScriptFile& f, const std::string& room, std::vector<CallSite>& out) {
    for (const ScriptExprItem& it : e.items) {
        if (it.kind == ScriptItemKind::Operand) visit_operand(it.operand, f, room, out);
        for (const ScriptExpr& r : it.rhs) visit_expr(r, f, room, out);
    }
}

void visit_stmt(const ScriptStmt& s, const ScriptFile& f, const std::string& room, std::vector<CallSite>& out) {
    if (s.kind == ScriptStmtKind::Call || s.kind == ScriptStmtKind::Assign) visit_operand(s.target, f, room, out);
    visit_expr(s.expr, f, room, out);
    for (const ScriptStmt& b : s.body) visit_stmt(b, f, room, out);
}

std::vector<CallSite> dialog_calls(const GameData& data, const std::vector<std::string>& rooms,
                                   std::map<std::string, Dialog>& engs) {
    std::vector<CallSite> out;
    for (const std::string& room : rooms) {
        const std::string leaf = room.substr(room.find_last_of('/') + 1);
        std::string rel = "levels/";
        rel += room;
        rel += "/";
        rel += leaf;
        const std::string eng = data.path(rel + ".eng");
        if (file_exists(eng)) {
            std::vector<uint8_t> b = read_file(eng);
            engs[room] = parse_dialog({b.data(), b.size()});
        }
        const std::string sct = data.path(rel + ".sct");
        if (!file_exists(sct)) continue;
        std::vector<uint8_t> b = read_file(sct);
        ScriptFile f = parse_script({b.data(), b.size()});
        std::vector<CallSite> calls;
        for (const Script& s : f.scripts)
            for (const ScriptStmt& st : s.body) visit_stmt(st, f, room, calls);
        for (const CallSite& c : calls)
            if (c.function == 75 || c.function == 110 || c.function == 269 || c.function == 264 || c.function == 268)
                out.push_back(c);
    }
    return out;
}

// Takte laufen lassen, bis die Bedingung gilt (höchstens max); gibt die Zahl der Takte zurück, -1 wenn nie.
template <class F>
int run_until(GameSession& s, int max, F cond) {
    for (int i = 0; i < max; ++i) {
        if (cond()) return i;
        s.tick();
    }
    return cond() ? max : -1;
}

}  // namespace

// Kürzel der Figuren aus chars/charstat.sct (tricode_names_pp).
SILVER_TEST_DATA(dialog_codes) {
    const GameData data(game_dir);
    const DialogCodes c = load_dialog_codes(data);
    std::printf("     %zu Kürzel in charstat.sct\n", c.entries.size());
    check(c.entries.size() >= 120, fmt("charstat.sct: %.0f Kürzel (Paare Kürzel, Name)", double(c.entries.size())));
    const char* pairs[][2] = {{"DAVID", "DVD"},  {"MAYOR", "MAY"},    {"JANITOR", "JAN"}, {"CHRONICL", "CHR"},
                              {"SEKUNE", "SEK"}, {"VIVIENNE", "VIV"}, {"JUG", "JUG"},     {"CAGEN", "CAG"},
                              {"CHIARO", "CHI"}, {"GRANDAD", "GRA"},  {"OLDVILL", "VOM"}, {"BOATMAN", "BOM"}};
    for (auto& p : pairs)
        check(c.code_for(p[0]) == p[1], std::string(p[0]) + " -> " + p[1] + " (ist " + c.code_for(p[0]) + ")");
    check(dialog_name_for("NMAYOR", "") == "MAYOR" && dialog_name_for("nrebel1", "") == "REBEL" &&
              dialog_name_for("HDAVID", "david") == "DAVID",
          "Dialogname aus der create_char-Kennung");
    check(c.name_for("MAY") == "MAYOR", "MAY -> MAYOR (Rest hinter dem Namen abgeschnitten)");
}

// Alle Dialogaufrufe der Raumskripte (75, 110, 269 mit festen Zeichenketten) gegen die ENG ihres Raums (sonst
// global.eng); alle gefundenen lassen sich mit dem DialogRunner starten. Dazu die Klickdialoge (Ereignisname aus
// zwei Kürzeln) und die Auslöser aus 264/268.
SILVER_TEST_DATA(dialog_script_events) {
    const GameData data(game_dir);
    std::map<std::string, Dialog> engs;
    const std::vector<std::string> rooms = list_rooms(data);
    const std::vector<CallSite> calls = dialog_calls(data, rooms, engs);
    std::vector<uint8_t> gb = read_file(data.path("levels/global/global/global.eng"));
    const Dialog global = parse_dialog({gb.data(), gb.size()});

    std::map<uint32_t, int> per_fn;
    for (const CallSite& c : calls) ++per_fn[c.function];
    std::printf("     Aufrufe: 75 %d, 110 %d, 269 %d, 264 %d, 268 %d\n", per_fn[75], per_fn[110], per_fn[269],
                per_fn[264], per_fn[268]);

    std::set<std::pair<std::string, std::string>> found, missing, nonliteral;  // (raum, EREIGNIS:AUSLÖSER)
    for (const CallSite& c : calls) {
        if (c.function != 75 && c.function != 110 && c.function != 269) continue;
        if (c.args.size() < 2 || !c.literal[0] || !c.literal[1]) {
            nonliteral.insert({c.room, c.args.empty() ? "?" : c.args[0]});
            continue;
        }
        const std::string key = upper(c.args[0]) + ":" + upper(c.args[1]);
        const auto it = engs.find(c.room);
        const bool ok = (it != engs.end() && DialogRunner::find_event(it->second, c.args[0], c.args[1])) ||
                        DialogRunner::find_event(global, c.args[0], c.args[1]);
        (ok ? found : missing).insert({c.room, key});
    }
    std::printf("     verschiedene Ereignisse aus Skripten: %zu gefunden, %zu fehlen, %zu mit Variable als Auslöser\n",
                found.size(), missing.size(), nonliteral.size());
    for (const auto& m : missing) std::printf("       fehlt: %s %s\n", m.first.c_str(), m.second.c_str());
    check(found.size() >= 580,
          fmt("%.0f Ereignisse aus start_dialog/load_*_dialog stehen in der ENG", double(found.size())));
    check(missing.size() == 22,
          fmt("%.0f fehlen in den ENG: Chronist (xxxCHR) in gnosnake, screen1, h_campbt, barrlink, "
              "S_DVDCAG/CHI/JUG in gorge",
              double(missing.size())));

    // Jedes gefundene Ereignis mit dem DialogRunner starten (ENG des Raums ohne den Raum selbst zu laden).
    GameSession s(data);
    s.start_in("gno/boilintr");
    DialogRunner& d = s.dialog();
    size_t started = 0, with_lines = 0;
    std::string last_room;
    std::vector<std::string> failed;
    for (const auto& f : found) {
        if (f.first != last_room) d.enter_room(f.first), last_room = f.first;
        const size_t colon = f.second.find(':');
        const std::string ev = f.second.substr(0, colon), tr = f.second.substr(colon + 1);
        if (d.start(ev, tr)) {
            ++started;
            if (!d.script().steps.empty()) ++with_lines;
        } else {
            failed.push_back(f.first + " " + f.second);
        }
    }
    for (const std::string& f : failed) std::printf("       nicht startbar: %s\n", f.c_str());
    check(failed.empty() && started == found.size(),
          fmt("alle %.0f gefundenen Ereignisse lassen sich starten (%.0f mit Schritten)", double(found.size()),
              double(with_lines)));

    // Klickdialoge: Ereignisse, die kein Skript nennt, aus zwei Kürzeln.
    const DialogCodes& codes = d.codes();
    std::set<std::pair<std::string, std::string>> named;
    for (const auto& f : found) named.insert({f.first, f.second});
    int click = 0, other = 0, hero_first = 0;
    for (const auto& kv : engs)
        for (const DialogEvent& e : kv.second.events) {
            const std::string n = upper(e.name);
            if (named.count({kv.first, n + ":" + upper(e.trigger)})) continue;
            if (n.size() == 6 && codes.has_code(n.substr(0, 3)) && codes.has_code(n.substr(3))) {
                ++click;
                if (is_hero_code(n.substr(0, 3))) ++hero_first;
            } else {
                ++other;
            }
        }
    std::printf("     Ereignisse ohne Skriptaufruf: %d aus zwei Kürzeln (davon %d mit Held vorn), %d andere\n", click,
                hero_first, other);
    check(click >= 650 && hero_first == click, fmt("%.0f Klickdialoge: Kürzel Held + Kürzel Figur", double(click)));

    // Auslöser aus 264/268 (feste Zeichenketten): entweder Auslöser eines Ereignisses der Raum-ENG oder in keiner
    // ENG zu finden (dann spricht niemand: burntedg setzt den Bürgermeister nach dem Gespräch auf "act2").
    std::set<std::string> all_triggers;
    for (const auto& kv : engs)
        for (const DialogEvent& e : kv.second.events) all_triggers.insert(upper(e.trigger));
    int trig_total = 0, trig_room = 0, trig_none = 0, trig_else = 0;
    std::set<std::string> elsewhere;
    for (const CallSite& c : calls) {
        if (c.function != 264 && c.function != 268) continue;
        const size_t i = c.function == 264 ? 0 : 1;
        if (i >= c.args.size() || !c.literal[i] || upper(c.args[i]) == "NULL") continue;
        ++trig_total;
        const std::string t = upper(c.args[i]);
        const auto it = engs.find(c.room);
        bool ok = false;
        if (it != engs.end())
            for (const DialogEvent& e : it->second.events) ok = ok || upper(e.trigger) == t;
        if (ok)
            ++trig_room;
        else if (!all_triggers.count(t))
            ++trig_none;
        else
            elsewhere.insert(c.room + " " + t), ++trig_else;
    }
    std::string list;
    for (const std::string& e : elsewhere) list += " " + e;
    std::printf("     Auslöser aus 264/268: %d, davon %d in der Raum-ENG, %d in keiner ENG, sonst:%s\n", trig_total,
                trig_room, trig_none, list.c_str());
    check(trig_else <= 12 && trig_room + trig_none >= 110,
          fmt("Auslöser aus 264/268: %.0f in der Raum-ENG, %.0f in keiner ENG (sperren das Gespräch)", trig_room,
              trig_none));
}

// GitHub issue 2: the Russian release lacks a dialog a room script waits for (DVDWIT:NULL, gno/entrance).
SILVER_TEST_DATA(dialog_missing_event_releases_script) {
    const GameData data(game_dir);
    GameSession s(data);
    DialogRunner& d = s.dialog();
    d.enter_room("gno/entrance");
    d.script_start("DVDWIT", "NO_SUCH_TRIGGER");
    check(!d.active() && d.script_break() == 1, "missing event: the next 109 answers 1");
    check(d.script_break() == 0, "only once");
}

// gno/boilintr act1: Skript 6 startet nach 100 Takten S_DvdJan (Hauswart), BREAK1 hält an, der Hauswart spielt
// "jangive", gibt den Schlüssel (Platzhalter), resume_conversation, Dialog endet, David geht durch Ausgang 0.
SILVER_TEST_DATA(dialog_boilintr) {
    const GameData data(game_dir);
    RecordAudio audio;
    RecordDialog rec;
    GameSession::Sinks sinks;
    sinks.audio = &audio;
    sinks.dialog = &rec;
    GameSession s(data, sinks);
    s.start_in("gno/boilintr");
    const DialogRunner& d = s.dialog();
    check(s.input_system() == 2, "boilintr act1: Eingabesystem 2 vor dem Dialog");
    const int t0 = run_until(s, 400, [&] { return d.active(); });
    check(t0 > 90 && t0 < 130, fmt("Skript startet den Dialog nach %.0f Takten (VAR_6 > 100)", t0));
    check(d.script().event == "S_DVDJAN" && d.script().topic == "DVDJAN", "Ereignis S_DVDJAN, Thema DVDJAN");
    check(s.input_system() == 4, "Eingabesystem 4 während des Dialogs");
    check(d.line() && d.line()->name == "DVDANYTH" && d.line()->speaker == "DAVID", "erste Zeile DVDANYTH (David)");
    check(!audio.speech.empty() && audio.speech[0] == "levels/gno/boilintr/dvdanyth.wav",
          "Sprachdatei dvdanyth.wav angefordert");
    check(d.speech_ticks() > 20, fmt("Sprechdauer aus dem WAV-Kopf: %.0f Takte", d.speech_ticks()));

    // Spieler kann während des Dialogs nicht gehen.
    const Actor* p = s.primary_actor();
    const Vec3 before = p->position;
    s.submit(Command::move_to(before + Vec3{300, 0, 0}, false));
    s.tick();
    check(s.primary_actor()->path.empty(), "Gehen-Befehl während des Dialogs wird verworfen");
    (void)before;

    // Ohne Klick schaltet die Logik am Ende der Sprache weiter, bis BREAK1.
    const int t1 = run_until(s, 6000, [&] { return d.phase() == DialogPhase::Break; });
    check(t1 > 0, fmt("BREAK1 nach %.0f Takten ohne Klick (Weiterschalten am Ende der Sprache)", t1));
    check(d.break_number() == 1 && s.input_system() == 2, "an BREAK1: Funktion 109 liefert 1, Eingabesystem wieder 2");
    const int t2 = run_until(s, 600, [&] { return d.phase() == DialogPhase::Line; });
    check(t2 >= 0, fmt("Skript ruft resume_conversation nach %.0f Takten (jangive fertig)", t2));
    const int t3 = run_until(s, 6000, [&] { return !d.active(); });
    check(t3 > 0 && s.input_system() == 2, "Dialog endet, Eingabesystem wieder 2");
    const std::vector<std::string> want = {"start S_DVDJAN:NULL",
                                           "DVDANYTH",
                                           "JANNOB",
                                           "DVDGONE",
                                           "JANTHAN",
                                           "DVDBOI",
                                           "JANBOI",
                                           "DVDJAN",
                                           "JANTHIS",
                                           "BREAK1",
                                           "DVDTHAN",
                                           "JANTHAK",
                                           "ende S_DVDJAN"};
    std::string got;
    for (const std::string& l : rec.log) got += l + " ";
    std::printf("     Ablauf: %s\n", got.c_str());
    check(rec.log == want, "Ablauf: acht Zeilen, BREAK1, zwei Zeilen, Ende");
    check(audio.speech.size() == 10, fmt("zehn Sprachdateien angefordert (%.0f)", double(audio.speech.size())));
    const int t4 = run_until(s, 3000, [&] { return s.room().name != "gno/boilintr"; });
    check(t4 >= 0, "danach geht David durch Ausgang 0 (char_exit_door), Raumwechsel nach " + s.room().name);

    // Mit Klicks (DialogNext) geht es schneller, gleiche Zeilen.
    RecordDialog rec2;
    GameSession::Sinks sinks2;
    sinks2.dialog = &rec2;
    GameSession s2(data, sinks2);
    s2.start_in("gno/boilintr");
    run_until(s2, 400, [&] { return s2.dialog().active(); });
    int clicks = 0;
    for (int i = 0; i < 2000 && !(s2.dialog().phase() == DialogPhase::None && clicks > 0); ++i) {
        if (s2.dialog().phase() == DialogPhase::Line && i % 3 == 0)
            s2.submit(Command::simple(Command::Kind::DialogNext)), ++clicks;
        s2.tick();
    }
    check(rec2.log == want, fmt("mit %.0f Klicks dieselbe Folge", clicks));
}

// verdante/burntedg: Klick auf den Bürgermeister (NMAYOR) startet DVDMAY:NULL; nach dem Gespräch setzt das Skript
// seinen Auslöser auf "act2" (268), dazu gibt es kein Ereignis: er spricht nicht mehr.
SILVER_TEST_DATA(dialog_click_mayor) {
    const GameData data(game_dir);
    RecordDialog rec;
    GameSession::Sinks sinks;
    sinks.dialog = &rec;
    GameSession s(data, sinks);
    s.start_in("verdante/burntedg");
    const Actor* mayor = find_id(s, "NMAYOR");
    check(mayor != nullptr, "burntedg: NMAYOR angelegt");
    if (!mayor) return;
    const int32_t m = mayor->handle;
    std::string trig;
    check(s.dialog().talk_event(m, &trig) == "DVDMAY" && trig == "NULL",
          "Klick auf den Bürgermeister: Ereignis DVDMAY:NULL");
    check(s.can_talk(m), "can_talk(Bürgermeister)");
    s.submit(Command::talk(m));
    const int t0 = run_until(s, 2000, [&] { return s.dialog().active(); });
    check(t0 >= 0, fmt("David geht hin und spricht ihn an nach %.0f Takten", t0));
    // Unterwegs kommt David in den Umkreis von 1400 (Funktion 171); klickt er nicht binnen 120 Takten, spricht der
    // Bürgermeister ihn selbst an (S_DVDMAY, burntedg Skript 3 Fall 2). Beides ist richtig.
    const std::string ev = s.dialog().script().event;
    std::printf("     Dialog: %s (Partner %d)\n", ev.c_str(), int(s.dialog().partner()));
    check((ev == "DVDMAY" && s.dialog().partner() == m) || ev == "S_DVDMAY",
          "Klickdialog DVDMAY oder (Bürgermeister spricht zuerst) S_DVDMAY");
    check(s.vars().global(global("clicked_character")) == m || s.vars().global(global("clicked_character")) <= 0,
          "clicked_character = Bürgermeister (das Skript setzt es selbst zurück)");
    const Actor* d = s.primary_actor();
    const float yaw =
        std::atan2(mayor->position.x - d->position.x, mayor->position.z - d->position.z) * 180.0f / 3.14159265f;
    float diff = std::fabs(std::fmod(d->yaw - yaw + 540.0f, 360.0f) - 180.0f);
    check(diff < 2.0f, fmt("David schaut den Bürgermeister an (Abweichung %.1f Grad)", diff));
    // Klicken bis zum Ende (das Skript ruft an BREAK1 resume_conversation, sobald es den Klick gesehen hat).
    for (int i = 0; i < 6000 && s.dialog().active(); ++i) {
        if (s.dialog().phase() == DialogPhase::Line && i % 4 == 0) s.submit(Command::simple(Command::Kind::DialogNext));
        s.tick();
    }
    std::string got;
    for (const std::string& l : rec.log) got += l + " ";
    std::printf("     Ablauf: %s\n", got.c_str());
    check(!s.dialog().active() && std::find(rec.log.begin(), rec.log.end(), "MAYMUR") != rec.log.end(),
          "Dialog läuft bis MAYMUR durch (BREAK1, resume_conversation durch das Skript)");
    run_until(s, 40, [] { return false; });
    check(!s.can_talk(m), "danach Auslöser act2 (Funktion 268): kein Ereignis, kein Gespräch mehr");
}

// Der Chronist (gno/liblink, mit create_enemy angelegt) lässt sich ansprechen: DVDCHR mit dem Thema aus
// chronicler_variation (Funktion 269), beim nächsten Gespräch das nächste (110).
SILVER_TEST_DATA(dialog_chronicler) {
    const GameData data(game_dir);
    RecordDialog rec;
    GameSession::Sinks sinks;
    sinks.dialog = &rec;
    GameSession s(data, sinks);
    s.start_in("gno/liblink");
    for (int i = 0; i < 60; ++i) s.tick();
    const Actor* chr = find_id(s, "nchronicl");
    check(chr != nullptr, "gno/liblink: Chronist da");
    if (!chr) return;
    const int32_t h = chr->handle;
    std::string trig;
    check(s.dialog().talk_event(h, &trig) == "DVDCHR" && trig == "NULL",
          "Klick auf den Chronisten: Ereignis DVDCHR:NULL");
    std::vector<std::string> lines;
    for (int talk = 0; talk < 3; ++talk) {
        rec.log.clear();
        s.submit(Command::talk(h));
        check(run_until(s, 2000, [&] { return s.dialog().active(); }) >= 0, fmt("Gespräch %.0f beginnt", talk + 1));
        for (int i = 0; i < 3000 && s.dialog().active(); ++i) {
            if (s.dialog().phase() == DialogPhase::Line && i % 4 == 0)
                s.submit(Command::simple(Command::Kind::DialogNext));
            s.tick();
        }
        for (const std::string& l : rec.log)
            if (l.compare(0, 3, "CHR") == 0) lines.push_back(l);
        run_until(s, 200, [] { return false; });  // Skript: Speichermenü, "game not saved", nächstes Thema
    }
    std::string got;
    for (const std::string& l : lines) got += l + " ";
    check(lines == std::vector<std::string>({"CHRONE", "CHRTWO", "CHRTHREE"}), "drei Gespräche, drei Themen: " + got);
}

// Abgewählte Gefährten warten im Rebellenlager, alles über die Raumskripte: verdante/vivhouse Zustand 2 (S_VIVJOI mit
// Gefährtenwahl, danach 258(0)), im Lager haven/h_camptp stehen sie an ihrem Platz aus valid_hero_list_p, und wer dort
// angesprochen wird, kommt wieder mit.
SILVER_TEST_DATA(dialog_companions_return_to_camp) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/vivhouse");
    const int32_t sek = s.add_hero("hsekune");
    s.debug_goto("verdante/vivhouse", 2);
    std::vector<int32_t> pick;  // Antwort auf die Gefährtenwahl
    bool chose = false;
    auto step = [&](int i) {
        if (s.dialog().phase() == DialogPhase::ChooseHeroes) {
            s.submit(Command::dialog_heroes(pick));
            chose = true;
        } else if (s.dialog().active() && i % 4 == 0) {
            s.submit(Command::simple(Command::Kind::DialogNext));
        }
        s.tick();
    };
    for (int i = 0; i < 4000 && (s.actor(sek) || !chose); ++i) step(i);
    check(chose, "vivhouse: Gefährtenwahl aus dem Raumskript");
    check(s.handled_counts().count(258) != 0, "vivhouse: das Skript ruft 258");
    check(!s.actor(sek), "Sekune hat den Raum durch den Ausgang verlassen");
    std::vector<uint8_t> saved;
    s.story().write_state(saved);
    GameSession loaded(data);
    loaded.story().read_state({saved.data(), saved.size()}, true);
    check(loaded.story().in_camp(786432) && loaded.story().take_kept_chars().empty(),
          "im Spielstand: wartet im Lager, 221 holt sie nicht");

    auto waiting = [&s]() {
        std::vector<const Actor*> out;
        for (const auto& kv : s.actors())
            if (kv.second.handle_id == 786432) out.push_back(&kv.second);
        return out;
    };
    s.debug_goto("haven/h_camptp", 4);
    for (int i = 0; i < 20; ++i) step(i);
    check(waiting().size() == 1 && !waiting()[0]->hero, "im Lager wartet Sekune");
    if (waiting().size() != 1) return;
    const Actor* there = waiting()[0];
    check(std::fabs(there->position.x - 193) < 150 && std::fabs(there->position.z + 225) < 150,
          fmt("an ihrem Platz (%.0f, %.0f)", there->position.x, there->position.z));
    const int32_t h = there->handle;
    pick = {h};
    chose = false;
    s.submit(Command::talk(h));
    for (int i = 0; i < 4000 && !(chose && !s.dialog().active()); ++i) step(i);
    check(chose, "Ansprechen im Lager: Gefährtenwahl");
    check(s.party().size() == 2 && s.actor(h) && s.actor(h)->hero, "wieder gewählt: sie kommt mit");
    s.debug_goto("haven/h_campbt");
    s.tick();
    s.debug_goto("haven/h_camptp", 4);
    s.tick();
    check(waiting().size() == 1 && waiting()[0]->hero, "im Lager steht keine zweite Sekune");
}

// rain/rayalley: Klick auf den alten Dorfbewohner (noldvill), Dialog DVDVOM endet mit der Frage ?VOMBUY. Antwort
// geht über Funktion 74 an das Skript.
SILVER_TEST_DATA(dialog_question) {
    const GameData data(game_dir);
    for (int yes = 1; yes >= 0; --yes) {
        RecordDialog rec;
        GameSession::Sinks sinks;
        sinks.dialog = &rec;
        GameSession s(data, sinks);
        s.start_in("rain/rayalley");
        const Actor* v = find_id(s, "noldvill");
        check(v != nullptr, "rayalley: noldvill angelegt");
        if (!v) return;
        const int32_t h = v->handle;
        check(s.dialog().talk_event(h) == "DVDVOM", "Klick auf den Dorfbewohner: DVDVOM");
        s.submit(Command::talk(h));
        run_until(s, 2000, [&] { return s.dialog().active(); });
        const int t = run_until(s, 8000, [&] { return s.dialog().phase() == DialogPhase::Question; });
        check(t >= 0 && s.dialog().line() && s.dialog().line()->name == "?VOMBUY", "Frage ?VOMBUY wartet auf Ja/Nein");
        check(s.dialog().answer() == -1, "Funktion 74 vor der Antwort: -1");
        s.submit(Command::dialog_answer(yes != 0));
        s.tick();
        check(s.dialog().answer() == yes || s.dialog().answer() == -1,
              fmt("Antwort %.0f an Funktion 74 (219 setzt zurück)", yes));
        auto started_o = [&] {
            for (const std::string& l : rec.log)
                if (l.find("start O_") == 0) return true;
            return false;
        };
        const int t2 = run_until(s, 200, started_o);
        std::string got;
        for (const std::string& l : rec.log) got += l + " ";
        std::printf("     Ablauf (%s): %s\n", yes ? "ja" : "nein", got.c_str());
        check(t2 >= 0, yes ? "ja: das Skript startet O_HERMON (kein Geld, Funktion 134 ist noch 0)"
                           : "nein: das Skript startet O_HERNO");
    }
}

// Mauszeiger und Klick: ClassicInput findet den Bürgermeister unter der Maus (Mund-Zeiger) und schickt Talk.
SILVER_TEST_DATA(dialog_input) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/burntedg");
    const Actor* mayor = find_id(s, "NMAYOR");
    if (!mayor) return check(false, "NMAYOR fehlt");
    float x = 0, y = 0, dd = 0;
    s.room().projection.project(mayor->position + Vec3{0, 100, 0}, x, y, dd);
    const int sx = int(x) - s.scroll_x(), sy = int(y) - s.scroll_y();
    check(talk_actor_at(s, int(x), int(y)) == mayor->handle,
          fmt("Figur unter der Maus bei %.0f,%.0f = Bürgermeister", sx, sy));
    ClassicInput in;
    InputFrame f;
    f.ui.mouse_x = sx, f.ui.mouse_y = sy, f.ui.left_pressed = f.ui.left_down = true, f.ui.time = 1;
    std::vector<Command> out;
    in.update(f, s, out);
    check(in.hover().kind == Hover::Kind::Talk, "Mauszeiger: Sprechen (Mund)");
    check(out.size() == 1 && out[0].kind == Command::Kind::Talk && out[0].target_actor == mayor->handle,
          "Klick: Command::Talk");
}

// The figure behind the speaker of a line, and where it stands in the window (silver.exe 0x49e410, 0x4a2110).
SILVER_TEST_DATA(dialog_speaker_in_the_room) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/burntedg");
    const Actor* mayor = find_id(s, "NMAYOR");
    check(mayor && find_speaker(s, "MAYOR") == mayor, "MAYOR is NMAYOR");
    check(find_speaker(s, "David") == s.primary_actor(), "DAVID is the hero, in any case");
    check(!find_speaker(s, "MAYOR2") && !find_speaker(s, "NIEMAND") && !find_speaker(s, ""), "digit and name count");
    ui::SpeakerAnchor at;
    if (!mayor || !speaker_anchor(s, "MAYOR", at)) return check(false, "MAYOR has a place in the window");
    float x = 0, y = 0, depth = 0;
    s.room().projection.project(mayor->position, x, y, depth);
    check(at.x == int(x) - s.scroll_x() && at.bottom == int(y) - s.scroll_y() && at.top < at.bottom - 40,
          fmt("MAYOR at %.0f, head %.0f, feet %.0f", at.x, at.top, at.bottom));
}

// Function 265 (silver.exe 0x4ca4a0): the script gives a figure another name, and "Flo" another portrait too.
SILVER_TEST_DATA(dialog_override_names) {
    const GameData data(game_dir);
    GameSession s(data);
    const std::vector<NameOverride>& list = s.dialog().codes().overrides;
    check(list.size() == 4 && list[0].name == "Edith" && list[1].name == "George" && list[2].name == "Flo" &&
              list[3].name == "Longjohn",
          "four names in charstat.sct");
    check(list.size() == 4 && list[1].portrait == -1 && list[2].portrait == 40, "only Flo has a portrait of her own");

    const auto shown = [](const GameSession& g, const std::string& speaker) {
        const std::optional<ui::SpeakerLook> look = speaker_look(g, speaker);
        return look ? look->name + " " + std::to_string(look->portrait) : std::string("-");
    };
    s.start_in("verdante/subarch");
    check(find_speaker(s, "VILLBOY") && shown(s, "VILLBOY") == " -1", "subarch, -1: the villager has no name");
    check(shown(s, "DAVID") == "-", "no call: name and portrait of the speaker");
    s.start_in("rain/outertav", -1, 1);
    check(shown(s, "CAPTAIN") == "Longjohn -1", "outertav: " + shown(s, "CAPTAIN"));
    s.start_in("verdante/dockside", -1, 2);
    check(shown(s, "ALBERT") == "George -1" && shown(s, "OLDWOMAN") == "Flo 40",
          "dockside: " + shown(s, "ALBERT") + ", " + shown(s, "OLDWOMAN"));

    const std::vector<uint8_t> save = save_session(s);
    GameSession loaded(data);
    loaded.start_in("gno/boilarea");
    load_session(loaded, {save.data(), save.size()});
    check(shown(loaded, "ALBERT") == "George -1" && shown(loaded, "OLDWOMAN") == "Flo 40", "loaded: the same names");
    check(loaded.state_hash() == s.state_hash() && save_session(loaded) == save, "loaded: the same state");

    // A savegame of version 24 is the same without the list. One changed entry shows where the list lies.
    const Actor* albert = find_speaker(s, "ALBERT");
    if (!albert) return check(false, "ALBERT stands in dockside");
    s.dialog().set_name_override(albert->handle, 99);
    check(shown(s, "ALBERT") == "George -1", "an entry that is not in the list changes nothing");
    s.dialog().set_name_override(albert->handle, 0);
    const std::vector<uint8_t> renamed = save_session(s);
    check(renamed.size() == save.size() && s.state_hash() != loaded.state_hash(), "the name counts in the state");
    const auto entry = std::mismatch(save.begin(), save.end(), renamed.begin()).first - save.begin();
    const bool albert_first = albert->handle < find_speaker(s, "OLDWOMAN")->handle;
    const auto list_at = entry - (albert_first ? 8 : 16);  // number of entries, then figure and entry of each
    std::vector<uint8_t> old = save;
    check(old[size_t(list_at)] == 2, "two names in the savegame");
    old.erase(old.begin() + list_at, old.begin() + list_at + 4 + 2 * 8);
    check(silver::test::drop_face_points(old, s), "every figure is in the savegame");
    old[0] = 24;
    load_session(loaded, {old.data(), old.size()});
    check(find_speaker(loaded, "ALBERT") && shown(loaded, "ALBERT") == "-", "version 24 loads, without the names");

    s.start_in("verdante/burntedg");
    check(!s.dialog().name_override(albert->handle), "the names end with the room");
}

// The pointer of a scene (silver.exe 0x4997d0, 0x499a20, 0x49996c): the book in a cutscene and while somebody
// speaks, the arrow on a line that wants an answer, nothing in the end sequence.
SILVER_TEST_DATA(dialog_scene_pointer) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea");
    check(s.input_system() == 1 && scene_pointer(s) == ScenePointer::Free, "the player acts: free pointer");
    s.start_in("verdante/vivhouse");
    s.add_hero("hsekune");
    check(s.input_system() == 2 && scene_pointer(s) == ScenePointer::Watch, "cutscene at the start of the room: book");
    DialogRunner& d = s.dialog();
    check(d.start("S_VIVJOI", "NULL"), "S_VIVJOI starts");
    int spoken = 0;
    for (int i = 0; i < 50 && d.phase() == DialogPhase::Line; ++i) {
        const bool prompt = d.line() && d.line()->prompt;
        spoken += !prompt;
        check(scene_pointer(s) == (prompt ? ScenePointer::Choose : ScenePointer::Watch), "book on a spoken line");
        s.submit(Command::simple(Command::Kind::DialogNext));
        s.tick();
    }
    check(spoken > 0, "S_VIVJOI has spoken lines");
    check(d.phase() == DialogPhase::ChooseHeroes && scene_pointer(s) == ScenePointer::Choose, "companions: arrow");
    s.vars().set_global(GameVars::kOutroActive, 1);
    check(scene_pointer(s) == ScenePointer::Hidden, "end sequence: no pointer");
}

// Gefährtenwahl ('+', verdante/vivhouse S_VIVJOI) und Händler ('$', haven/h_orout B_SELECT:ALL) im Ablauf der Logik.
SILVER_TEST_DATA(dialog_choose_and_trade) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("verdante/vivhouse");
    const int32_t sek = s.add_hero("hsekune");
    check(s.party().size() == 2, "Gruppe David und Sekune");
    DialogRunner& d = s.dialog();
    check(d.start("S_VIVJOI", "NULL"), "S_VIVJOI startet");
    for (int i = 0; i < 50 && d.phase() == DialogPhase::Line; ++i) {
        s.submit(Command::simple(Command::Kind::DialogNext));
        s.tick();
    }
    check(d.phase() == DialogPhase::ChooseHeroes, "nach +VIVJOIN: Gefährtenwahl");
    const std::vector<int32_t> cand = d.hero_candidates();
    check(std::find(cand.begin(), cand.end(), sek) != cand.end(),
          fmt("Sekune steht zur Wahl (%.0f Helden im Raum)", double(cand.size())));
    s.submit(Command::dialog_heroes({}));  // alle abwählen
    s.tick();
    check(s.party().size() == 1 && s.actor(sek) && !s.actor(sek)->hero,
          "abgewählt: Gruppe nur David, Sekune bleibt im Raum");
    check(d.start("S_VIVJOI", "NULL"), "S_VIVJOI noch einmal");
    for (int i = 0; i < 50 && d.active(); ++i) {
        if (d.phase() == DialogPhase::ChooseHeroes)
            s.submit(Command::dialog_heroes({sek}));
        else
            s.submit(Command::simple(Command::Kind::DialogNext));
        s.tick();
    }
    check(!d.active() && s.party().size() == 2 && s.actor(sek)->hero,
          "gewählt: Sekune wieder in der Gruppe, Dialog zu Ende");

    d.enter_room("haven/h_orout");
    check(d.start("B_SELECT", "ALL"), "h_orout B_SELECT:ALL startet");
    for (int i = 0; i < 10 && d.phase() == DialogPhase::Line; ++i) {
        s.submit(Command::simple(Command::Kind::DialogNext));
        s.tick();
    }
    check(d.phase() == DialogPhase::Trade && d.line() && d.line()->prompt == '$', "nach $BUZPOT2: Händler");
    s.submit(Command::simple(Command::Kind::DialogClose));
    s.tick();
    check(!d.active() && s.input_system() != 4, "Händler verlassen: Dialog zu Ende, Eingabe frei");
}

// Einstellung Dialog (Text, Sprache, beides): ohne Sprache wird keine Stimme angefordert und die Zeile hat keine
// Sprechdauer (Weiterschalten nur per Klick); mit Sprache wie im Test dialog_boilintr.
SILVER_TEST_DATA(dialog_speech_setting) {
    const GameData data(game_dir);
    for (const bool speech : {true, false}) {
        RecordAudio audio;
        RecordDialog rec;
        GameSession::Sinks sinks;
        sinks.audio = &audio;
        sinks.dialog = &rec;
        GameSession s(data, sinks);
        s.dialog().set_speech_enabled(speech);
        s.start_in("gno/boilintr");
        const DialogRunner& d = s.dialog();
        const int t0 = run_until(s, 400, [&] { return d.active(); });
        const std::string mode = speech ? "mit Sprache: " : "nur Text: ";
        check(t0 > 0 && d.line() && d.line()->name == "DVDANYTH", mode + "erste Zeile DVDANYTH erscheint");
        check(audio.speech.empty() != speech, mode + (speech ? "Sprachdatei angefordert" : "keine Sprachdatei"));
        check((d.speech_ticks() > 0) == speech && (!d.speech_path().empty()) == speech,
              mode + (speech ? "Sprechdauer gesetzt" : "keine Sprechdauer, Zeile wartet auf Klick"));
        if (!speech) {
            // Ohne Klick bleibt die Zeile stehen (kein Weiterschalten am Ende der Sprache).
            for (int i = 0; i < 1500; ++i) s.tick();
            check(d.phase() == DialogPhase::Line && d.line() && d.line()->name == "DVDANYTH",
                  "nur Text: nach 1500 Takten noch dieselbe Zeile");
        }
    }
}

// Karte 3559: der Übungshinweis (SYSTEM) sperrt nichts, bleibt stehen und verschwindet nur mit 210 (davhouse räumt
// jeden selbst weg und wartet nie auf das Schließen).
SILVER_TEST_DATA(dialog_system_hint) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilintr");
    DialogRunner& d = s.dialog();
    d.enter_room("verdante/davhouse");
    for (const char* trigger : {"attack", "l_attack", "lunge", "l_lunge", "swipe_r", "l_swiper", "swipe_l", "l_swipel",
                                "turn", "l_turn", "dodge", "l_dodge", "shield", "l_shield"}) {
        const std::string tr = trigger;
        const int32_t input = s.input_system();
        check(d.start("SYSTEM", tr) && d.hint() && d.script().steps.size() == 1, "eine Zeile: " + tr);
        check(!d.blocks_input() && s.input_system() == input, "Eingabe bleibt frei: " + tr);
        d.next();
        for (int i = 0; i < 1000; ++i) d.tick();
        check(d.hint(), "Klick und Zeit lassen ihn stehen: " + tr);
        d.abort();
        check(!d.active() && s.input_system() == input, "210 räumt ihn weg: " + tr);
    }
}

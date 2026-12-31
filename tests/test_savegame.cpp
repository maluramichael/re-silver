// Spielstände und Einstellungen (engine/game/savegame, engine/game/settings, docs/module-ablauf.md) ohne Fenster:
// Laden stellt den Zustand exakt wieder her (gleiche Befehle danach, gleicher Zustand wie ohne Speichern), Format mit
// Prüfsumme und Version, Ablage, Vorschaubild, silver.ini.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game/story.h"
#include "old_state.h"
#include "re/inflate.h"
#include "script/vm.h"
#include "ui/main_menu.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

std::string fmt(const char* f, double a = 0, double b = 0) {
    char buf[300];
    std::snprintf(buf, sizeof(buf), f, a, b);
    return buf;
}

const RoomExit* open_exit(const GameSession& s) {
    for (const RoomExit& e : s.room().exits)
        if (!s.exit_blocked(e.exit)) return &e;
    return nullptr;
}

// Befehlsfolge je Takt (abhängig vom Takt und vom Zustand, damit sie nach dem Laden gleich weiterläuft).
void commands(GameSession& s, int64_t t) {
    const Actor* p = s.primary_actor();
    if (!p) return;
    if (t == 5) s.submit(Command::move_to(p->position + Vec3{200, 0, 300}, false));
    if (t == 60) s.submit(Command::move_to(p->position + Vec3{-150, 0, 100}, true));
    if (t == 130) {
        if (const RoomExit* e = open_exit(s)) s.submit(Command::use_exit(e->exit, true));
    }
    if (t == 420) s.submit(Command::move_to(p->position + Vec3{120, 0, -80}, false));
}

using Starter = std::function<void(GameSession&)>;

// Läuft `total` Takte ohne Unterbrechung und dieselben Takte mit Speichern bei `save_at` und Laden in eine andere
// Session (die vorher in einem fremden Raum lief). Vergleicht Hash und den ganzen gespeicherten Zustand am Ende.
void roundtrip(const GameData& data, const std::string& what, const Starter& start, int64_t save_at, int64_t total) {
    GameSession a(data);
    start(a);
    std::vector<uint8_t> state;
    std::string room_at_save;
    // Gespeichert wird am ersten Takt ab save_at, an dem Speichern erlaubt ist (nicht mitten in einem Dialog,
    // nicht während ein Skript wartet); das Spiel bietet Speichern nur dann an.
    bool saved = false;
    for (int64_t t = 0; t < total; ++t) {
        if (!saved && t >= save_at && can_save(a)) {
            state = save_session(a);
            room_at_save = a.room().name;
            save_at = t;
            saved = true;
        }
        commands(a, t);
        a.tick();
    }
    check(saved, what + ": Speichern möglich ab Takt " + std::to_string(save_at));
    if (!saved) return;
    GameSession b(data);
    b.start_in("gno/goingdwn");  // anderer Zustand vorher, Laden muss alles ersetzen
    for (int i = 0; i < 30; ++i) b.tick();
    load_session(b, {state.data(), state.size()});
    check(b.ticks() == save_at && b.room().name == room_at_save,
          what + ": nach dem Laden Takt " + std::to_string(b.ticks()) + " in " + b.room().name);
    const std::vector<uint8_t> again = save_session(b);
    check(again == state,
          what + ": Laden und wieder Speichern ergibt dieselben Bytes (" + std::to_string(state.size()) + ")");
    for (int64_t t = save_at; t < total; ++t) {
        commands(b, t);
        b.tick();
    }
    check(a.state_hash() == b.state_hash(), what + ": gleicher Zustand am Ende (" + a.room().name + ", " +
                                                std::to_string(a.room_changes()) + " Raumwechsel)");
    if (can_save(a) && can_save(b))
        check(save_session(a) == save_session(b),
              what + ": gesamter Zustand gleich (Figuren, Spielvariablen, Skriptdaten)");
}

std::string temp_dir(const std::string& name) {
    return join_path(executable_dir(), name);
}

}  // namespace

// Neues Spiel (davhouse mit Skript 0 und 1, David, Großvater, Musik) und gno/boilarea mit Raumwechsel.
SILVER_TEST_DATA(savegame_exact) {
    GameData data(game_dir);
    roundtrip(
        data, "neues Spiel, Stand bei Takt 100", [](GameSession& s) { s.start_in(GameSession::kHomeRoom); }, 100, 400);
    roundtrip(data, "boilarea, Stand vor dem Ausgang", [](GameSession& s) { s.start_in("gno/boilarea"); }, 90, 500);
    roundtrip(
        data, "boilarea, Stand nach dem Raumwechsel",
        [](GameSession& s) {
            s.start_in("gno/boilarea");
            s.add_hero("hsekune");
        },
        200, 520);
    roundtrip(data, "Stand bei Takt 0", [](GameSession& s) { s.start_in("verdante/burntedg"); }, 0, 200);
}

// Gespeichert wird der Raumzustand aller Räume (levels.sct-Werte und Änderungen durch Skripte).
SILVER_TEST_DATA(savegame_contents) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    for (int i = 0; i < 40; ++i) s.tick();
    s.vars().set_scene_field("gno/boilarea", GameVars::kRoomState, 7);
    s.vars().set_global(GameVars::kClickedDoor, 3);
    const std::vector<uint8_t> st = save_session(s);
    GameSession b(data);
    b.new_game();
    load_session(b, {st.data(), st.size()});
    check(b.vars().scene_field("gno/boilarea", GameVars::kRoomState) == 7, "Raumzustand eines anderen Raums kommt mit");
    check(b.vars().scene_field("verdante/davhouse", GameVars::kRoomState) ==
              s.vars().scene_field("verdante/davhouse", GameVars::kRoomState),
          "Raumzustand davhouse kommt mit");
    check(b.vars().global(GameVars::kClickedDoor) == 3, "globale Spielvariable kommt mit");
    check(b.actors().size() == s.actors().size() && b.party().size() == s.party().size(), "Figuren und Gruppe");
    check(b.music() == s.music(), "Musik: " + b.music());
    check(b.vm().loaded() && b.vm().data_words() == s.vm().data_words(), "Datenvariablen des Raumskripts");
    bool same_data = true;
    for (uint32_t i = 0; i < s.vm().data_words(); ++i)
        same_data = same_data && s.vm().data_var(i) == b.vm().data_var(i);
    check(same_data, "Datenvariablen gleich");
    std::printf("     Zustand %zu Byte, %zu Figuren, %zu Raumfelder\n", st.size(), s.actors().size(),
                s.vars().scene_fields().size());
}

// A state of version 25, without Actor::face_point, still loads.
SILVER_TEST_DATA(savegame_before_face_point) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", -1, 2);
    s.add_hero("hsekune");
    const Vec3 mark = {1234.5f, -77.25f, 4321.75f};
    s.submit(Command::face(mark));
    s.tick();
    std::vector<uint8_t> state = save_session(s);
    GameSession loaded(data);
    loaded.new_game();
    load_session(loaded, {state.data(), state.size()});
    check(loaded.primary_actor()->face_point.x == mark.x && save_session(loaded) == state, "version 26: the point too");

    const size_t size = state.size();
    check(silver::test::drop_face_points(state, s) && size - state.size() == 2 * 13, "two figures without a point");
    state[0] = 25;
    load_session(loaded, {state.data(), state.size()});
    check(loaded.state_hash() == s.state_hash() && loaded.primary_actor()->face_point.x == 0,
          "version 25 loads the same game");
}

// Fehler beim Laden lassen die Session unverändert.
SILVER_TEST_DATA(savegame_load_errors) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea");
    for (int i = 0; i < 20; ++i) s.tick();
    std::vector<uint8_t> st = save_session(s);
    GameSession b(data);
    b.new_game();
    for (int i = 0; i < 10; ++i) b.tick();
    const uint64_t before = b.state_hash();
    auto fails = [&](std::vector<uint8_t> bytes, const std::string& what) {
        bool threw = false;
        try {
            load_session(b, {bytes.data(), bytes.size()});
        } catch (const std::exception& e) {
            threw = true;
            std::printf("     %s: %s\n", what.c_str(), e.what());
        }
        check(threw && b.state_hash() == before, what + ": Ausnahme, Session unverändert");
    };
    std::vector<uint8_t> v = st;
    v[0] = 99;  // Zustandsversion
    fails(v, "neuere Zustandsversion");
    fails(std::vector<uint8_t>(st.begin(), st.begin() + st.size() / 2), "abgeschnitten");
    v = st;
    // Raumname "gno/boilarea" (12 Zeichen) durch einen unbekannten gleicher Länge ersetzen.
    const std::string fake = "gno/xxxxxxxx";
    std::copy(fake.begin(), fake.end(), v.begin() + 8);
    fails(v, "unbekannter Raum");
}

SILVER_TEST(savegame_file_format) {
    SaveGame g;
    g.info.name = "Davids Haus";
    g.info.saved_at = 1764680000;
    g.info.room = "verdante/davhouse";
    g.info.ticks = 12345;
    g.preview.width = 4, g.preview.height = 2;
    g.preview.pixels = {0x102030, 0x405060, 0x708090, 0xa0b0c0, 0xffffff, 0, 0x123456, 0x654321};
    g.session = {1, 2, 3, 4, 5};
    SaveItem it;
    it.owner = 7, it.type = 42, it.count = 3;
    g.items.push_back(it);
    const std::vector<uint8_t> f = encode_save(g);
    const SaveGame d = decode_save({f.data(), f.size()});
    check(d.info.name == g.info.name && d.info.saved_at == g.info.saved_at && d.info.room == g.info.room &&
              d.info.ticks == g.info.ticks && d.info.version == kSaveVersion,
          "INFO zurückgelesen");
    check(d.preview.pixels == g.preview.pixels && d.preview.width == 4, "Vorschaubild zurückgelesen");
    check(d.session == g.session, "Zustand zurückgelesen");
    check(d.items.size() == 1 && d.items[0].type == 42 && d.items[0].count == 3, "Gegenstandsliste zurückgelesen");
    const SaveGame info = decode_save({f.data(), f.size()}, true);
    check(info.session.empty() && info.info.name == g.info.name, "nur Kopf lesen");

    auto throws = [](std::vector<uint8_t> b, const std::string& what) {
        bool t = false;
        try {
            decode_save({b.data(), b.size()});
        } catch (const std::exception& e) {
            t = true;
            std::printf("     %s: %s\n", what.c_str(), e.what());
        }
        check(t, what + " wird abgelehnt");
    };
    std::vector<uint8_t> bad = f;
    bad[30] ^= 1;
    throws(bad, "ein Bit gekippt");
    bad = f;
    bad[4] = 2;  // Version 2, Prüfsumme neu
    const uint32_t c = re::crc32(bad.data(), bad.size() - 4);
    std::memcpy(bad.data() + bad.size() - 4, &c, 4);
    throws(bad, "neuere Formatversion");
    throws(std::vector<uint8_t>(f.begin(), f.begin() + 10), "zu kurz");

    // Unbekannter Abschnitt wird übergangen: "XTRA" vor die Prüfsumme setzen, Abschnittszahl erhöhen.
    std::vector<uint8_t> ext(f.begin(), f.end() - 4);
    const uint8_t extra[] = {'X', 'T', 'R', 'A', 3, 0, 0, 0, 9, 9, 9};
    ext.insert(ext.end(), extra, extra + sizeof(extra));
    ext[8] = 5;
    const uint32_t c2 = re::crc32(ext.data(), ext.size());
    const uint8_t* cp = reinterpret_cast<const uint8_t*>(&c2);
    ext.insert(ext.end(), cp, cp + 4);
    bool ok = true;
    try {
        ok = decode_save({ext.data(), ext.size()}).session == g.session;
    } catch (const std::exception&) {
        ok = false;
    }
    check(ok, "unbekannter Abschnitt wird übergangen");
    check(re::crc32("123456789", 9) == 0xcbf43926u, "CRC-32 Prüfwert 0xCBF43926");
}

SILVER_TEST(savegame_preview) {
    std::vector<uint32_t> img(640 * 480, 0x204060);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) img[size_t(y) * 640 + x] = (x + y) % 2 ? 0xffffff : 0;
    const SavePreview p = make_preview(img.data(), 640, 480);
    check(p.width == kPreviewWidth && p.height == kPreviewHeight && p.pixels.size() == 160u * 120u, "160x120");
    check(p.pixels[1] == 0x204060 && p.pixels[160 * 120 - 1] == 0x204060, "Fläche behält die Farbe");
    check(p.pixels[0] == 0x7f7f7f, "4x4 Schachbrett wird gemittelt (0x7f7f7f)");
}

SILVER_TEST_DATA(savegame_store) {
    GameData data(game_dir);
    const std::string dir = temp_dir("test_saves");
    SaveStore store(dir, 5);
    for (int i = 0; i < 5; ++i) store.remove(i);
    check(store.list().size() == 5 && !store.entry(0).used, "leere Ablage: 5 freie Plätze");
    GameSession s(data);
    s.start_in(GameSession::kHomeRoom);
    for (int i = 0; i < 30; ++i) s.tick();
    SaveGame g = capture_save(s, "Erster Stand");
    std::vector<uint32_t> img(640 * 480, 0x336699);
    g.preview = make_preview(img.data(), 640, 480);
    store.write(2, g);
    const SaveStore::Entry e = store.entry(2);
    check(e.used && !e.broken && e.info.name == "Erster Stand" && e.info.room == "verdante/davhouse" &&
              e.info.ticks == 30,
          "Platz 3 belegt: " + e.info.name + ", " + e.info.room + ", " + format_save_time(e.info.saved_at) + ", " +
              format_play_time(e.info.ticks));
    check(e.preview.width == 160 && e.preview.pixels[0] == 0x336699, "Vorschaubild aus der Liste");
    check(store.path(2).find("save03.sav") != std::string::npos, "Dateiname save03.sav");
    const SaveGame r = store.read(2);
    GameSession b(data);
    b.start_in("gno/boilarea");
    load_session(b, {r.session.data(), r.session.size()});
    check(b.state_hash() == s.state_hash(), "aus der Datei geladen: gleicher Zustand");
    // Kaputte Datei: als belegt, aber beschädigt gemeldet.
    std::vector<uint8_t> junk(100, 0x55);
    write_file(store.path(4), junk);
    const SaveStore::Entry k = store.entry(4);
    check(k.used && k.broken, "beschädigte Datei erkannt: " + k.error);
    check(store.remove(2) && !store.exists(2), "löschen");
    store.remove(4);
    check(format_play_time(kTicksPerSecond * 3723) == "1:02:03", "Spielzeit 1:02:03");
}

// Der Chronist (gno/liblink): nach dem Gespräch verlangt sein Skript die Seite "Speichern" (302). Wird gespeichert,
// verschwindet er, im laufenden Spiel und im geladenen Stand; ohne Speichern bleibt er.
SILVER_TEST_DATA(savegame_chronicler) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/liblink");
    for (int i = 0; i < 60; ++i) s.tick();
    int32_t h = 0;
    for (const auto& kv : s.actors())
        if (kv.second.id.find("chronicl") != std::string::npos) h = kv.first;
    check(h != 0, "gno/liblink: Chronist da");
    if (!h) return;
    auto talk = [&s, h]() {
        s.submit(Command::talk(h));
        for (int i = 0; i < 4000; ++i) {
            if (s.dialog().phase() == DialogPhase::Line && i % 4 == 0)
                s.submit(Command::simple(Command::Kind::DialogNext));
            s.tick();
            if (s.story().take_save_request()) return true;
        }
        return false;
    };
    check(talk(), "nach dem Gespräch verlangt das Skript die Seite Speichern (302)");
    for (int i = 0; i < 200; ++i) s.tick();
    check(s.actor(h) != nullptr, "nicht gespeichert: er bleibt");
    check(talk(), "nächstes Gespräch, wieder die Seite Speichern");

    SaveStore store(temp_dir("test_saves_chronicler"), 1);
    const int32_t count = s.vars().global(GameVars::kSavedGames);
    bool threw = false;
    try {
        save_to_slot(s, store, 5, "kein Platz", SavePreview());
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw && s.vars().global(GameVars::kSavedGames) == count, "Schreiben fehlgeschlagen: Zähler bleibt");
    const SaveGame g = save_to_slot(s, store, 0, "Beim Chronisten", SavePreview());
    for (int i = 0; i < 200; ++i) s.tick();
    check(s.actor(h) == nullptr, "gespeichert: er verschwindet");

    GameSession b(data);
    load_session(b, {g.session.data(), g.session.size()});
    check(b.actor(h) != nullptr, "geladen: er steht noch da");
    for (int i = 0; i < 200; ++i) b.tick();
    check(b.actor(h) == nullptr && b.input_system() == 1, "geladen: er verschwindet, der Spieler führt wieder");
    store.remove(0);
}

// palace/s_room_2: "lamp" steht in der Liste vor "rightsid", läuft aber später. Ihr Bild liegt oben, auch nach dem
// Laden. Beim Betreten halten alle drei auf Bild 2; die Lampe (Datenwort 6) startet sonst erst das gelöste Rätsel.
SILVER_TEST_DATA(savegame_room_anim_order) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("palace/s_room_2");
    for (int i = 0; i < 100; ++i) s.tick();
    s.debug_set_script_var(6, 1);
    for (int i = 0; i < 260; ++i) s.tick();
    auto order = [](const GameSession& g) {
        std::string names;
        for (const RoomAnim* r : g.room_anims_in_draw_order()) names += r->name + " ";
        return names;
    };
    const std::string drawn = order(s);
    check(drawn.find("rightsid ") < drawn.find("lamp "), "lamp zuletzt gezeichnet, liegt über rightsid: " + drawn);
    const std::vector<uint8_t> state = save_session(s);
    GameSession b(data);
    load_session(b, {state.data(), state.size()});
    check(order(b) == drawn, "nach dem Laden dieselbe Zeichenreihenfolge: " + order(b));
}

// Karte #3386: Tastenbelegung (Vorgaben = bisherige Tasten, Tausch bei doppelter Taste, silver.ini hin und zurück).
SILVER_TEST(settings_key_bindings) {
    KeyBindings k;
    check(k[KeyAction::Hero1] == '1' && k[KeyAction::Forward] == 'W' && k[KeyAction::Dodge] == 0x20 &&
              k[KeyAction::SelectAll] == 0xde && k[KeyAction::CycleHero] == 0x09,
          "Vorgaben sind die bisherigen Tasten");
    check(k[KeyAction::Magic1] == 0x70 && k[KeyAction::Magic3] == 0x72 && k[KeyAction::Shots1] == 0x74 &&
              k[KeyAction::ShotsAll] == 0x77 && k[KeyAction::LastWeapon] == '7' && k[KeyAction::LastRanged] == '9' &&
              k[KeyAction::Map] == 'M',
          "Vorgaben der rechten Hand nach Handbuch S. 14: F1 bis F3, F5 bis F8, 7 bis 9, M");
    check(k[KeyAction::NextTarget] == 'T' && k[KeyAction::CastTarget] == 'Q' && k[KeyAction::CastArea] == 'G' &&
              k[KeyAction::Shield] == 'E',
          "next target and the two spells have their own keys");
    for (int i = 0; i < kKeyActionCount; ++i)
        for (int j = i + 1; j < kKeyActionCount; ++j)
            check(k.vk[i] == 0 || k.vk[i] != k.vk[j],
                  "two actions share a default key: " + action_ini_name(KeyAction(i)) + ", " +
                      action_ini_name(KeyAction(j)));
    k.assign(KeyAction::Slash, 'W');  // W hatte "Vorwärts": die bekommt das J der Aktion Schlag
    check(k[KeyAction::Slash] == 'W' && k[KeyAction::Forward] == 'J',
          "doppelte Taste: die andere Aktion bekommt die alte");
    Settings s;
    s.keys = k;
    s.keys.vk[int(KeyAction::Shield)] = 0;
    std::vector<std::string> w;
    const Settings back = parse_settings(format_settings(s), &w);
    check(back.keys == s.keys && w.empty(), "Belegung hin und zurück (auch unbelegt)");
    w.clear();
    const Settings bad = parse_settings("taste_held1=Nirgendwo\ntaste_schild=F6\n", &w);
    check(bad.keys[KeyAction::Hero1] == '1' && bad.keys[KeyAction::Shield] == 0x75 && w.size() == 1,
          "unbekannter Tastenname gemeldet, gültiger gesetzt");
    check(binding_key_code("space") == 0x20 && binding_key_code("f12") == 0x7b && binding_key_name('Q') == "Q" &&
              !bindable_key(0x1b) && !bindable_key(0x10),
          "Tastennamen und belegbare Tasten");
    // All named key values written by 0.15.0, including its OEM plus spelling.
    const auto reads_legacy_key = [](const std::string& name, int vk) {
        std::vector<std::string> warnings;
        const Settings settings = parse_settings("key_hero1=" + name + "\n", &warnings);
        check(settings.keys[KeyAction::Hero1] == vk && warnings.empty(), "0.15.0 key name: " + name);
    };
    for (int vk = '0'; vk <= '9'; ++vk) reads_legacy_key(std::string(1, char(vk)), vk);
    for (int vk = 'A'; vk <= 'Z'; ++vk) reads_legacy_key(std::string(1, char(vk)), vk);
    for (int i = 0; i < 10; ++i) reads_legacy_key("Num" + std::to_string(i), 0x60 + i);
    for (int i = 1; i <= 12; ++i) reads_legacy_key("F" + std::to_string(i), 0x6f + i);
    const struct {
        const char* name;
        int vk;
    } legacy_keys[] = {
        {"Space", 0x20},    {"Tab", 0x09},  {"Enter", 0x0d},  {"Backspace", 0x08}, {"PageUp", 0x21},
        {"PageDown", 0x22}, {"End", 0x23},  {"Home", 0x24},   {"Left", 0x25},      {"Up", 0x26},
        {"Right", 0x27},    {"Down", 0x28}, {"Insert", 0x2d}, {"Delete", 0x2e},    {"'", 0xde},
        {",", 0xbc},        {".", 0xbe},    {"-", 0xbd},      {"+", 0xbb},         {"[", 0xdb},
        {"]", 0xdd},        {";", 0xba},    {"/", 0xbf},      {"\\", 0xdc},        {"`", 0xc0},
    };
    for (const auto& key : legacy_keys) reads_legacy_key(key.name, key.vk);
    const Settings plus = parse_settings("key_hero1=+\n");
    const std::string canonical = format_settings(plus);
    check(canonical.find("key_hero1==\r\n") != std::string::npos && parse_settings(canonical).keys == plus.keys,
          "The old plus spelling is saved as equals and still round-trips");
}

// Karte 3333: englische Schlüssel. Die Datei einer Fassung bis 0.12.2 wird weiter gelesen.
SILVER_TEST(settings_ini_german_keys) {
    const char* german =
        "[optionen]\r\nhelligkeit=70\r\nmenue_auto_schliessen=ja\r\nenergieanzeige_immer=nein\r\n"
        "waffenwechsel_automatisch=nein\r\ndialog=beides\r\nlinkshaender_maus=ja\r\n"
        "[ton]\r\nlautstaerke_effekte=10\r\nlautstaerke_musik=20\r\nlautstaerke_sprache=30\r\n"
        "[ablauf]\r\nskipintro=nein\r\noriginalmodus=ja\r\nspeichern_ueberall=nein\r\nentwicklerreiter=ja\r\n"
        "[steuerung]\r\nsteuerung=modern\r\nmenuetaste=F4\r\ntaste_schild=F6\r\ntaste_held1=keine\r\n"
        "[anzeige]\r\nfenster_faktor=2\r\nvollbild=ja\r\nvollbild_exklusiv=ja\r\nskalierung=einpassen\r\n"
        "raender=schwarz\r\naufloesung=640x480\r\nseitenverhaeltnis=16:9\r\nscharf=aus\r\nausgabe=d3d9\r\n"
        "filter=kanten\r\n";
    Settings want;
    want.brightness = 70, want.menu_auto_close = true, want.energy_always = false, want.auto_change_weapons = false;
    want.dialogue = Settings::Dialogue::Both, want.left_hand_mouse = true;
    want.sfx_volume = 10, want.music_volume = 20, want.speech_volume = 30;
    want.skip_intro = false, want.original_mode = true, want.save_anywhere = false, want.developer_tabs = true;
    want.controls = Settings::ControlScheme::Modern, want.menu_key = 0x73;
    want.keys.vk[int(KeyAction::Shield)] = 0x75, want.keys.vk[int(KeyAction::Hero1)] = 0;
    want.window_scale = 2, want.fullscreen = true, want.fullscreen_exclusive = true, want.integer_scaling = false;
    want.blur_borders = false;
    want.aspect = Settings::Aspect::Wide16x9, want.sharp = 1, want.direct3d = true;
    want.filter = Settings::Filter::Edge;
    std::vector<std::string> w;
    const Settings read = parse_settings(german, &w);
    check(read == want && w.empty(), "deutsche silver.ini wird gelesen (" + std::to_string(w.size()) + " Meldungen)");

    const std::string out = format_settings(read);
    std::string old;
    for (const char* key : {"helligkeit=", "vollbild", "skalierung=", "raender=", "aufloesung=", "ausgabe=", "taste_",
                            "[anzeige]", "=ja\r\n", "=nein\r\n", "=keine\r\n"})
        if (out.find(key) != std::string::npos) old += std::string(" ") + key;
    check(old.empty(), "geschrieben wird englisch, noch deutsch:" + old);
    check(out.find("\nwindow=fullscreen\r\n") != std::string::npos && out.find("\nwidth=0\r\n") != std::string::npos &&
              out.find("\nkey_shield=F6\r\n") != std::string::npos,
          "window=, width=, key_*");
    check(parse_settings(out, &w) == want && w.empty(), "und wieder gelesen");

    // Karte 4083: jede Fassung bis 0.12.2 schrieb aufloesung=640x480 ohne Wirkung. Das ist keine Wahl des Spielers.
    const Settings stored = parse_settings("aufloesung=640x480\n", &w);
    check(stored.output_width == 0 && stored.output_height == 0 && w.empty(), "altes aufloesung= bleibt automatisch");
    const Settings sized = parse_settings("width=1920\nheight=1080\n", &w);
    check(sized.output_width == 1920 && sized.output_height == 1080 && parse_settings(format_settings(sized)) == sized,
          "width= und height= gelesen und geschrieben");
    check(parse_settings("width=10\n", &w).output_width == 320 && w.empty(), "zu klein: auf 320 geklemmt");

    // Beide Namen in einer Datei: der neue gilt, egal in welcher Zeile.
    const Settings mixed = parse_settings(
        "brightness=60\nhelligkeit=20\nwindow=borderless\nvollbild=nein\n"
        "vollbild_exklusiv=ja\n",
        &w);
    check(mixed.brightness == 60 && mixed.fullscreen && !mixed.fullscreen_exclusive && w.empty(),
          "neuer Schlüssel schlägt alten");

    // Fenster mit gemerktem Exklusivmodus (Alt+Enter wählt ihn): bleibt über Schreiben und Lesen erhalten.
    Settings windowed;
    windowed.fullscreen_exclusive = true;
    check(parse_settings(format_settings(windowed)) == windowed, "window=windowed behält fullscreen_exclusive");
}

SILVER_TEST(settings_ini) {
    Settings s;
    check(s.dialogue == Settings::Dialogue::Speech && !s.subtitles() && s.speech(), "Vorgabe: Sprache wie im Original");
    s.brightness = 70;
    s.menu_auto_close = true;
    s.energy_always = false;
    s.dialogue = Settings::Dialogue::Speech;
    s.left_hand_mouse = true;
    s.sfx_volume = 0, s.music_volume = 35, s.speech_volume = 80;
    s.skip_intro = false;
    s.controls = Settings::ControlScheme::Modern;
    s.window_scale = 2;
    s.fullscreen = true, s.fullscreen_exclusive = true, s.integer_scaling = false, s.blur_borders = false;
    s.output_width = 1920, s.output_height = 1080;
    s.aspect = Settings::Aspect::Wide16x9;
    s.filter = Settings::Filter::Smooth;
    s.sharp = 3;
    s.direct3d = true;
    s.menu_key = 0x73, s.developer_tabs = true;  // internes Menü: F4, Entwicklerreiter (tests/test_internal_menu.cpp)
    std::vector<std::string> w;
    const Settings r = parse_settings(format_settings(s), &w);
    check(r == s && w.empty(), "silver.ini schreiben und lesen ergibt dieselben Werte");
    check(!r.subtitles(), "Dialog Sprache: keine Untertitel");

    // Karte 3431: Intro-Filme überspringen, Vorgabe an, wird gespeichert, Schalter überstimmen die Datei.
    const Settings def;
    check(def.skip_intro && skip_startup_movies(def, false, false), "Vorgabe: Startfilme übersprungen");
    check(!skip_startup_movies(def, false, true), "-playintro: Filme wie im Original");
    Settings orig = def;
    orig.skip_intro = false;
    check(!skip_startup_movies(orig, false, false) && skip_startup_movies(orig, true, false),
          "ini aus: Filme laufen, -skipintro überspringt");
    check(!skip_startup_movies(orig, true, true), "-playintro schlägt -skipintro");
    check(!parse_settings(format_settings(orig)).skip_intro && parse_settings(format_settings(def)).skip_intro,
          "skipintro in silver.ini gespeichert");
    std::vector<std::string> ow;
    check(parse_settings("[ablauf]\nintro=ja\n", &ow).skip_intro && ow.empty(),
          "alter Schlüssel intro= stört nicht und meldet nichts");

    // Karte 3520: Original-Modus schaltet die Zusätze ab, ohne die gespeicherten Werte zu ändern.
    Settings om;
    om.controls = Settings::ControlScheme::Modern;
    check(om.save_allowed() && om.intro_skipped() && om.modern_controls(), "ohne Original-Modus gelten die Zusätze");
    om.original_mode = true;
    check(!om.save_allowed() && !om.intro_skipped() && !om.modern_controls() && !skip_startup_movies(om, false, false),
          "Original-Modus: Speichern nur beim Chronisten, Startfilme, klassische Steuerung");
    const Settings reread = parse_settings(format_settings(om));
    check(reread == om && reread.save_anywhere && reread.skip_intro,
          "originalmodus gespeichert, eigene Werte erhalten");

    w.clear();
    const Settings g =
        parse_settings("[x]\nhelligkeit=250\nlautstaerke_musik=abc\nunbekannt=1\nkaputt\n; kommentar\n", &w);
    check(g.brightness == 100 && g.music_volume == 100 && w.size() == 3,
          "geklemmt, unlesbar und unbekannt gemeldet (" + std::to_string(w.size()) + " Meldungen)");

    ui::MenuSettings m = to_menu(s);
    Settings back;
    from_menu(back, m);
    check(back.brightness == 70 && back.dialogue == Settings::Dialogue::Speech && back.music_volume == 35 &&
              back.left_hand_mouse,
          "Optionsmenü hin und zurück");
    Settings mod;
    mod.controls = Settings::ControlScheme::Modern;
    ui::MenuSettings mm = to_menu(mod);
    Settings mod_back;
    from_menu(mod_back, mm);
    mm.modern_controls = false;
    Settings classic_back;
    from_menu(classic_back, mm);
    check(!mm.modern_controls && mod_back.controls == Settings::ControlScheme::Modern &&
              classic_back.controls == Settings::ControlScheme::Classic,
          "Steuerschema im Optionsmenü hin und zurück");

    // The key lines of a silver.ini that the build before the actions next_target, cast_target and cast_area wrote,
    // with the slash bound to G: every line keeps its meaning, the area spell (default G) stays unbound.
    const std::vector<std::string> before = {
        "key_hero1=1",     "key_hero2=2",      "key_hero3=3",       "key_all_heroes='", "key_next_hero=Tab",
        "key_magic1=F1",   "key_magic2=F2",    "key_magic3=F3",     "key_missile1=F5",  "key_missile2=F6",
        "key_missile3=F7", "key_missile4=F8",  "key_last_weapon=7", "key_last_spell=8", "key_last_ranged=9",
        "key_map=M",       "key_forward=W",    "key_back=S",        "key_left=A",       "key_right=D",
        "key_slash=G",     "key_swing_left=U", "key_swing_right=O", "key_thrust=I",     "key_backhand=K",
        "key_special=L",   "key_ranged=F",     "key_dodge=Space",   "key_shield=E",     "key_ring_menu=R"};
    std::string old_file = "[controls]\r\ncontrols=modern\r\n";
    for (const std::string& line : before) old_file += line + "\r\n";
    w.clear();
    const Settings older = parse_settings(old_file, &w);
    const std::string rewritten = format_settings(older);
    std::string changed;
    for (const std::string& line : before)
        if (rewritten.find("\n" + line + "\r") == std::string::npos) changed += " " + line;
    check(changed.empty() && w.empty() && older.keys[KeyAction::NextTarget] == 'T' &&
              older.keys[KeyAction::CastTarget] == 'Q' && older.keys[KeyAction::CastArea] == 0,
          "older silver.ini keeps its keys, a taken default gives way:" + changed);

    const std::string path = temp_dir("test_silver.ini");
    save_settings(path, s);
    check(load_settings(path) == s, "Datei schreiben und lesen");
    std::remove(path.c_str());
    check(load_settings(path) == Settings(), "fehlende Datei: Vorgaben");

    unsigned char lut[256];
    brightness_table(50, lut);
    bool identity = true;
    for (int i = 0; i < 256; ++i) identity = identity && lut[i] == i;
    brightness_table(100, lut);
    check(identity && lut[128] > 128 && lut[0] == 0 && lut[255] == 255, "Helligkeit: 50 unverändert, 100 heller");
    check(volume_gain(0) == 0.0f && volume_gain(100) == 1.0f && volume_gain(50) == 0.25f, "Lautstärke quadratisch");
}

// Magie im Spielstand (Version 4): gespeichert, während ein Feuerball fliegt und der Gegner noch lebt; nach dem
// Laden trifft er im selben Takt mit demselben Schaden, Kugeln, Stufen und Zufall sind gleich.
SILVER_TEST_DATA(savegame_magic_in_flight) {
    GameData data(game_dir);
    auto prepare = [](GameSession& s, int32_t& enemy) {
        s.start_in("gno/boilarea", 0);
        s.magic().enemy_ai = false;
        s.magic().give_orb(0, 0);
        s.magic().equip(s.primary_actor()->handle, 0);
        s.tick();
        const Actor* d = s.primary_actor();
        Vec3 p = d->position + Vec3{500, 0, 0}, g;
        if (s.room().mesh.ground(p, g)) p = g;
        enemy = s.magic().spawn_enemy("fsgrunt", p);
        s.magic().cast(d->handle, false, enemy, Vec3());
    };
    GameSession a(data);
    int32_t enemy = 0;
    prepare(a, enemy);
    std::vector<uint8_t> state;
    for (int i = 0; i < 40 && state.empty(); ++i) {
        a.tick();
        if (!a.magic().projectiles().empty() && can_save(a)) state = save_session(a);
    }
    check(!state.empty(), "gespeichert, während das Geschoss fliegt");
    if (state.empty()) return;
    GameSession b(data);
    b.start_in("gno/goingdwn");
    load_session(b, {state.data(), state.size()});
    check(b.magic().projectiles().size() == a.magic().projectiles().size() && b.magic().has_orb(0),
          "nach dem Laden: Geschoss in der Luft, Kugel vorhanden");
    for (int i = 0; i < 60; ++i) a.tick(), b.tick();
    const Actor* ea = a.actor(enemy);
    const Actor* eb = b.actor(enemy);
    check(ea && eb && ea->hp == eb->hp && ea->hp < ea->hp_max, "gleicher Treffer am Gegner nach dem Laden");
    check(a.state_hash() == b.state_hash(), "gleicher Zustand 60 Takte nach dem Laden");
}

// Spielstand Version 5: mitten im Kampf speichern (ein Hieb läuft, Gegner verletzt, Gegner-KI greift an), in eine
// andere Session laden, mit denselben Befehlen weiterspielen: gleicher Ausgang (Lebenspunkte, Tote, Zustand).
SILVER_TEST_DATA(savegame_combat_midfight) {
    GameData data(game_dir);
    static constexpr int32_t kGrunt = 156;  // chartemp.sct "fsgrunt"
    auto prepare = [](GameSession& s) {
        s.start_in("gno/boilarea", 0);
        s.magic().enemy_ai = false;
        s.tick();
        const Actor* d = s.primary_actor();
        const float dz[2] = {260, -300};
        for (int k = 0; k < 2; ++k) {
            Vec3 p = d->position + Vec3{180, 0, dz[k]}, g;
            if (s.room().mesh.ground(p, g)) p = g;
            s.combat()->spawn_enemy(kGrunt, k, p, 180);
        }
    };
    // David schlägt alle 4 Takte den nächsten Gegner, wenn er frei ist (hängt nur vom Zustand ab).
    auto play = [](GameSession& s) {
        const Actor* d = s.primary_actor();
        const CombatSystem* cs = s.combat();
        if (!d || d->dead) return;
        const Fighter* f = cs->fighter(d->handle);
        const int32_t foe = cs->nearest_hostile(d->handle, 3000, 0);
        if (foe && f && f->phase == Phase::Idle && s.ticks() % 4 == 0)
            s.submit(Command::act(Command::Action::Slash, foe));
    };
    auto midfight = [](const GameSession& s) {
        bool swing = false, hurt = false;
        for (const auto& kv : s.actors()) {
            const Fighter* f = s.combat()->fighter(kv.first);
            if (f && (f->phase == Phase::Attack || f->phase == Phase::Hit)) swing = true;
            if (kv.second.enemy && kv.second.hp < kv.second.hp_max && !kv.second.dead) hurt = true;
        }
        return swing && hurt;
    };
    GameSession a(data);
    prepare(a);
    std::vector<uint8_t> state;
    for (int i = 0; i < 400 && state.empty(); ++i) {
        play(a);
        a.tick();
        if (midfight(a) && can_save(a)) state = save_session(a);
    }
    check(!state.empty(), fmt("gespeichert mitten im Kampf (Takt %.0f, ein Hieb oder Treffer läuft, Gegner verletzt)",
                              double(a.ticks())));
    if (state.empty()) return;
    GameSession b(data);
    b.start_in("gno/goingdwn");
    load_session(b, {state.data(), state.size()});
    check(a.state_hash() == b.state_hash(), "gleicher Zustand direkt nach dem Laden");
    int same = 0, n = 0;
    for (int i = 0; i < 600; ++i) {
        play(a), play(b);
        a.tick(), b.tick();
        ++n;
        same += a.state_hash() == b.state_hash();
    }
    // Ausgang: lebende Gegner und Summe der Lebenspunkte aller Figuren.
    auto summary = [](const GameSession& s, int& alive, int& hp) {
        alive = 0, hp = 0;
        for (const auto& kv : s.actors()) {
            alive += kv.second.enemy && !kv.second.dead ? 1 : 0;
            hp += kv.second.hp;
        }
    };
    int alive_a = 0, hp_a = 0, alive_b = 0, hp_b = 0;
    summary(a, alive_a, hp_a);
    summary(b, alive_b, hp_b);
    std::printf("     nach 600 Takten: lebende Gegner %d / %d, Lebenspunkte gesamt %d / %d\n", alive_a, alive_b, hp_a,
                hp_b);
    check(same == n, fmt("600 Takte nach dem Laden in jedem Takt gleicher Zustand (%.0f von %.0f)", same, n));
    check(alive_a < 2 && alive_a == alive_b && hp_a == hp_b, "gleicher Ausgang: Gegner gefallen, gleiche Lebenspunkte");
    const Fighter* fa = a.combat()->fighter(a.primary_actor()->handle);
    const Fighter* fb = b.combat()->fighter(b.primary_actor()->handle);
    check(fa && fb && fa->hits_dealt == fb->hits_dealt && fa->hits_taken == fb->hits_taken,
          fmt("Trefferzähler Davids gleich (%.0f ausgeteilt, %.0f eingesteckt)", fa ? fa->hits_dealt : -1,
              fa ? fa->hits_taken : -1));
}

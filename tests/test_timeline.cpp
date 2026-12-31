// Zeitquelle (re/timeline.h, game/game_audio.h, docs/module-ablauf.md): Ton und Logik stehen an derselben Stelle,
// nach dem Überspringen, dem Laden, dem Raumwechsel, im Spieltakt, bei stehender Logik und im Zeitraffer. Ohne
// Tongerät: ein Doppel, das je Stimme meldet, wie weit sie ist.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "audio/sound_output.h"
#include "check.h"
#include "game/dialog_runner.h"
#include "game/game_audio.h"
#include "game/game_session.h"
#include "game/savegame.h"
#include "re/timeline.h"
#include "ui/cursor.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

struct FakeOutput : SoundOutput {
    struct Voice {
        re::SoundHandle handle = 0;
        std::string path;
        int category = SoundCategory::Effects;
        bool loop = false;
        double position = 0;  // Sekunden gespielt
    };
    std::vector<Voice> voices;
    re::SoundHandle next = 1, music = 0;
    bool hold = false;

    re::SoundHandle play(const std::string& path, const re::SoundParams& p = {}) override {
        voices.push_back({next, path, p.category, p.loop, 0});
        return next++;
    }
    re::SoundHandle play_music(const std::string& name, float, bool) override {
        stop_music();
        re::SoundParams p;
        p.category = SoundCategory::Music;
        p.loop = true;
        return music = play("music:" + name, p);
    }
    void stop_music() override {
        if (music) stop(music);
        music = 0;
    }
    void stop(re::SoundHandle h) override {
        voices.erase(std::remove_if(voices.begin(), voices.end(), [h](const Voice& v) { return v.handle == h; }),
                     voices.end());
    }
    void set_volume(re::SoundHandle, float) override {}
    void stop_all() override { voices.clear(), music = 0; }
    void set_hold(bool h) override { hold = h; }

    void advance(double seconds) {
        for (Voice& v : voices)
            if (!hold || v.category == SoundCategory::Music) v.position += seconds;
    }
    const Voice* find(int category) const {
        for (const Voice& v : voices)
            if (v.category == category) return &v;
        return nullptr;
    }
    // Namen der Musik und der Schleifen (der dauerhafte Ton eines Raums), sortiert.
    std::vector<std::string> lasting() const {
        std::vector<std::string> out;
        for (const Voice& v : voices)
            if (v.loop) out.push_back(v.path);
        std::sort(out.begin(), out.end());
        return out;
    }
    double max_position() const {
        double m = 0;
        for (const Voice& v : voices) m = std::max(m, v.position);
        return m;
    }
};

constexpr double kTick = 1.0 / kTicksPerSecond;

// Ein Takt mit mitlaufendem Ausgang, wie bei Tempo 1.
void step(GameSession& s, FakeOutput& out) {
    s.tick();
    out.advance(kTick);
}

// Bis eine gesprochene Zeile läuft.
bool until_speech(GameSession& s, FakeOutput& out, int max = 600) {
    for (int i = 0; i < max; ++i) {
        if (s.dialog().phase() == DialogPhase::Line && s.dialog().speech_ticks() > 0 && out.find(SoundCategory::Speech))
            return true;
        step(s, out);
    }
    return false;
}

// Abstand zwischen Sprache im Ausgang und der Zeile der Logik in Takten.
double speech_error(const GameSession& s, const FakeOutput& out) {
    const FakeOutput::Voice* v = out.find(SoundCategory::Speech);
    if (!v) return 1e9;
    return std::fabs(v->position * kTicksPerSecond - double(s.ticks() - s.dialog().line_start()));
}

GameSession::Sinks with(GameAudio& a) {
    GameSession::Sinks s;
    s.audio = &a;
    return s;
}

// Künstliches mouse.spr: 4 leere Bilder, eine Animation 0 1 2 3 in Schleife, Verzögerung 12 (assets/sprite_sheet.h).
std::vector<uint8_t> four_frame_cursor() {
    const int32_t words[] = {0, 0,  0, 4, 0, 1, 0,               // Kopf: Größe - 4, ..., 4 Bilder, 1 Animation
                             0, 1,  1, 0, 0, 0, 1, 1, 0, 0,      // je Bild: Datengröße, Breite, Höhe, links, oben
                             0, 1,  1, 0, 0, 0, 1, 1, 0, 0,      //
                             0,                                  // je Animation ein unbekanntes Wort
                             4, 12, 6, 0, 0, 0, 1, 2, 3, -1, 5,  // Bildzahl, Verzögerung, Indexzahl, ?, ?, Programm
                             0, 0,  0, 0};                       // Bilddaten, alle leer
    std::vector<uint8_t> out;
    for (int32_t w : words)
        for (int shift = 0; shift < 32; shift += 8) out.push_back(uint8_t(uint32_t(w) >> shift));
    const uint32_t size = uint32_t(out.size() - 4);
    for (int i = 0; i < 4; ++i) out[size_t(i)] = uint8_t(size >> (8 * i));
    return out;
}

}  // namespace

SILVER_TEST(timeline_ticks) {
    re::Timeline t(kTicksPerSecond, 10);
    int jumps = 0;
    t.on_jump([&](const re::Timeline&) { ++jumps; });
    int due = 0;
    for (int frame = 0; frame < 100; ++frame) {  // eine Sekunde in Bildern zu 10 ms
        const int n = t.due(0.01);
        for (int i = 0; i < n; ++i) t.step();
        due += n;
    }
    check(due == 30 && t.tick() == 30 && std::fabs(t.seconds() - 1.0) < 1e-9,
          "30 Takte je Sekunde, unabhängig vom Bild");
    check(t.due(2.0) == 10, "nach einer Pause höchstens 10 Takte nachholen");
    t.due(0.02);
    t.jump(t.tick());
    check(jumps == 1 && t.due(0.02) == 0, "Sprung: angesammelte Zeit verfällt, wer mitläuft erfährt es");
}

// (b beim Spieltakt, a nach dem Überspringen) und bei stehender Logik: die Sprache steht, wo die Zeile steht.
SILVER_TEST_DATA(timeline_speech_follows_ticks) {
    GameData data(game_dir);
    FakeOutput out;
    GameAudio audio(out, data);
    GameSession s(data, with(audio));
    s.start_in("verdante/davhouse");
    check(until_speech(s, out), "davhouse act1: gesprochene Zeile im Ausgang");
    for (int i = 0; i < 20; ++i) step(s, out);
    check(speech_error(s, out) <= 1.0, "im Spieltakt: Sprache an der Stelle der Zeile");

    // Logik steht (Menü, Karte): die Sprache hält an, die Musik läuft weiter.
    const double before = out.find(SoundCategory::Speech)->position;
    const double music_before = out.find(SoundCategory::Music) ? out.find(SoundCategory::Music)->position : 0;
    audio.set_running(false);
    out.advance(3.0);
    audio.set_running(true);
    check(out.find(SoundCategory::Speech)->position == before && speech_error(s, out) <= 1.0,
          "Menü 3 s: Sprache hält mit der Logik an");
    check(out.find(SoundCategory::Music) && out.find(SoundCategory::Music)->position > music_before + 2.9,
          "die Musik läuft im Menü weiter");

    // Zeile überspringen: die alte Stimme endet, die nächste beginnt mit ihrer Zeile.
    const re::SoundHandle old = out.find(SoundCategory::Speech)->handle;
    const uint32_t serial = s.dialog().serial();
    s.submit(Command::simple(Command::Kind::DialogNext));
    step(s, out);
    check(s.dialog().serial() != serial, "Zeile übersprungen");
    bool gone = true;
    for (const FakeOutput::Voice& v : out.voices) gone = gone && v.handle != old;
    check(gone, "die übersprungene Sprache ist beendet");
    if (until_speech(s, out)) check(speech_error(s, out) <= 1.0, "nächste Zeile: Ton und Logik an derselben Stelle");
}

// (b) nach dem Laden und (c) nach einem Raumwechsel: nur Musik und Schleifen des Raums, von vorn.
SILVER_TEST_DATA(timeline_load_and_room_change) {
    GameData data(game_dir);
    FakeOutput out;
    std::vector<uint8_t> state;
    std::vector<std::string> room_sound;
    {
        GameAudio audio(out, data);
        GameSession s(data, with(audio));
        s.start_in("gno/boilarea");
        for (int i = 0; i < 60; ++i) step(s, out);
        room_sound = out.lasting();
        check(!room_sound.empty(),
              "gno/boilarea: Musik oder Raumgeräusche laufen (" + std::to_string(room_sound.size()) + ")");
        check(can_save(s), "Speichern möglich");
        state = save_session(s);
        s.debug_goto("verdante/davhouse");
        check(until_speech(s, out), "danach in davhouse mit Sprache weiter");
    }
    // Laden wie die Ansicht: Ausgang anhalten, neue Session laden.
    out.stop_all();
    GameAudio audio(out, data);
    GameSession s(data, with(audio));
    load_session(s, {state.data(), state.size()});
    check(out.lasting() == room_sound, "nach dem Laden: Musik und Schleifen des gespeicherten Raums");
    check(!out.find(SoundCategory::Speech) && out.max_position() == 0, "keine alte Sprache, alles beginnt jetzt");

    for (int i = 0; i < 90; ++i) step(s, out);
    std::vector<re::SoundHandle> old;
    for (const FakeOutput::Voice& v : out.voices)
        if (v.category != SoundCategory::Music) old.push_back(v.handle);
    s.debug_goto("verdante/davhouse");
    bool stopped = true;
    for (const FakeOutput::Voice& v : out.voices)
        stopped = stopped && std::find(old.begin(), old.end(), v.handle) == old.end();
    check(stopped, "Raumwechsel: die " + std::to_string(old.size()) + " Geräusche des alten Raums sind beendet");
    check(out.find(SoundCategory::Music) && out.find(SoundCategory::Music)->path == "music:" + s.music(),
          "Musik wie im neuen Raum (" + s.music() + ")");
}

// (e) Zeitraffer: stumm, danach Musik und Schleifen wieder da, nichts aufgestaut.
SILVER_TEST_DATA(timeline_fast_forward) {
    GameData data(game_dir);
    FakeOutput out;
    GameAudio audio(out, data);
    GameSession s(data, with(audio));
    s.start_in("gno/boilarea");
    for (int i = 0; i < 30; ++i) step(s, out);
    const std::vector<std::string> boiler = out.lasting();
    audio.set_speed(8);
    check(out.voices.empty(), "Zeitraffer: Ton aus");
    for (int i = 0; i < 300; ++i) s.tick();
    s.debug_goto("verdante/davhouse");
    for (int i = 0; i < 300; ++i) s.tick();
    check(out.voices.empty(), "600 Takte und ein Raumwechsel im Zeitraffer: keine Stimme");
    audio.set_speed(1);
    check(out.find(SoundCategory::Music) && out.find(SoundCategory::Music)->path == "music:" + s.music() &&
              !out.find(SoundCategory::Speech) && out.max_position() == 0,
          "danach: Musik des jetzigen Raums, keine aufgestaute Sprache");
    for (const std::string& path : out.lasting())
        check(path.rfind("music:", 0) == 0 || std::find(boiler.begin(), boiler.end(), path) == boiler.end(),
              "keine Schleife aus dem verlassenen Raum: " + path);
}

// Der animierte Mauszeiger steht an der Stelle der Zeitquelle, egal seit wann und wie oft er gezeichnet wurde.
SILVER_TEST(timeline_mouse_cursor) {
    const ui::SpriteSet mouse(four_frame_cursor(), "test");
    re::Timeline clock(kTicksPerSecond);
    ui::MouseCursor every(mouse), late(mouse);
    every.set_kind(ui::MouseCursor::Animated);
    std::set<int> seen;
    for (int i = 0; i < 210; ++i) {  // 7 s, `every` nach jedem Takt gezeichnet
        clock.step();
        every.update(clock.seconds());
        seen.insert(every.frame());
    }
    late.set_kind(ui::MouseCursor::Animated);  // wie kopflos: erstmals gezeichnet bei der Aufnahme
    late.update(clock.seconds());
    check(seen.size() == 4 && late.frame() == every.frame(), "spät zum ersten Mal gezeichnet: dasselbe Bild");
    every.set_kind(ui::MouseCursor::Arrow);
    every.update(clock.seconds());
    every.set_kind(ui::MouseCursor::Animated);
    every.update(clock.seconds());
    check(every.frame() == 3, "ein Wechsel des Zeigers setzt die Animation nicht zurück (7 s: Bild 3)");
    clock.jump(15);  // Laden: 0,5 s sind 30 Takte zu 1/60 s, also Bild 2
    every.update(clock.seconds());
    late.update(clock.seconds());
    check(every.frame() == 2 && late.frame() == 2, "nach einem Sprung zurück: Bild zur neuen Zeit");
}

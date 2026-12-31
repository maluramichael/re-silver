#pragma once
#include <cstdint>
#include <map>
#include <string>

#include "audio/sound_output.h"
#include "audio/sound_table.h"
#include "game/sinks.h"

namespace silver {
class GameData;
}

namespace silver::game {

// Spielton: AudioSink der Session über einen Tonausgang und die Tontabelle aus sfxdefs.sct (docs/module-ton.md).
//
// Der Ton hat keine eigene Zeit (docs/module-ablauf.md, Zeitquelle). Alles wird von der Logik zu ihrem Takt
// angestoßen; die zwei Fälle, in denen Ausgang und Logik auseinanderliefen, stehen hier:
//   - Die Logik steht (Menü, Weltkarte, Film): set_running(false) hält Effekte und Sprache an ihrer Stelle.
//   - Zeitraffer: ab Tempo 2 ist der Ton stumm. Zurück auf Tempo 1 spielen Musik und Schleifen wieder, einmalige Töne
//     und Sprache aus dem Zeitraffer werden nicht nachgeholt.
// Bei einem neuen Zustand (neues Spiel, Laden) hält die Ansicht erst den Ausgang an (SoundOutput::stop_all), danach
// stößt die Session Musik und Schleifen selbst neu an (load_session, Skript 0).
class GameAudio : public AudioSink {
public:
    GameAudio(SoundOutput& out, const GameData& data);

    void set_speed(int speed);
    void set_running(bool running);

    void play_file(int32_t handle, const std::string& name, bool has_pos, const Vec3& pos) override;
    void play_sound(int32_t handle, int32_t set, int32_t number, bool loop, bool has_pos, const Vec3& pos) override;
    void stop_sound(int32_t handle) override;
    void set_volume(int32_t handle, int32_t volume) override;
    void play_music(const std::string& name) override;
    void play_speech(int32_t handle, const std::string& path) override;
    void stop_room_sounds() override;
    void play_named(const std::string& name, bool has_pos, const Vec3& pos) override;

private:
    void start(int32_t handle, const std::string& path, const re::SoundParams& p);
    void start_entry(int32_t handle, int32_t set, int32_t number, bool loop);

    SoundOutput& out_;
    const GameData& data_;
    SoundTable table_;
    std::map<int32_t, re::SoundHandle> handles_;  // Kennung der Logik -> Stimme
    struct Loop {
        int32_t set = 0, number = 0;
    };
    std::map<int32_t, Loop> loops_;  // laufende Schleifen und die Musik, für das Ende des Zeitraffers
    std::string music_;
    bool muted_ = false;
};

}  // namespace silver::game

#pragma once
// The game's sound: files, cache, streaming and music on top of the mixer. The output itself is re::AudioOutput from
// anvil (DirectSound on Windows, SDL2 elsewhere); its thread pulls the samples from the mixer.
//
// Without a sound card or in the background mode nothing breaks: the output pulls on at the pace of the clock and
// drops the samples, so sounds still end and playing() reports the same as with output.
#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "audio/mixer.h"
#include "audio/sound_output.h"
#include "re/audio_output.h"
#include "re/lock.h"

namespace silver {

class GameData;

// Offline (recording in app/showcase.cpp, tests): no output and no thread, only the caller pulls from the mixer.
// A thread would take samples away from it.
enum class AudioTarget : uint8_t { Device, Offline };

class AudioDevice : public SoundOutput {
public:
    // Dateien ab dieser Größe werden gestreamt statt ganz dekodiert (sound/: 54 Dateien ab 256 KB, Musik und
    // Sprache gehen immer über den Stream).
    static constexpr size_t kStreamBytes = 256 * 1024;

    // Never throws for missing hardware. Plays on while the game is not in front.
    explicit AudioDevice(const GameData& data, uint32_t rate = Mixer::kDefaultRate,
                         AudioTarget target = AudioTarget::Device);
    ~AudioDevice();
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    // false: keine Ausgabe (still), alles andere funktioniert weiter.
    bool has_output() const { return out_ && out_->has_output(); }

    // Spielt eine WAV, Pfad relativ zu <spiel>/silver: "sound/hoot.wav", "levels/gno/entrance/proobv7.wav"
    // (Groß/klein egal). Kurze Effekte werden einmal dekodiert und zwischengespeichert, Musik, Sprache und
    // große Dateien gestreamt. Fehlt die Datei oder ist sie unlesbar: Meldung ins Log (einmal je Pfad), Rückgabe 0.
    SoundHandle play(const std::string& rel_path, const SoundParams& params = {}) override;
    // Musik: beendet die laufende Musik und spielt sound/<name>.wav in Schleife (Name wie in play_bgm der
    // Skripte, z. B. "VERDANTE", "rainpt1"; mit oder ohne .wav). Gibt es zu "...1" ein "...2", läuft der erste
    // Teil einmal und der zweite in Schleife (music_loop_file, vermutet). Leerer Name: nur beenden.
    SoundHandle play_music(const std::string& name, float volume = 1.0f, bool loop = true) override;
    void stop_music() override;
    SoundHandle music() const { return music_; }

    void stop(SoundHandle h) override { mixer_.stop(h); }
    void stop_all() override { mixer_.stop_all(); }
    void set_hold(bool hold) override { mixer_.set_hold(hold); }
    bool playing(SoundHandle h) { return mixer_.playing(h); }
    void set_volume(SoundHandle h, float volume) override { mixer_.set_volume(h, volume); }
    void set_pan(SoundHandle h, float pan) { mixer_.set_pan(h, pan); }
    void set_master_volume(float v) { mixer_.set_master_volume(v); }
    void set_category_volume(SoundCategory c, float v) { mixer_.set_category_volume(c, v); }

    // Dekodierte WAV aus dem Zwischenspeicher (einmal je Pfad), nullptr wenn sie fehlt.
    std::shared_ptr<const re::SoundClip> clip(const std::string& rel_path);
    Mixer& mixer() { return mixer_; }

    // Wie weit das Gemischte dem Hörbaren ungefähr voraus ist (Vorlauf des Ringpuffers), 0 ohne Ausgabe. Für die
    // Filmuhr (engine/video/video_audio.h): gespielt ist, was der Mischer verarbeitet hat, minus diesen Vorlauf.
    double latency_seconds() const { return out_ ? out_->latency_seconds() : 0.0; }

private:
    void report_once(const std::string& key, const char* what);

    const GameData& data_;
    Mixer mixer_;
    re::Lock cache_lock_;
    std::map<std::string, std::shared_ptr<const re::SoundClip>> cache_;  // nullptr = fehlt (schon gemeldet)
    std::map<std::string, bool> reported_;
    SoundHandle music_ = 0;
    std::unique_ptr<re::AudioOutput> out_;  // last member: it goes first, its thread calls the mixer
};

}  // namespace silver

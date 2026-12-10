#pragma once
// Tonausgabe über DirectSound 8 (dsound.dll, auf XP SP3 immer vorhanden). Ein Ringpuffer von 500 ms, den ein
// eigener Faden alle 10 ms rund 120 ms vor dem Abspielzeiger aus dem Mischer füllt. Übernommen aus re-gruntz
// engine/audio/audio_device (derselbe Autor), angepasst an die Dateien von Silver (lose WAV unter silver/
// statt Archiv, Streaming langer Dateien, Kategorien, Musik).
//
// Ohne Soundkarte (oder wenn DirectSound fehlschlägt) bricht nichts ab: das Gerät läuft still weiter, der Faden
// mischt dann in einen Wegwerfpuffer im Takt der Uhr, damit Töne trotzdem enden und playing() dasselbe meldet
// wie mit Ausgabe.
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "audio/lock.h"
#include "audio/mixer.h"
#include "audio/sound_output.h"
#include "platform/os.h"

#ifdef _WIN32
#include "audio/com_ptr.h"

struct IDirectSound8;
struct IDirectSoundBuffer;
#else
namespace re::sdl {
class AudioOutput;
}
#endif

namespace silver {

class GameData;

// Offline (Aufnahme, app/showcase_record.h): keine Ausgabe und kein Faden, den Mischer zieht allein der Aufrufer,
// sonst nähme der Faden ihm Tonproben weg.
enum class AudioOutput : uint8_t { Device, Offline };

class AudioDevice : public SoundOutput {
public:
    // Dateien ab dieser Größe werden gestreamt statt ganz dekodiert (sound/: 54 Dateien ab 256 KB, Musik und
    // Sprache gehen immer über den Stream).
    static constexpr size_t kStreamBytes = 256 * 1024;

    // `window`: Fenster für SetCooperativeLevel (nullptr: Desktop). Der Puffer spielt mit DSBCAPS_GLOBALFOCUS
    // auch ohne Fokus. Wirft nie wegen fehlender Hardware.
    AudioDevice(HWND window, const GameData& data, uint32_t rate = Mixer::kDefaultRate,
                AudioOutput output = AudioOutput::Device);
    ~AudioDevice();
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    // false: keine Ausgabe (still), alles andere funktioniert weiter.
    bool has_output() const { return output_; }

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
    std::shared_ptr<const SoundClip> clip(const std::string& rel_path);
    Mixer& mixer() { return mixer_; }

    // Wie weit das Gemischte dem Hörbaren ungefähr voraus ist (Vorlauf des Ringpuffers), 0 ohne Ausgabe. Für die
    // Filmuhr (engine/video/video_audio.h): gespielt ist, was der Mischer verarbeitet hat, minus diesen Vorlauf.
    double latency_seconds() const;

    // Für Diagnose.
#ifdef _WIN32
    uint64_t frames_written() const { return frames_written_; }
#else
    uint64_t frames_written() const;
#endif
    uint32_t underruns() const { return underruns_; }

private:
#ifdef _WIN32
    void open_direct_sound(HWND window);
    void start_thread();
    static unsigned __stdcall thread_main(void* self);
    void run();
    void service();
    void service_silent();
    void fill(uint32_t offset, uint32_t bytes);
#endif
    void report_once(const std::string& key, const char* what);

    const GameData& data_;
    Mixer mixer_;
    CriticalSection cache_lock_;
    std::map<std::string, std::shared_ptr<const SoundClip>> cache_;  // nullptr = fehlt (schon gemeldet)
    std::map<std::string, bool> reported_;
    SoundHandle music_ = 0;

#ifdef _WIN32
    ComPtr<IDirectSound8> ds_;
    ComPtr<IDirectSoundBuffer> primary_;
    ComPtr<IDirectSoundBuffer> buffer_;
    uint32_t buffer_bytes_ = 0;
    uint32_t ahead_bytes_ = 0;
    uint32_t write_pos_ = 0;

    HANDLE stop_event_ = nullptr;
    HANDLE thread_ = nullptr;
    LARGE_INTEGER silent_start_ = {}, qpc_freq_ = {};
    uint64_t silent_frames_ = 0;
#else
    // anvil::sdl: das Gerät zieht aus dem Mischer; ohne Gerät mischt es im Takt der Uhr weiter (audio_device_sdl.cpp).
    std::unique_ptr<re::sdl::AudioOutput> out_;
#endif
    std::atomic<bool> output_{false};
#ifdef _WIN32
    std::atomic<uint64_t> frames_written_{0};
#endif
    std::atomic<uint32_t> underruns_{0};
};

}  // namespace silver

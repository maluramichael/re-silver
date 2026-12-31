#pragma once
// Software-Mischer: viele gleichzeitige Töne (Geräusche, Sprache, Musik), jeder mit Lautstärke, Panorama,
// Schleife und eigener Abtastrate, gemischt zu 16-Bit-Stereo in der Ausgaberate. Kurze Töne liegen fertig
// dekodiert vor (SoundClip), lange werden beim Mischen aus der Datei dekodiert (WaveStream). Jede Stimme gehört
// zu einer Kategorie mit eigener Lautstärke. Kennt kein DirectSound: Tests mischen ohne Gerät in einen Puffer,
// AudioDevice pumpt denselben Mischer in den DirectSound-Puffer. Alle öffentlichen Aufrufe sind fadensicher.
// Aufbau übernommen aus re-gruntz engine/audio/mixer (derselbe Autor), erweitert um Streaming und Kategorien.
// Wie das Original mischt, ist nicht untersucht und wird nicht nachgebaut.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/pcm_feed.h"
#include "re/lock.h"
#include "re/wave.h"

namespace re {
class MappedFile;
}  // namespace re

namespace silver {

using re::MappedFile;

// Kennung eines laufenden Tons. 0 heißt "kein Ton" (z. B. Datei fehlt). Kennungen werden nicht wiederverwendet.
using SoundHandle = uint32_t;

// Film: Ton der Zwischensequenzen (engine/video/video_audio.h), eigene Lautstärke wie im Optionsmenü üblich.
enum class SoundCategory : uint8_t { Effects = 0, Speech = 1, Music = 2, Film = 3 };
constexpr size_t kSoundCategories = 4;

struct SoundParams {
    SoundCategory category = SoundCategory::Effects;
    float volume = 1.0f;  // 0..1, darüber verstärkt (das Ergebnis wird begrenzt)
    float pan = 0.0f;     // -1 links .. 0 Mitte .. 1 rechts (Lage im Raum)
    bool loop = false;    // im Kreis spielen, bis stop() kommt
};

// Lange WAV, die beim Mischen fortlaufend dekodiert wird. Besitzt die Bytes (eingeblendete Datei oder Kopie).
class WaveStream {
public:
    explicit WaveStream(std::shared_ptr<const MappedFile> file);
    explicit WaveStream(std::vector<uint8_t> bytes);
    re::WaveDecoder& decoder() { return *decoder_; }

private:
    std::shared_ptr<const MappedFile> file_;
    std::vector<uint8_t> bytes_;
    std::unique_ptr<re::WaveDecoder> decoder_;
};

class Mixer {
public:
    // 44100 Hz: Abtastrate der meisten WAVs (2.185 von 3.231, darunter alle Musik und 2.108 der 2.199 Raum-WAV), die
    // übrigen (22050, 11025 Hz) werden linear hochgerechnet.
    static constexpr uint32_t kDefaultRate = 44100;
    // Höchstzahl gleichzeitiger Töne; wird sie erreicht, weicht der älteste Effekt ohne Schleife.
    static constexpr size_t kMaxVoices = 48;
    // Abtastpunkte, die eine gestreamte Stimme auf einmal dekodiert.
    static constexpr size_t kStreamChunk = 4096;

    explicit Mixer(uint32_t rate = kDefaultRate);
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    uint32_t rate() const { return rate_; }

    SoundHandle play(std::shared_ptr<const re::SoundClip> clip, const SoundParams& params = {});
    SoundHandle play(std::unique_ptr<WaveStream> stream, const SoundParams& params = {});
    // Erst `intro` einmal, dann nahtlos `then` (mit params.loop in Schleife), unter derselben Kennung. Für Musik
    // aus zwei Teilen (sound/rainpt1.wav, dann sound/rainpt2.wav; Zuordnung vermutet, docs/module-ton.md).
    SoundHandle play(std::unique_ptr<WaveStream> intro, std::unique_ptr<WaveStream> then, const SoundParams& params);
    // Ton, den ein anderer Faden nachschiebt (Filmton). Die Stimme läuft, bis die Quelle geschlossen und leer ist;
    // ist sie leer, aber offen, bleibt die Stimme stumm stehen (Aussetzer, feed->underruns()). params.loop gilt nicht.
    SoundHandle play(std::shared_ptr<PcmFeed> feed, const SoundParams& params);
    void stop(SoundHandle h);
    void stop_all();
    void stop_category(SoundCategory c);
    // Hält Effekte und Sprache an ihrer Stelle an (die Spiellogik steht: Menü, Karte); Musik und Film laufen weiter.
    void set_hold(bool hold);
    void set_volume(SoundHandle h, float volume);
    void set_pan(SoundHandle h, float pan);
    // true, solange der Ton läuft (endet von selbst, wenn er ohne Schleife ausgespielt ist).
    bool playing(SoundHandle h);
    size_t voice_count();
    void set_master_volume(float v);
    void set_category_volume(SoundCategory c, float v);
    float category_volume(SoundCategory c);

    // Aufnahme über 1x: mehrere Takte fallen in ein Videobild, derselbe Effekt beginnt darin nur einmal.
    void set_once_per_frame(bool once) { once_per_frame_ = once; }
    void next_frame() { started_.clear(); }
    // Mischt `frames` Zeitpunkte 16-Bit-Stereo (verschränkt L R) nach out und rückt alle Töne vor.
    void render(int16_t* out, size_t frames);
    // Zahl der Ausgabewerte, die bisher auf den 16-Bit-Bereich begrenzt werden mussten.
    uint64_t clipped() const { return clipped_; }

private:
    struct Voice {
        SoundHandle handle = 0;
        SoundCategory category = SoundCategory::Effects;
        std::shared_ptr<const re::SoundClip> clip;
        std::unique_ptr<WaveStream> stream;
        std::unique_ptr<WaveStream> next;  // folgt, wenn stream zu Ende ist
        std::shared_ptr<PcmFeed> feed;     // nachgeschobener Ton (Film)
        bool next_loop = false;
        uint16_t channels = 1;
        uint64_t frames = 0;          // Länge in Eingabe-Abtastpunkten
        int16_t first[2] = {};        // erster Abtastpunkt (Nachbar am Schleifenende)
        std::vector<int16_t> buffer;  // Stream: dekodiertes Fenster
        const int16_t* window = nullptr;
        uint64_t window_first = 0;  // erster Abtastpunkt im Fenster
        size_t window_count = 0;    // Abtastpunkte im Fenster
        uint64_t pos = 0;           // Leseposition in Eingabe-Abtastpunkten, Festkomma 32.32
        uint64_t step = 0;          // Vorschub je Ausgabe-Zeitpunkt, Festkomma 32.32
        float volume = 1, pan = 0;
        bool loop = false;
    };
    SoundHandle add(Voice v, const SoundParams& params, uint32_t rate);
    Voice* find(SoundHandle h);
    // Stream an den Anfang setzen und das erste Fenster dekodieren.
    void start_stream(Voice& v, std::unique_ptr<WaveStream> stream);
    // Stream: Fenster so laden, dass es bei Abtastpunkt a beginnt.
    static void refill(Voice& v, uint64_t a);
    // Addiert die Stimme in mix_; false, wenn sie zu Ende ist.
    bool mix_voice(Voice& v, size_t frames);
    bool mix_feed(Voice& v, size_t frames);

    uint32_t rate_;
    float master_ = 1.0f;
    bool hold_ = false;
    bool once_per_frame_ = false;
    std::vector<const re::SoundClip*> started_;  // in diesem Videobild begonnene Effekte
    float category_volume_[kSoundCategories] = {1.0f, 1.0f, 1.0f, 1.0f};
    SoundHandle next_handle_ = 1;
    re::Lock lock_;
    std::vector<Voice> voices_;
    std::vector<float> mix_;
    uint64_t clipped_ = 0;
};

}  // namespace silver

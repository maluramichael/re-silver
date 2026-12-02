#pragma once
// Tonquelle, in die ein anderer Faden laufend PCM nachschiebt: der Ton der Filme (engine/video, Smacker und AVI)
// kommt nicht aus einer WAV-Datei, sondern Block für Block aus dem Filmdekoder. Der Mischer zieht daraus wie aus
// einem Stream (Mixer::play(std::shared_ptr<PcmFeed>, ...)) und meldet zurück, wie weit er gespielt hat; daran
// richtet sich die Filmuhr aus (engine/video/video_audio.h). Fadensicher.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "audio/lock.h"

namespace silver {

class PcmFeed {
public:
    PcmFeed(uint32_t rate, uint16_t channels);
    PcmFeed(const PcmFeed&) = delete;
    PcmFeed& operator=(const PcmFeed&) = delete;

    uint32_t rate() const { return rate_; }
    uint16_t channels() const { return channels_; }

    // Hängt frames Abtastpunkte an (16 Bit verschränkt, channels Werte je Punkt).
    void push(const int16_t* samples, size_t frames);
    // Keine weiteren Daten: die Stimme endet, sobald alles gespielt ist.
    void close();
    bool closed() const;

    uint64_t frames_pushed() const;
    // Lage des Mischers in Abtastpunkten dieser Quelle (was er schon in die Ausgabe gemischt hat).
    uint64_t frames_played() const;
    // Noch nicht vom Mischer abgeholte Abtastpunkte.
    size_t queued() const;
    // Mischaufrufe, in denen die Quelle leer war, obwohl sie nicht geschlossen ist (Aussetzer).
    uint32_t underruns() const;
    // Geschlossen und ganz gespielt.
    bool drained() const;

    // Für den Mischer: holt bis zu frames Abtastpunkte ab, liefert die Zahl.
    size_t pull(int16_t* out, size_t frames);
    void set_played(uint64_t frames);
    void add_underrun();

private:
    const uint32_t rate_;
    const uint16_t channels_;
    mutable CriticalSection lock_;
    std::vector<int16_t> data_;  // ab read_ noch nicht abgeholt
    size_t read_ = 0;            // in Werten (nicht Abtastpunkten)
    uint64_t pushed_ = 0, played_ = 0;
    uint32_t underruns_ = 0;
    bool closed_ = false;
};

}  // namespace silver

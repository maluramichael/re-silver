#pragma once
#include <cstdint>
#include <memory>

#include "re/mixer.h"
#include "re/pcm_feed.h"
#include "video/pcm.h"

namespace silver {

// Brücke vom Filmton zum Mischer und Filmuhr. Die Dekoder liefern PCM-Blöcke (video/pcm.h: Smacker über
// set_audio_callback, AVI über AviAudioDecoder::next); die Brücke kopiert sie in eine re::PcmFeed (re/pcm_feed.h),
// die als eine Stimme der Kategorie Film im Mischer läuft. Die Filmuhr folgt dem Ton: gespielt ist, was der
// Mischer schon verarbeitet hat, abzüglich des Vorlaufs des Ausgabepuffers. Ohne Ton (kein Block gekommen) oder
// nach dem Tonende läuft sie mit der Wanduhr weiter, ohne zu springen. Kennt kein Gerät: Tests mischen mit einem
// Mixer in einen Puffer, silver.exe nimmt AudioDevice::mixer() und AudioDevice::latency_seconds().
class VideoAudio {
public:
    // track: nur diese Tonspur (Smacker 0 bis 6, AVI Nummer des Tonstroms); -1 nimmt die Spur des ersten Blocks.
    explicit VideoAudio(re::Mixer& mixer, double latency_seconds = 0.0, int track = -1, float volume = 1.0f);
    ~VideoAudio();  // beendet die Stimme
    VideoAudio(const VideoAudio&) = delete;
    VideoAudio& operator=(const VideoAudio&) = delete;

    // Rückruf für die Dekoder. Der erste Block legt Rate und Kanäle fest und startet die Stimme; Blöcke anderer
    // Spuren oder mit anderem Format werden verworfen (gezählt in dropped_blocks()).
    void push(const PcmBlock& b);
    PcmCallback callback() {
        return [this](const PcmBlock& b) { push(b); };
    }
    // Der Film hat keinen weiteren Ton: die Stimme endet nach dem letzten Wert, die Uhr läuft danach frei.
    void finish();

    // Filmzeit in Sekunden zur Wanduhr wall (Sekunden seit Filmstart). Steigt nie ab.
    double clock(double wall);
    // Sekunden Ton, die schon übergeben sind (Vorlauf des Dekodierens messen).
    double pushed_seconds() const;
    // Sekunden Ton, die der Mischer verarbeitet hat (ohne Abzug des Vorlaufs).
    double played_seconds() const;
    bool has_audio() const { return feed_ != nullptr; }
    uint32_t underruns() const;
    uint32_t dropped_blocks() const { return dropped_; }
    re::SoundHandle handle() const { return handle_; }

private:
    re::Mixer& mixer_;
    double latency_;
    int track_;
    float volume_;
    std::shared_ptr<re::PcmFeed> feed_;
    re::SoundHandle handle_ = 0;
    bool finished_ = false;
    bool ended_ = false;   // Stimme vorbei, Endlage übernommen
    double offset_ = 0.0;  // Filmzeit minus Wanduhr beim letzten Ablesen des Tons
    double last_ = 0.0;    // zuletzt gelieferte Filmzeit
    uint32_t dropped_ = 0;
};

}  // namespace silver

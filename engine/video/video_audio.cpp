#include "video/video_audio.h"

#include <algorithm>

#include "audio/sound_category.h"

namespace silver {

VideoAudio::VideoAudio(re::Mixer& mixer, double latency_seconds, int track, float volume)
    : mixer_(mixer), latency_(latency_seconds), track_(track), volume_(volume) {}

VideoAudio::~VideoAudio() {
    if (handle_) mixer_.stop(handle_);
}

void VideoAudio::push(const PcmBlock& b) {
    if (finished_ || b.frames == 0 || b.channels < 1 || b.channels > 2 || b.sample_rate == 0) return;
    if (track_ < 0) track_ = b.track;
    if (b.track != track_) {
        ++dropped_;
        return;
    }
    if (!feed_) {
        feed_ = std::make_shared<re::PcmFeed>(b.sample_rate, uint16_t(b.channels));
        feed_->push(b.samples, b.frames);  // erst füllen, dann starten: kein Aussetzer am Anfang
        re::SoundParams p;
        p.category = SoundCategory::Film;
        p.volume = volume_;
        handle_ = mixer_.play(feed_, p);
        return;
    }
    if (b.sample_rate != feed_->rate() || b.channels != feed_->channels()) {
        ++dropped_;
        return;
    }
    feed_->push(b.samples, b.frames);
}

void VideoAudio::finish() {
    finished_ = true;
    if (feed_) feed_->close();
}

double VideoAudio::clock(double wall) {
    double t = wall + offset_;
    if (feed_) {
        // Stimme beendet (ausgespielt oder von außen gestoppt): Uhr läuft ab der letzten Tonlage frei weiter.
        const bool running = handle_ && mixer_.playing(handle_) && !feed_->drained();
        if (running || !ended_) {
            t = (std::max)(0.0, double(feed_->frames_played()) / feed_->rate() - latency_);
            offset_ = t - wall;
            ended_ = !running;  // einmal die Endlage übernehmen, danach frei
        }
    }
    last_ = (std::max)(last_, t);
    return last_;
}

double VideoAudio::pushed_seconds() const {
    return feed_ ? double(feed_->frames_pushed()) / feed_->rate() : 0.0;
}

double VideoAudio::played_seconds() const {
    return feed_ ? double(feed_->frames_played()) / feed_->rate() : 0.0;
}

uint32_t VideoAudio::underruns() const {
    return feed_ ? feed_->underruns() : 0;
}

}  // namespace silver

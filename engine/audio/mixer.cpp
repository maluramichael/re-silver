#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/file.h"

namespace silver {

WaveStream::WaveStream(std::shared_ptr<const MappedFile> file) : file_(std::move(file)) {
    decoder_.reset(new re::WaveDecoder(re::WaveInfo::parse(file_->view())));
}

WaveStream::WaveStream(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {
    decoder_.reset(new re::WaveDecoder(re::WaveInfo::parse({bytes_.data(), bytes_.size()})));
}

Mixer::Mixer(uint32_t rate) : rate_(rate ? rate : kDefaultRate) {}

Mixer::Voice* Mixer::find(SoundHandle h) {
    for (Voice& v : voices_)
        if (v.handle == h) return &v;
    return nullptr;
}

SoundHandle Mixer::play(std::shared_ptr<const re::SoundClip> clip, const SoundParams& params) {
    if (!clip || clip->frames() == 0 || clip->rate == 0) return 0;
    Voice v;
    v.channels = clip->channels;
    v.frames = clip->frames();
    v.window = clip->samples.data();
    v.window_count = clip->frames();
    for (uint16_t c = 0; c < v.channels; ++c) v.first[c] = clip->samples[c];
    const uint32_t rate = clip->rate;
    v.clip = std::move(clip);
    return add(std::move(v), params, rate);
}

void Mixer::start_stream(Voice& v, std::unique_ptr<WaveStream> stream) {
    re::WaveDecoder& d = stream->decoder();
    v.channels = d.channels();
    v.frames = d.frames();
    v.buffer.resize(kStreamChunk * v.channels);
    d.rewind();
    v.window_first = 0;
    v.window_count = d.read(v.buffer.data(), kStreamChunk);
    v.window = v.buffer.data();
    for (uint16_t c = 0; c < v.channels; ++c) v.first[c] = v.buffer[c];
    v.step = (uint64_t(d.info().format.rate) << 32) / rate_;
    v.stream = std::move(stream);
}

SoundHandle Mixer::play(std::unique_ptr<WaveStream> stream, const SoundParams& params) {
    return play(std::move(stream), nullptr, params);
}

SoundHandle Mixer::play(std::unique_ptr<WaveStream> intro, std::unique_ptr<WaveStream> then,
                        const SoundParams& params) {
    if (!intro || intro->decoder().frames() == 0) return 0;
    if (then && then->decoder().frames() == 0) then.reset();
    const uint32_t rate = intro->decoder().info().format.rate;
    Voice v;
    // Ersten Abschnitt schon hier dekodieren (außerhalb der Sperre, der Mischfaden wartet nicht darauf).
    start_stream(v, std::move(intro));
    v.next = std::move(then);
    SoundParams p = params;
    v.next_loop = params.loop;
    if (v.next) p.loop = false;  // der Vorspann läuft einmal, die Schleife gilt dem zweiten Teil
    return add(std::move(v), p, rate);
}

SoundHandle Mixer::play(std::shared_ptr<PcmFeed> feed, const SoundParams& params) {
    if (!feed) return 0;
    Voice v;
    v.channels = feed->channels();
    v.frames = 0;
    v.buffer.resize(kStreamChunk * v.channels);
    v.window = v.buffer.data();
    const uint32_t rate = feed->rate();
    v.feed = std::move(feed);
    SoundParams p = params;
    p.loop = false;
    return add(std::move(v), p, rate);
}

SoundHandle Mixer::add(Voice v, const SoundParams& params, uint32_t rate) {
    re::LockGuard guard(lock_);
    if (once_per_frame_ && v.clip && !params.loop && params.category == SoundCategory::Effects) {
        if (std::find(started_.begin(), started_.end(), v.clip.get()) != started_.end()) return 0;
        started_.push_back(v.clip.get());
    }
    if (voices_.size() >= kMaxVoices) {
        // Den ältesten Effekt ohne Schleife verdrängen; sonst bleibt der neue Ton stumm.
        auto it = std::find_if(voices_.begin(), voices_.end(),
                               [](const Voice& o) { return !o.loop && o.category == SoundCategory::Effects; });
        if (it == voices_.end()) return 0;
        voices_.erase(it);
    }
    v.handle = next_handle_++;
    if (next_handle_ == 0) next_handle_ = 1;
    v.category = params.category;
    v.step = (uint64_t(rate) << 32) / rate_;
    v.volume = params.volume;
    v.pan = (std::max)(-1.0f, (std::min)(1.0f, params.pan));
    v.loop = params.loop;
    voices_.push_back(std::move(v));
    return voices_.back().handle;
}

void Mixer::stop(SoundHandle h) {
    re::LockGuard guard(lock_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [h](const Voice& v) { return v.handle == h; }),
                  voices_.end());
}

void Mixer::stop_all() {
    re::LockGuard guard(lock_);
    voices_.clear();
}

void Mixer::set_hold(bool hold) {
    re::LockGuard guard(lock_);
    hold_ = hold;
}

void Mixer::stop_category(SoundCategory c) {
    re::LockGuard guard(lock_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [c](const Voice& v) { return v.category == c; }),
                  voices_.end());
}

void Mixer::set_volume(SoundHandle h, float volume) {
    re::LockGuard guard(lock_);
    if (Voice* v = find(h)) v->volume = volume;
}

void Mixer::set_pan(SoundHandle h, float pan) {
    re::LockGuard guard(lock_);
    if (Voice* v = find(h)) v->pan = (std::max)(-1.0f, (std::min)(1.0f, pan));
}

bool Mixer::playing(SoundHandle h) {
    re::LockGuard guard(lock_);
    return h != 0 && find(h) != nullptr;
}

size_t Mixer::voice_count() {
    re::LockGuard guard(lock_);
    return voices_.size();
}

void Mixer::set_master_volume(float v) {
    re::LockGuard guard(lock_);
    master_ = (std::max)(0.0f, v);
}

void Mixer::set_category_volume(SoundCategory c, float v) {
    re::LockGuard guard(lock_);
    category_volume_[size_t(c)] = (std::max)(0.0f, v);
}

float Mixer::category_volume(SoundCategory c) {
    re::LockGuard guard(lock_);
    return category_volume_[size_t(c)];
}

void Mixer::refill(Voice& v, uint64_t a) {
    re::WaveDecoder& d = v.stream->decoder();
    const size_t ch = v.channels;
    size_t keep = 0;
    if (a >= v.window_first && a < v.window_first + v.window_count) {
        // Rest des Fensters nach vorn, der Dekoder steht schon dahinter.
        keep = size_t(v.window_first + v.window_count - a);
        std::memmove(v.buffer.data(), v.buffer.data() + size_t(a - v.window_first) * ch, keep * ch * 2);
    } else {
        d.seek(uint32_t(a));  // Schleifenanfang oder Sprung bei großem Vorschub
    }
    v.window_first = a;
    v.window_count = keep + d.read(v.buffer.data() + keep * ch, kStreamChunk - keep);
    v.window = v.buffer.data();
}

bool Mixer::mix_feed(Voice& v, size_t frames) {
    PcmFeed& feed = *v.feed;
    const size_t ch = v.channels;
    const float cat = category_volume_[size_t(v.category)];
    const float gl = v.volume * cat * (std::min)(1.0f, 1.0f - v.pan);
    const float gr = v.volume * cat * (std::min)(1.0f, 1.0f + v.pan);
    const float scale = 1.0f / 4294967296.0f;
    bool alive = true;
    for (size_t i = 0; i < frames; ++i) {
        const uint64_t a = v.pos >> 32;
        // Fenster muss a und den Nachbarpunkt a + 1 enthalten; sonst nachziehen.
        if (a + 1 >= v.window_first + v.window_count) {
            const uint64_t window_end = v.window_first + v.window_count;
            const size_t keep = a < window_end ? size_t(window_end - a) : 0;
            if (keep) std::memmove(v.buffer.data(), v.buffer.data() + size_t(a - v.window_first) * ch, keep * ch * 2);
            v.window_first = a;
            v.window_count = keep + feed.pull(v.buffer.data() + keep * ch, kStreamChunk - keep);
            v.window = v.buffer.data();
            const bool closed = feed.closed();
            if (v.window_count == 0 && closed) {
                alive = false;  // alles gespielt
                break;
            }
            if (v.window_count < 2 && !closed) {
                feed.add_underrun();  // Quelle hinkt hinterher: Rest dieses Aufrufs still, Lage bleibt stehen
                break;
            }
        }
        const int16_t* pa = v.window + size_t(a - v.window_first) * ch;
        const int16_t* pb = a + 1 < v.window_first + v.window_count ? pa + ch : pa;
        const float t = float(uint32_t(v.pos)) * scale;
        const float l = pa[0] + (pb[0] - pa[0]) * t;
        const float r = ch == 2 ? pa[1] + (pb[1] - pa[1]) * t : l;
        mix_[i * 2] += l * gl;
        mix_[i * 2 + 1] += r * gr;
        v.pos += v.step;
    }
    feed.set_played(v.pos >> 32);
    return alive;
}

bool Mixer::mix_voice(Voice& v, size_t frames) {
    if (v.feed) return mix_feed(v, frames);
    uint64_t n = v.frames;
    uint64_t end = n << 32;
    int ch = v.channels;
    const float cat = category_volume_[size_t(v.category)];
    // Lineares Panorama: Mitte spielt beide Seiten voll, ganz links nur links.
    const float gl = v.volume * cat * (std::min)(1.0f, 1.0f - v.pan);
    const float gr = v.volume * cat * (std::min)(1.0f, 1.0f + v.pan);
    const float scale = 1.0f / 4294967296.0f;
    for (size_t i = 0; i < frames; ++i) {
        if (v.pos >= end) {
            if (v.next) {
                // Vorspann zu Ende: nahtlos in den zweiten Teil (Musik pt1, dann pt2), Bruchteil mitnehmen.
                const uint64_t rest = v.pos - end;
                start_stream(v, std::move(v.next));
                v.loop = v.next_loop;
                v.pos = rest % (uint64_t(v.frames) << 32);
                n = v.frames;
                end = n << 32;
                ch = v.channels;
            } else if (!v.loop) {
                return false;
            } else {
                v.pos %= end;
            }
        }
        const uint64_t a = v.pos >> 32;
        if (v.stream) {
            // Fenster muss a enthalten und, wenn es einen gibt, auch den Nachbarpunkt a + 1.
            const uint64_t window_end = v.window_first + v.window_count;
            if (a < v.window_first || a >= window_end || (a + 1 < n && a + 1 >= window_end)) {
                refill(v, a);
                if (v.window_count == 0) return false;
            }
        }
        const int16_t* pa = v.window + size_t(a - v.window_first) * ch;
        // Nachbarpunkt für die lineare Zwischenrechnung; am Ende einer Schleife der Anfang.
        const int16_t* pb = a + 1 < n ? pa + ch : (v.loop ? v.first : pa);
        const float t = float(uint32_t(v.pos)) * scale;
        const float l = pa[0] + (pb[0] - pa[0]) * t;
        const float r = ch == 2 ? pa[1] + (pb[1] - pa[1]) * t : l;
        mix_[i * 2] += l * gl;
        mix_[i * 2 + 1] += r * gr;
        v.pos += v.step;
    }
    return !(v.pos >= end && !v.loop && !v.next);
}

void Mixer::render(int16_t* out, size_t frames) {
    re::LockGuard guard(lock_);
    mix_.assign(frames * 2, 0.0f);
    for (size_t i = 0; i < voices_.size();) {
        if (hold_ && (voices_[i].category == SoundCategory::Effects || voices_[i].category == SoundCategory::Speech)) {
            ++i;
            continue;
        }
        bool alive = false;
        try {
            alive = mix_voice(voices_[i], frames);
        } catch (const std::exception&) {
            alive = false;  // kaputter Stream: Stimme verstummt, der Rest spielt weiter
        }
        if (alive)
            ++i;
        else
            voices_.erase(voices_.begin() + std::ptrdiff_t(i));
    }
    for (size_t i = 0; i < frames * 2; ++i) {
        const float s = std::floor(mix_[i] * master_ + 0.5f);
        if (s > 32767.0f) {
            out[i] = 32767;
            ++clipped_;
        } else if (s < -32768.0f) {
            out[i] = -32768;
            ++clipped_;
        } else {
            out[i] = int16_t(s);
        }
    }
}

}  // namespace silver

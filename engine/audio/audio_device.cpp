#include "audio/audio_device.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "assets/game_data.h"
#include "audio/sound_table.h"
#include "core/file.h"
#include "core/log.h"

namespace silver {
namespace {

std::string cache_key(std::string p) {
    for (char& c : p) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    return p;
}

}  // namespace

void AudioDevice::report_once(const std::string& key, const char* what) {
    re::LockGuard guard(cache_lock_);
    if (reported_[key]) return;
    reported_[key] = true;
    log_line("Ton: %s: %s", key.c_str(), what);
}

SoundHandle AudioDevice::play(const std::string& rel_path, const SoundParams& params) {
    const std::string key = cache_key(rel_path);
    const std::string full = data_.path(key);
    try {
        bool stream = params.category != SoundCategory::Effects;
        if (!stream) {
            uint64_t bytes = 0;
            if (!file_size(full, bytes)) throw std::runtime_error("Datei fehlt");
            stream = bytes >= kStreamBytes;
        }
        if (stream) {
            std::unique_ptr<WaveStream> s(new WaveStream(std::make_shared<const MappedFile>(full)));
            return mixer_.play(std::move(s), params);
        }
    } catch (const std::exception& e) {
        report_once(key, e.what());
        return 0;
    }
    return mixer_.play(clip(key), params);
}

SoundHandle AudioDevice::play_music(const std::string& name, float volume, bool loop) {
    stop_music();
    if (name.empty()) return 0;
    SoundParams p;
    p.category = SoundCategory::Music;
    p.volume = volume;
    p.loop = loop;
    // Zweiteilige Stücke: erster Teil einmal, dann der zweite in Schleife (vermutet, sound_table.h).
    const std::string second = music_loop_file(name);
    if (!second.empty() && file_exists(data_.path(second))) {
        try {
            std::unique_ptr<WaveStream> a(
                new WaveStream(std::make_shared<const MappedFile>(data_.path(music_file(name)))));
            std::unique_ptr<WaveStream> b(new WaveStream(std::make_shared<const MappedFile>(data_.path(second))));
            music_ = mixer_.play(std::move(a), std::move(b), p);
            return music_;
        } catch (const std::exception& e) {
            report_once(cache_key(music_file(name)), e.what());
            return 0;
        }
    }
    music_ = play(music_file(name), p);
    return music_;
}

void AudioDevice::stop_music() {
    if (music_) mixer_.stop(music_);
    music_ = 0;
}

std::shared_ptr<const SoundClip> AudioDevice::clip(const std::string& rel_path) {
    const std::string key = cache_key(rel_path);
    {
        re::LockGuard guard(cache_lock_);
        auto it = cache_.find(key);
        if (it != cache_.end()) return it->second;
    }
    std::shared_ptr<const SoundClip> c;
    try {
        const std::vector<uint8_t> bytes = read_file(data_.path(key));
        c = decode_wave({bytes.data(), bytes.size()});
    } catch (const std::exception& ex) {
        report_once(key, ex.what());
    }
    re::LockGuard guard(cache_lock_);
    cache_[key] = c;
    return c;
}
}  // namespace silver

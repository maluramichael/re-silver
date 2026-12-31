#include "game/game_audio.h"

#include <algorithm>
#include <cstdlib>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"

namespace silver::game {

GameAudio::GameAudio(SoundOutput& out, const GameData& data) : out_(out), data_(data) {
    try {
        table_ = load_sound_table(data);
    } catch (const std::exception& e) {
        log_line("Tontabelle: %s", e.what());
    }
}

void GameAudio::set_speed(int speed) {
    const bool muted = speed > 1;
    if (muted == muted_) return;
    muted_ = muted;
    if (muted_) {
        out_.stop_all();
        handles_.clear();
        return;
    }
    if (!music_.empty()) out_.play_music(music_);
    for (const auto& kv : loops_) start_entry(kv.first, kv.second.set, kv.second.number, true);
}

void GameAudio::set_running(bool running) {
    out_.set_hold(!running);
}

void GameAudio::start(int32_t handle, const std::string& path, const re::SoundParams& p) {
    if (muted_) return;
    const re::SoundHandle h = out_.play(path, p);
    if (h) handles_[handle] = h;
}

void GameAudio::start_entry(int32_t handle, int32_t set, int32_t number, bool loop) {
    const SoundEntry* e = table_.entry(set, number);
    if (!e || e->variants.empty()) return;
    // Zufall nur für den Klang, die Logik sieht ihn nicht.
    const SoundVariant& v = e->variants[e->random ? size_t(std::rand()) % e->variants.size() : 0];
    if (v.name.empty()) return;
    re::SoundParams p;
    p.loop = loop;
    // Wort 3 als Lautstärke (vermutet), 100 = voll.
    p.volume = std::max(0.1f, std::min(1.0f, float(v.volume) / 100.0f));
    start(handle, sound_file(v.name), p);
}

void GameAudio::play_file(int32_t handle, const std::string& name, bool, const Vec3&) {
    start(handle, sound_file(name), re::SoundParams());
}

void GameAudio::play_sound(int32_t handle, int32_t set, int32_t number, bool loop, bool, const Vec3&) {
    if (loop) loops_[handle] = {set, number};
    start_entry(handle, set, number, loop);
}

void GameAudio::stop_sound(int32_t handle) {
    loops_.erase(handle);
    auto it = handles_.find(handle);
    if (it != handles_.end()) out_.stop(it->second), handles_.erase(it);
}

void GameAudio::set_volume(int32_t handle, int32_t volume) {
    auto it = handles_.find(handle);
    if (it != handles_.end()) out_.set_volume(it->second, std::max(0, volume) / 100.0f);
}

void GameAudio::play_music(const std::string& name) {
    music_ = name;
    if (muted_) return;
    if (name.empty())
        out_.stop_music();
    else
        out_.play_music(name);
}

void GameAudio::play_speech(int32_t handle, const std::string& path) {
    re::SoundParams p;
    p.category = SoundCategory::Speech;
    start(handle, path, p);
}

void GameAudio::stop_room_sounds() {
    for (auto& kv : handles_) out_.stop(kv.second);
    handles_.clear();
    loops_.clear();
}

void GameAudio::play_named(const std::string& name, bool, const Vec3&) {
    if (muted_ || !file_exists(data_.path(sound_file(name)))) return;
    re::SoundParams p;
    p.volume = 0.8f;
    out_.play(sound_file(name), p);
}

}  // namespace silver::game

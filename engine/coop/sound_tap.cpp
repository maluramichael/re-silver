#include "coop/sound_tap.h"

#include <utility>

namespace silver::coop {

using Kind = SoundEvent::Kind;

void SoundTap::record(bool on) {
    recording_ = on;
}

std::vector<SoundEvent> SoundTap::take() {
    return std::exchange(events_, {});
}

void SoundTap::put(SoundEvent e) {
    if (out_) play_event(*out_, e);
    if (recording_) events_.push_back(std::move(e));
}

void SoundTap::play_sound(int32_t handle, int32_t set, int32_t number, bool loop, bool has_pos, const Vec3& pos) {
    put({Kind::Set, handle, set, number, loop, has_pos, pos, {}});
}

void SoundTap::play_file(int32_t handle, const std::string& name, bool has_pos, const Vec3& pos) {
    put({Kind::File, handle, 0, 0, false, has_pos, pos, name});
}

void SoundTap::stop_sound(int32_t handle) {
    put({Kind::Stop, handle, 0, 0, false, false, {}, {}});
}

void SoundTap::set_volume(int32_t handle, int32_t volume) {
    put({Kind::Volume, handle, 0, volume, false, false, {}, {}});
}

void SoundTap::play_music(const std::string& name) {
    put({Kind::Music, 0, 0, 0, false, false, {}, name});
}

void SoundTap::stop_room_sounds() {
    put({Kind::StopRoom, 0, 0, 0, false, false, {}, {}});
}

void SoundTap::play_speech(int32_t handle, const std::string& path) {
    put({Kind::Speech, handle, 0, 0, false, false, {}, path});
}

void SoundTap::play_named(const std::string& name, bool has_pos, const Vec3& pos) {
    put({Kind::Named, 0, 0, 0, false, has_pos, pos, name});
}

void play_event(game::AudioSink& out, const SoundEvent& e) {
    switch (e.kind) {
        case Kind::Set:
            out.play_sound(e.handle, e.set, e.number, e.loop, e.has_pos, e.pos);
            break;
        case Kind::File:
            out.play_file(e.handle, e.name, e.has_pos, e.pos);
            break;
        case Kind::Stop:
            out.stop_sound(e.handle);
            break;
        case Kind::Volume:
            out.set_volume(e.handle, e.number);
            break;
        case Kind::Music:
            out.play_music(e.name);
            break;
        case Kind::StopRoom:
            out.stop_room_sounds();
            break;
        case Kind::Speech:
            out.play_speech(e.handle, e.name);
            break;
        case Kind::Named:
            out.play_named(e.name, e.has_pos, e.pos);
            break;
    }
}

}  // namespace silver::coop

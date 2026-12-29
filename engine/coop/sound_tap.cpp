#include "coop/sound_tap.h"

#include <utility>

namespace silver::coop {

using Kind = SoundEvent::Kind;

namespace {
SoundEvent event(Kind kind, int32_t handle, const std::string& name = {}) {
    SoundEvent e;
    e.kind = kind;
    e.handle = handle;
    e.name = name;
    return e;
}
}  // namespace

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

// NOLINTNEXTLINE(readability-function-size): the parameters of AudioSink.
void SoundTap::play_sound(int32_t handle, int32_t set, int32_t number, bool loop, bool has_pos, const Vec3& pos) {
    put({Kind::Set, handle, set, number, loop, has_pos, pos, {}});
}

void SoundTap::play_file(int32_t handle, const std::string& name, bool has_pos, const Vec3& pos) {
    SoundEvent e = event(Kind::File, handle, name);
    e.has_pos = has_pos;
    e.pos = pos;
    put(std::move(e));
}

void SoundTap::stop_sound(int32_t handle) {
    put(event(Kind::Stop, handle));
}

void SoundTap::set_volume(int32_t handle, int32_t volume) {
    SoundEvent e = event(Kind::Volume, handle);
    e.number = volume;
    put(std::move(e));
}

void SoundTap::play_music(const std::string& name) {
    put(event(Kind::Music, 0, name));
}

void SoundTap::stop_room_sounds() {
    put(event(Kind::StopRoom, 0));
}

void SoundTap::play_speech(int32_t handle, const std::string& path) {
    put(event(Kind::Speech, handle, path));
}

void SoundTap::play_named(const std::string& name, bool has_pos, const Vec3& pos) {
    SoundEvent e = event(Kind::Named, 0, name);
    e.has_pos = has_pos;
    e.pos = pos;
    put(std::move(e));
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

#pragma once
#include <vector>

#include "coop/protocol.h"
#include "game/sinks.h"

namespace silver::coop {

// Sits between the session and its sound: passes everything on, and while a guest listens it writes it down.
class SoundTap : public game::AudioSink {
public:
    explicit SoundTap(game::AudioSink* out) : out_(out) {}  // nullptr: silent
    void record(bool on);
    std::vector<SoundEvent> take();

    void play_sound(int32_t handle, int32_t set, int32_t number, bool loop, bool has_pos, const Vec3& pos) override;
    void play_file(int32_t handle, const std::string& name, bool has_pos, const Vec3& pos) override;
    void stop_sound(int32_t handle) override;
    void set_volume(int32_t handle, int32_t volume) override;
    void play_music(const std::string& name) override;
    void stop_room_sounds() override;
    void play_speech(int32_t handle, const std::string& path) override;
    void play_named(const std::string& name, bool has_pos, const Vec3& pos) override;

private:
    void put(SoundEvent e);

    game::AudioSink* out_;
    bool recording_ = false;
    std::vector<SoundEvent> events_;
};

void play_event(game::AudioSink& out, const SoundEvent& e);

}  // namespace silver::coop

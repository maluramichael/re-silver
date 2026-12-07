#include "audio_preview.h"

#include "audio/audio_device.h"
#include "core/log.h"

namespace silver {

AudioPreview::AudioPreview(HWND window, const GameData& data, const std::string& sound, const std::string& music) {
    if (sound.empty() && music.empty()) return;
    device_.reset(new AudioDevice(window, data));
    if (!music.empty()) {
        if (device_->play_music(music))
            log_line("Musik: %s", music.c_str());
        else
            log_line("Musik %s nicht spielbar", music.c_str());
    }
    if (!sound.empty()) {
        if (device_->play(sound))
            log_line("Ton: %s", sound.c_str());
        else
            log_line("Ton %s nicht spielbar", sound.c_str());
    }
}

AudioPreview::~AudioPreview() = default;

}  // namespace silver

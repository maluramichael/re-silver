#pragma once
// What the game puts on top of the mixer of anvil (re/mixer.h): its categories and its settings.
#include "re/mixer.h"

namespace silver {

// Categories of re::Mixer, each with its own volume. Film: sound of the cutscenes (video/video_audio.h). No enum class:
// the mixer takes them as numbers.
struct SoundCategory {
    enum : int { Effects = 0, Speech = 1, Music = 2, Film = 3 };
};

// 44100 Hz: rate of most WAV files (2,185 of 3,231, among them all music and 2,108 of the 2,199 room files). When all
// voices are used the oldest effect without loop gives way, speech and music never.
inline re::MixerConfig mixer_config() {
    re::MixerConfig config;
    config.rate = 44100;
    config.max_voices = 48;
    config.categories = 4;
    config.evictable = 1u << SoundCategory::Effects;
    config.held = 1u << SoundCategory::Effects | 1u << SoundCategory::Speech;
    config.once_per_frame = 1u << SoundCategory::Effects;
    return config;
}

}  // namespace silver

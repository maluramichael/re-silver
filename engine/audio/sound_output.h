#pragma once
#include <string>

#include "audio/sound_category.h"

namespace silver {

// Was der Spielton (game/game_audio.h) von einem Tonausgang braucht. AudioDevice ist die Ausgabe über DirectSound;
// Tests nehmen ein Doppel, das je Stimme meldet, an welcher Stelle sie steht.
class SoundOutput {
public:
    virtual ~SoundOutput() = default;
    // WAV, Pfad relativ zu <spiel>/silver. 0, wenn es sie nicht gibt.
    virtual re::SoundHandle play(const std::string& rel_path, const re::SoundParams& params = {}) = 0;
    // Beendet die laufende Musik und spielt diese (Name wie in play_bgm); leerer Name: nur beenden.
    virtual re::SoundHandle play_music(const std::string& name, float volume = 1.0f, bool loop = true) = 0;
    virtual void stop_music() = 0;
    virtual void stop(re::SoundHandle h) = 0;
    virtual void set_volume(re::SoundHandle h, float volume) = 0;
    virtual void stop_all() = 0;
    // Effekte und Sprache anhalten (true) oder weiterlaufen lassen; die Musik läuft weiter.
    virtual void set_hold(bool hold) = 0;
};

}  // namespace silver

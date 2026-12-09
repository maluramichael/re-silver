#pragma once
#include "platform/os.h"

#include <memory>
#include <string>

namespace silver {

class AudioDevice;
class GameData;

// Tonmodul zum Ausprobieren (Meilenstein 6): silver.exe -sound sound/hoot.wav spielt einmal, -music VERDANTE
// spielt sound/verdante.wav in Schleife (Name wie in play_bgm der Skripte). Ohne beide Optionen wird kein
// Tongerät geöffnet. Ohne Soundkarte läuft alles still weiter (engine/audio/audio_device.h).
class AudioPreview {
public:
    AudioPreview(HWND window, const GameData& data, const std::string& sound, const std::string& music);
    ~AudioPreview();
    AudioPreview(const AudioPreview&) = delete;
    AudioPreview& operator=(const AudioPreview&) = delete;

private:
    std::unique_ptr<AudioDevice> device_;
};

}  // namespace silver

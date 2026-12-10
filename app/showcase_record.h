#pragma once
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace silver {

class Mixer;
class Surface;

// Aufnahme des Schaufensters (-showcase-record <datei.mp4>): je Takt ein Bild an ffmpeg (aus dem PATH) und genau die
// Tonproben dieses Takts aus dem Mischer, also unabhängig davon, wie schnell gerechnet wird. Das Bild geht über die
// Standardeingabe nach <datei>.video.mkv (übersteht einen Abbruch), der Ton roh nach <datei>.audio.s16le; finish()
// setzt beides zur MP4 zusammen und räumt auf. Meldungen: <datei>.ffmpeg.log.
struct VideoFormat {
    int width = 0, height = 0, fps = 0;
    uint32_t rate = 0;  // Tonproben je Sekunde
};

class ShowcaseRecorder {
public:
    ShowcaseRecorder(const std::string& path, const VideoFormat& format);
    ~ShowcaseRecorder();
    ShowcaseRecorder(const ShowcaseRecorder&) = delete;
    ShowcaseRecorder& operator=(const ShowcaseRecorder&) = delete;
    ShowcaseRecorder(ShowcaseRecorder&&) = delete;
    ShowcaseRecorder& operator=(ShowcaseRecorder&&) = delete;

    void frame(const Surface& screen, Mixer& mixer);  // ein Takt im Video
    void skip(Mixer& mixer);                          // herausgeschnittener Takt: der Ton läuft weiter, wird verworfen
    void finish();                                    // wirft, wenn ffmpeg scheitert; die Zwischendateien bleiben dann
    long long frames() const { return frames_; }

private:
    void close_video();

    std::string path_, video_, audio_, log_;
    std::vector<int16_t> samples_;  // ein Takt, Stereo
    uint32_t rate_;
    long long frames_ = 0;
    std::ofstream pcm_;
    void* pipe_ = nullptr;     // Windows: Schreibende der Standardeingabe; sonst FILE* von popen
    void* process_ = nullptr;  // nur Windows
};

}  // namespace silver

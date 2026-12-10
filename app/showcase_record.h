#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace silver {

class Mixer;
class Surface;

// Aufnahme des Schaufensters (-showcase-record <datei.mp4>): je Takt ein Bild an ffmpeg (aus dem PATH) und genau die
// Tonproben dieses Takts aus dem Mischer, also unabhängig davon, wie schnell gerechnet wird. Das Bild geht über die
// Standardeingabe nach <datei>.video.mkv (übersteht einen Abbruch), der Ton roh nach <datei>.audio.s16le; finish()
// setzt beides zur MP4 zusammen und räumt auf. 4:3 als Pillarbox in 1920x1080. Meldungen: <datei>.ffmpeg.log.
class ShowcaseRecorder {
public:
    ShowcaseRecorder(const std::string& path, int width, int height, int fps, uint32_t rate);
    ~ShowcaseRecorder();
    ShowcaseRecorder(const ShowcaseRecorder&) = delete;
    ShowcaseRecorder& operator=(const ShowcaseRecorder&) = delete;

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
    std::FILE* pcm_ = nullptr;
    void* pipe_ = nullptr;     // Windows: Schreibende der Standardeingabe; sonst FILE* von popen
    void* process_ = nullptr;  // nur Windows
};

}  // namespace silver

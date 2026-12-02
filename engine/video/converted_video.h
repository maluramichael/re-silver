#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "video/avi.h"
#include "video/jpeg.h"

namespace silver {

class GameData;

// Gewandelte Filme. Die 4 AVI unter intro/ haben Bild in Intel Indeo 3.2, für das es keine lizenzsaubere
// Beschreibung gibt (docs/module-video.md). Entscheidung von Michael (02.12.2026): beim Einrichten einmal mit dem
// ffmpeg des Nutzers wandeln (tools/convert-videos.ps1). Ergebnis: AVI mit Motion-JPEG (FourCC "MJPG",
// Baseline-JPEG je Bild, video/jpeg.h) und dem Originalton unverändert kopiert (IMA ADPCM, -c:a copy).
// Ablage: <spiel>/silver/<ordner des Films>/re-silver/<name>.avi, oder ein eigener Ordner.

// Pfad der gewandelten Fassung zu einem Film relativ zu silver/ ("intro/intro.avi"). dir leer:
// <spiel>/silver/intro/re-silver/intro.avi, sonst <dir>/intro.avi. Prüft nicht, ob die Datei da ist.
std::string converted_video_path(const GameData& data, const std::string& rel, const std::string& dir = "");

// Bildzugriff auf eine gewandelte AVI. Jedes Bild ist ein eigenes JPEG, Sprünge kosten also nichts.
class MjpegAvi {
public:
    // Wirft, wenn die Datei keine AVI ist oder ihr erster Videostrom nicht MJPG ist.
    explicit MjpegAvi(ByteView file);

    const AviFile& avi() const { return avi_; }
    const AviStream& video() const { return avi_.streams[size_t(video_)]; }
    int video_stream() const { return video_; }
    int audio_stream() const { return audio_; }  // -1: kein Ton
    size_t frame_count() const { return video().chunks.size(); }
    double frames_per_second() const { return video().frames_per_second(); }
    int width() const { return int(avi_.header.width); }
    int height() const { return int(avi_.header.height); }

    // Bild i (0x00RRGGBB, width x height). Ein leerer Block (AVI: Bild fällt aus) zeigt das letzte Bild davor.
    // Die Rückgabe gilt bis zum nächsten Aufruf.
    const std::vector<uint32_t>& frame(size_t i);
    const JpegDecoder& decoder() const { return jpeg_; }

private:
    ByteView file_;
    AviFile avi_;
    int video_ = -1, audio_ = -1;
    JpegDecoder jpeg_;
    size_t current_ = size_t(-1);
    std::vector<uint32_t> pixels_;
};

}  // namespace silver

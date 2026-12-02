#pragma once
#include <memory>
#include <string>
#include <vector>

#include "assets/room_pak.h"
#include "core/file.h"
#include "video/avi.h"
#include "video/smacker.h"

namespace silver {

class GameData;
class Surface;

// Filmansicht für Meilenstein 7: silver.exe -video <datei relativ zu silver/> [-loop] [-no-room].
//   .smk  Smacker (video/smacker.h) im Takt der Bildrate. Liegt die Datei in einem Raumordner und nennt das
//         Raumskript sie in play_2d_anim, erscheint sie an ihrer Lage (SMACKER_X/Y) auf dem Raumhintergrund
//         (video/room_anim.h), sonst mittig. -loop spielt über das Ringbild endlos.
//   .avi  Ton (IMA ADPCM) wird im Takt dekodiert und an den Tonrückruf gegeben; das Bild (Indeo 3.2) ist noch
//         nicht dekodiert, die Ansicht zeigt nur einen Fortschrittsbalken (docs/module-video.md).
// Ton geht an einen PcmCallback (video/pcm.h). Solange engine/audio fehlt, schreibt die Ansicht nur eine
// Zusammenfassung ins Log.
class VideoView {
public:
    VideoView(const GameData& data, const std::string& rel, bool loop, bool allow_room);
    ~VideoView();

    // Spielt bis zur Zeit t (Sekunden seit Start) vor. true, wenn sich das Bild geändert hat.
    bool update(double t);
    void draw(Surface& s) const;
    bool finished() const { return finished_; }

private:
    void on_audio(const PcmBlock& b);
    void setup_room(const GameData& data, const std::string& rel);

    std::string rel_;
    bool loop_;
    std::unique_ptr<MappedFile> file_;
    std::unique_ptr<SmackerDecoder> smk_;
    std::unique_ptr<AviFile> avi_;
    std::unique_ptr<AviAudioDecoder> avi_audio_;
    size_t avi_frame_ = 0;
    long long frames_shown_ = 0;  // dekodierte Bilder seit Start (mit Schleife über das Ende hinaus)
    bool finished_ = false;
    // Raumanimation: Hintergrund und Lage
    std::vector<uint8_t> pak_file_;
    std::unique_ptr<RoomPak> pak_;
    int anim_x_ = 0, anim_y_ = 0;
    int scroll_x_ = 0, scroll_y_ = 0;
    // Tonzusammenfassung
    unsigned long long audio_frames_ = 0;
    unsigned audio_blocks_ = 0;
    int audio_peak_ = 0;
};

}  // namespace silver

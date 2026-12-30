#pragma once
#include "platform/os.h"

#include <memory>
#include <string>
#include <vector>

#include "assets/room_pak.h"
#include "core/file.h"
#include "video/avi.h"
#include "video/converted_video.h"
#include "video/smacker.h"

namespace silver {

class AudioDevice;
class GameData;
class Surface;
class VideoAudio;

// Filmansicht für Meilenstein 7: silver.exe -video <datei relativ zu silver/> [-loop] [-no-room] [-video-dir <ordner>].
//   .smk  Smacker (video/smacker.h) im Takt der Bildrate. Liegt die Datei in einem Raumordner und nennt das
//         Raumskript sie in play_2d_anim, erscheint sie an ihrer Lage (SMACKER_X/Y) auf dem Raumhintergrund
//         (video/room_anim.h), sonst mittig. -loop spielt über das Ringbild endlos.
//   .avi  Indeo 3.2 wird nicht dekodiert (docs/module-video.md). Das Bild kommt aus der .ogv daneben, die die
//         GOG-Fassungen mitbringen (video/theora_film.h), sonst aus der gewandelten Fassung
//         (tools/convert_videos.py, video/converted_video.h: MJPEG, Ton kopiert), der Ton aus dem AVI. Ohne beides
//         nur Ton mit Fortschrittsbalken.
// Ton: nach start_audio() über engine/audio (video/video_audio.h, Kategorie Film); die AVI-Uhr folgt dem Ton.
class VideoView {
public:
    VideoView(const GameData& data, const std::string& rel, bool loop, bool allow_room,
              const std::string& video_dir = "");
    ~VideoView();

    // Öffnet das Tongerät (window: Fenster für DirectSound, nullptr geht auch) und spielt ab hier den Filmton.
    // Ohne Aufruf bleibt der Film stumm und läuft nach der Wanduhr.
    void start_audio(HWND window);
    // Wonach das Bild läuft: nach der Tonuhr, oder nach der Zeit aus update() (feste Schritte, damit Bilder je Takt
    // gleich bleiben).
    enum class Clock : uint8_t { Sound, Update };
    // Filmton über das Gerät des Aufrufers (Spielablauf); es muss die Ansicht überleben.
    void start_audio(AudioDevice& device, Clock clock);
    // Spielt bis zur Zeit t (Sekunden seit Start) vor. true, wenn sich das Bild geändert hat.
    bool update(double t);
    // Springt vor dem ersten update() an die Filmzeit s (silver.exe -video-start s, für Bildbelege).
    void seek(double s);
    void draw(Surface& s) const;
    // update() and draw() for the game loop; false if the film broke while playing (logged), so it is skipped.
    bool show(double wall_total, Surface& s);
    bool finished() const { return finished_; }
    // Länge in Sekunden (Bildzahl durch Bildrate): ab t >= duration() meldet update(t) das Ende. So kennt die
    // Spielschleife das Filmende, ohne zu dekodieren.
    double duration() const;

private:
    void on_audio(const PcmBlock& b);
    void setup_room(const GameData& data, const std::string& rel);
    void restart_avi(double wall);
    void open_theora(const std::string& path);
    void open_converted(const std::string& conv);
    bool feed_avi_audio(double until);

    const GameData& data_;
    std::string rel_;
    bool loop_;
    std::unique_ptr<MappedFile> file_;
    std::unique_ptr<SmackerDecoder> smk_;
    std::unique_ptr<AviFile> avi_;
    std::unique_ptr<AviAudioDecoder> avi_audio_;
    // Bild eines AVI (.ogv oder gewandelte Fassung); sound_file_: Datei des Tons, wenn es nicht das Original ist.
    std::unique_ptr<MappedFile> picture_file_;
    std::unique_ptr<FilmPicture> picture_;
    const MappedFile* sound_file_ = nullptr;
    const AviFile* audio_avi_ = nullptr;  // Datei, aus der der AVI-Ton kommt
    int audio_stream_ = -1;
    size_t avi_frame_ = 0;
    size_t avi_frames_ = 0;
    double base_ = 0;             // Wanduhr beim (Neu-)Start, für -loop; negativ nach seek()
    double audio_start_ = 0;      // Filmzeit des ersten übergebenen Tonwerts (nach seek() nicht 0)
    long long frames_shown_ = 0;  // dekodierte Bilder seit Start (mit Schleife über das Ende hinaus)
    bool finished_ = false;
    double decode_ms_ = 0;  // Summe der JPEG-Dekodierzeiten
    unsigned decoded_ = 0;
    // Raumanimation: Hintergrund und Lage
    std::vector<uint8_t> pak_file_;
    std::unique_ptr<RoomPak> pak_;
    int anim_x_ = 0, anim_y_ = 0;
    int scroll_x_ = 0, scroll_y_ = 0;
    // Ton (Reihenfolge: das Gerät überlebt die Brücke)
    std::unique_ptr<AudioDevice> device_;
    std::unique_ptr<VideoAudio> audio_;
    AudioDevice* out_ = nullptr;  // das eigene (device_) oder das des Aufrufers
    Clock clock_ = Clock::Sound;
    unsigned long long audio_frames_ = 0;
    unsigned audio_blocks_ = 0;
    int audio_peak_ = 0;
};

}  // namespace silver

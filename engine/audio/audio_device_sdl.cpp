// Ausgabe des Tongeräts über SDL2 (macOS; audio_device.h): ein dünner Adapter auf re::sdl::AudioOutput aus anvil
// (anvil::sdl). Das Gerät dort zieht 16-Bit-Stereo aus dem Mischer des Spiels (mixer_.render); ohne Gerät oder im
// Hintergrundmodus (SILVER_BACKGROUND) mischt ein Faden im Takt der Uhr in einen Wegwerfpuffer, damit Töne trotzdem
// enden und playing() dasselbe meldet wie mit Ausgabe. Mischer, Zwischenspeicher, play und play_music liegen in
// audio_device.cpp. Gegenstück für Windows: audio_device_dsound.cpp.
#include "audio/audio_device.h"
#include "core/log.h"
#include "re/sdl/audio_output.h"

namespace silver {

AudioDevice::AudioDevice(HWND, const GameData& data, uint32_t rate, AudioOutput output) : data_(data), mixer_(rate) {
    if (output == AudioOutput::Offline) return;
    out_.reset(new re::sdl::AudioOutput(
        mixer_.rate(), [this](int16_t* stereo_frames, size_t frames) { mixer_.render(stereo_frames, frames); },
        "SILVER_BACKGROUND"));
    output_ = out_->has_output();
}

AudioDevice::~AudioDevice() {
    const uint64_t frames = frames_written();
    out_.reset();  // wartet, bis der Mischer nicht mehr gerufen wird
    log_line("Ton: %.1f s ausgegeben, %u Aussetzer, %llu begrenzte Werte", double(frames) / mixer_.rate(),
             unsigned(underruns_), static_cast<unsigned long long>(mixer_.clipped()));
}

double AudioDevice::latency_seconds() const {
    return out_ ? out_->latency_seconds() : 0.0;
}

uint64_t AudioDevice::frames_written() const {
    return out_ ? out_->frames_written() : 0;
}

}  // namespace silver

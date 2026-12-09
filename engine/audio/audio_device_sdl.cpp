// Ausgabe des Tongeräts über SDL2 (macOS; audio_device.h): ein Callback zieht aus dem Mischer, CoreAudio dahinter.
// Gegenstück für Windows: audio_device_dsound.cpp. Ohne Gerät (oder im Hintergrundmodus) mischt ein Faden im Takt der
// Uhr in einen Wegwerfpuffer, damit Töne trotzdem enden und playing() dasselbe meldet wie mit Ausgabe.
#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "audio/audio_device.h"
#include "platform/clock.h"
#include "platform/window.h"
#include "core/log.h"

namespace silver {
namespace {
constexpr int kDeviceFrames = 1024;  // rund 23 ms bei 44,1 kHz
}  // namespace

AudioDevice::AudioDevice(HWND, const GameData& data, uint32_t rate) : data_(data), mixer_(rate) {
    try {
        // Hintergrundmodus (platform/window.h): Testläufe bleiben still, der Mischer läuft wie ohne Tonausgabe weiter.
        if (background_mode()) throw std::runtime_error("Hintergrundmodus");
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) throw std::runtime_error(SDL_GetError());
        SDL_AudioSpec want = {}, have = {};
        want.freq = int(mixer_.rate());
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = kDeviceFrames;
        want.callback = &AudioDevice::sdl_callback;
        want.userdata = this;
        // Kein Umrechnen durch SDL: der Mischer liefert genau dieses Format (allowed_changes = 0).
        const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (dev == 0) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            throw std::runtime_error(SDL_GetError());
        }
        device_ = dev;
        device_frames_ = have.samples;
        output_ = true;
        SDL_PauseAudioDevice(dev, 0);
        log_line("Ton: SDL %d Hz 16 Bit Stereo, Puffer %u Frames", have.freq, device_frames_);
    } catch (const std::exception& e) {
        log_line("Ton aus (läuft still weiter): %s", e.what());
    }
    if (!output_) silent_thread_ = std::thread([this] { silent_loop(); });
}

AudioDevice::~AudioDevice() {
    stop_ = true;
    if (silent_thread_.joinable()) silent_thread_.join();
    if (device_) {
        SDL_CloseAudioDevice(device_);  // wartet, bis der Callback fertig ist
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    log_line("Ton: %.1f s ausgegeben, %u Aussetzer, %llu begrenzte Werte", double(frames_written_) / mixer_.rate(),
             unsigned(underruns_), static_cast<unsigned long long>(mixer_.clipped()));
}

double AudioDevice::latency_seconds() const {
    // Ein Gerätepuffer vorweg (der Callback mischt, was in den nächsten Puffer kommt).
    return output_ ? double(device_frames_) / double(mixer_.rate()) : 0.0;
}

void AudioDevice::sdl_callback(void* self, uint8_t* stream, int bytes) {
    auto* d = static_cast<AudioDevice*>(self);
    const size_t frames = size_t(bytes) / 4;
    try {
        d->mixer_.render(reinterpret_cast<int16_t*>(stream), frames);
        d->frames_written_ += frames;
    } catch (...) {
        std::memset(stream, 0, size_t(bytes));  // nie eine Ausnahme in den Treiber zurückgeben
    }
}

void AudioDevice::silent_loop() {
    const double start = now_seconds();
    uint64_t done = 0;
    while (!stop_) {
        const uint64_t due = uint64_t((now_seconds() - start) * mixer_.rate());
        if (due > done) {
            // Nach langem Stillstand (Haltepunkt, Ruhezustand) nicht Minuten nachmischen.
            const size_t frames = size_t(std::min<uint64_t>(due - done, mixer_.rate()));
            std::vector<int16_t> scratch(frames * 2);
            mixer_.render(scratch.data(), frames);
            done = due;
        }
        sleep_ms(10);
    }
}

}  // namespace silver

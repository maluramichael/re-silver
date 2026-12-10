#include "showcase_record.h"

#include <cstdio>
#include <stdexcept>

#include "audio/mixer.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "platform/os.h"

namespace silver {
namespace {

std::string quoted(const std::string& s) {
    return '"' + s + '"';
}

#ifdef _WIN32
// ffmpeg ohne Konsolenfenster (silver.exe hat keine) und mit niedriger Priorität; stdout und stderr ins Log. input:
// Schreibende seiner Standardeingabe, nullptr wenn es keine braucht.
HANDLE start_ffmpeg(const std::string& args, const std::string& log, HANDLE* input) {
    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
    const HANDLE out = CreateFileA(log.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                   OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE read = nullptr, write = nullptr;
    if (input && CreatePipe(&read, &write, &inherit, 1 << 22)) SetHandleInformation(write, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = read;
    si.hStdOutput = si.hStdError = out;
    PROCESS_INFORMATION pi = {};
    std::string line = "ffmpeg -hide_banner -loglevel warning -y " + args;
    const BOOL ok = CreateProcessA(nullptr, &line[0], nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi);
    if (read) CloseHandle(read);
    CloseHandle(out);
    if (!ok) {
        if (write) CloseHandle(write);
        throw std::runtime_error("Aufnahme: ffmpeg lässt sich nicht starten (im PATH?)");
    }
    CloseHandle(pi.hThread);
    if (input) *input = write;
    return pi.hProcess;
}

bool wait_ffmpeg(HANDLE process) {
    DWORD code = 1;
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    return code == 0;
}
#else
std::string ffmpeg_command(const std::string& args, const std::string& log) {
    return "ffmpeg -hide_banner -loglevel warning -y " + args + " 2>>" + quoted(log);
}
#endif

}  // namespace

ShowcaseRecorder::ShowcaseRecorder(const std::string& path, const VideoFormat& format)
    : path_(path),
      video_(path + ".video.mkv"),
      audio_(path + ".audio.s16le"),
      log_(path + ".ffmpeg.log"),
      samples_(size_t(format.rate / uint32_t(format.fps)) * 2),
      rate_(format.rate),
      pcm_(audio_, std::ios::binary) {
    std::remove(log_.c_str());
    const std::string args = "-f rawvideo -pixel_format bgr0 -video_size " + std::to_string(format.width) + "x" +
                             std::to_string(format.height) + " -framerate " + std::to_string(format.fps) +
                             " -i - -c:v libx264 -preset fast -crf 18 -threads 12"
                             " -pix_fmt yuv420p " +
                             quoted(video_);
    if (!pcm_) throw std::runtime_error("Aufnahme: kann nicht schreiben: " + audio_);
#ifdef _WIN32
    process_ = start_ffmpeg(args, log_, &pipe_);
#else
    pipe_ = popen(ffmpeg_command(args, log_).c_str(), "w");
    if (!pipe_) throw std::runtime_error("Aufnahme: ffmpeg lässt sich nicht starten");
#endif
}

ShowcaseRecorder::~ShowcaseRecorder() {
    try {
        finish();
    } catch (const std::exception& e) {  // Abbruch mit anderem Fehler: der gilt
        log_line("%s", e.what());
    }
}

void ShowcaseRecorder::frame(const Surface& screen, Mixer& mixer) {
    const char* data = reinterpret_cast<const char*>(screen.pixels());
    size_t left = size_t(screen.width()) * screen.height() * 4;
#ifdef _WIN32
    while (left) {
        DWORD done = 0;
        if (!WriteFile(pipe_, data, DWORD(left), &done, nullptr))
            throw std::runtime_error("Aufnahme: ffmpeg nimmt keine Bilder mehr an, siehe " + log_);
        data += done, left -= done;
    }
#else
    if (std::fwrite(data, 1, left, static_cast<std::FILE*>(pipe_)) != left)
        throw std::runtime_error("Aufnahme: ffmpeg nimmt keine Bilder mehr an, siehe " + log_);
#endif
    mixer.render(samples_.data(), samples_.size() / 2);
    if (!pcm_.write(reinterpret_cast<const char*>(samples_.data()), samples_.size() * sizeof(int16_t)))
        throw std::runtime_error("Aufnahme: Platte voll? " + audio_);
    ++frames_;
}

void ShowcaseRecorder::skip(Mixer& mixer) {
    mixer.render(samples_.data(), samples_.size() / 2);
}

void ShowcaseRecorder::close_video() {
    pcm_.close();
    if (!pipe_) return;
#ifdef _WIN32
    CloseHandle(pipe_);
    pipe_ = nullptr;
    const bool ok = wait_ffmpeg(process_);
#else
    const bool ok = pclose(static_cast<std::FILE*>(pipe_)) == 0;
    pipe_ = nullptr;
#endif
    if (!ok) throw std::runtime_error("Aufnahme: ffmpeg (Bild) gescheitert, siehe " + log_);
}

void ShowcaseRecorder::finish() {
    if (!pipe_) return;
    close_video();
    const std::string args = "-i " + quoted(video_) + " -f s16le -ar " + std::to_string(rate_) + " -ac 2 -i " +
                             quoted(audio_) + " -c:v copy -c:a aac -b:a 192k -movflags +faststart " + quoted(path_);
#ifdef _WIN32
    const bool ok = wait_ffmpeg(start_ffmpeg(args, log_, nullptr));
#else
    std::FILE* mux = popen(ffmpeg_command(args, log_).c_str(), "w");
    const bool ok = mux && pclose(mux) == 0;
#endif
    if (!ok) throw std::runtime_error("Aufnahme: ffmpeg (Zusammensetzen) gescheitert, siehe " + log_);
    std::remove(video_.c_str());
    std::remove(audio_.c_str());
}

}  // namespace silver

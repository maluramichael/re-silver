#include "video/converted_video.h"

#include <stdexcept>

#include "assets/game_data.h"
#include "core/file.h"

namespace silver {

std::string converted_video_path(const GameData& data, const std::string& rel, const std::string& dir) {
    std::string r = rel;
    for (char& c : r)
        if (c == '\\') c = '/';
    const size_t slash = r.rfind('/');
    const std::string name = slash == std::string::npos ? r : r.substr(slash + 1);
    const std::string folder = slash == std::string::npos ? "" : r.substr(0, slash + 1);
    if (!dir.empty()) return path_join(dir, name);
    return data.path(folder + "re-silver/" + name);
}

MjpegAvi::MjpegAvi(ByteView file) : file_(file), avi_(parse_avi(file)) {
    for (size_t i = 0; i < avi_.streams.size(); ++i) {
        const AviStream& s = avi_.streams[i];
        if (s.type == "vids" && video_ < 0) video_ = int(i);
        if (s.type == "auds" && audio_ < 0) audio_ = int(i);
    }
    if (video_ < 0) throw std::runtime_error("AVI: kein Videostrom");
    const AviStream& v = video();
    if (v.bmp_compression != "MJPG" && v.handler != "MJPG")
        throw std::runtime_error("AVI: Bild ist " + v.bmp_compression + ", erwartet MJPG (gewandelte Fassung)");
    if (v.chunks.empty()) throw std::runtime_error("AVI: keine Bilder");
}

const std::vector<uint32_t>& MjpegAvi::frame(size_t i) {
    const std::vector<AviChunk>& chunks = video().chunks;
    if (i >= chunks.size()) i = chunks.size() - 1;
    // Leere Blöcke wiederholen das vorige Bild: zum letzten Block mit Inhalt zurückgehen.
    size_t k = i;
    while (k > 0 && chunks[k].size == 0) --k;
    if (k != current_) {
        if (chunks[k].size == 0) throw std::runtime_error("AVI: erstes Bild leer");
        jpeg_.decode(file_.sub(chunks[k].offset, chunks[k].size), pixels_);
        if (jpeg_.width() != width() || jpeg_.height() != height())
            throw std::runtime_error("AVI: JPEG-Maße passen nicht zum Film");
        current_ = k;
    }
    return pixels_;
}

}  // namespace silver

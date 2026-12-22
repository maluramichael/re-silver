#pragma once
#include <ogg/ogg.h>
#include <theora/theoradec.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/bytes.h"
#include "video/converted_video.h"

namespace silver {

// The GOG releases ship every AVI movie a second time as Ogg Theora (intro/<name>.ogv, checked in the German,
// English and Russian 1.23: same size and number of frames, docs/module-video.md). This reads the picture of such a
// file with libtheora; the sound stays the one of the AVI. The Vorbis stream in the file is skipped.
class TheoraFilm : public FilmPicture {
public:
    // Throws if the file holds no Theora stream. The data must outlive the object.
    explicit TheoraFilm(ByteView file);
    ~TheoraFilm() override;
    TheoraFilm(const TheoraFilm&) = delete;
    TheoraFilm& operator=(const TheoraFilm&) = delete;
    TheoraFilm(TheoraFilm&&) = delete;
    TheoraFilm& operator=(TheoraFilm&&) = delete;

    int width() const override { return int(info_.pic_width); }
    int height() const override { return int(info_.pic_height); }
    size_t frame_count() const override { return frames_; }
    double frames_per_second() const;
    // Delta frames need every frame before them: going back starts again at the first frame.
    const std::vector<uint32_t>& frame(size_t i) override;

private:
    bool next_page(ogg_page& page);
    bool next_packet(ogg_packet& packet);
    void rewind();
    void convert();
    void close();

    ByteView file_;
    size_t read_ = 0;  // bytes of file_ handed to the Ogg reader
    ogg_sync_state sync_{};
    ogg_stream_state stream_{};
    int serial_ = 0;
    th_info info_{};
    th_dec_ctx* dec_ = nullptr;
    size_t frames_ = 0;
    size_t next_ = 0;  // frames decoded since the start
    std::vector<uint32_t> pixels_;
};

}  // namespace silver

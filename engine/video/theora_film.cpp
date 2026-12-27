#include "video/theora_film.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace silver {
namespace {

constexpr size_t kReadStep = 65536;
constexpr uint32_t kMaxSide = 4096;  // as in the other films; the headers can name more than a million
constexpr int kHeaderPackets = 3;    // identification, comment, setup (Theora specification, section 6)

// Granule position of the last page of a stream, walking the page headers (RFC 3533); -1 if there is none.
int64_t last_granule(ByteView file, uint32_t serial) {
    int64_t last = -1;
    size_t at = 0;
    while (at + 27 <= file.size && std::memcmp(file.data + at, "OggS", 4) == 0) {
        const uint8_t* h = file.data + at;
        const size_t segments = h[26];
        if (at + 27 + segments > file.size) break;
        size_t body = 0;
        for (size_t i = 0; i < segments; ++i) body += h[27 + i];
        uint64_t granule = 0;
        uint32_t page_serial = 0;
        for (int i = 7; i >= 0; --i) granule = granule << 8 | h[6 + i];
        for (int i = 3; i >= 0; --i) page_serial = page_serial << 8 | h[14 + i];
        at += 27 + segments + body;
        if (at > file.size) break;  // cut off: the page does not count
        if (page_serial == serial && int64_t(granule) >= 0) last = int64_t(granule);
    }
    return last;
}

uint32_t clamp8(int v) {
    return uint32_t(v < 0 ? 0 : v > 255 ? 255 : v);
}

}  // namespace

TheoraFilm::TheoraFilm(ByteView file) : file_(file) {
    ogg_sync_init(&sync_);
    th_info_init(&info_);
    th_comment comment;
    th_comment_init(&comment);
    th_setup_info* setup = nullptr;
    // Every stream of the file starts with its own first page; take the one Theora accepts.
    ogg_page page;
    bool found = false;
    while (!found && next_page(page) && ogg_page_bos(&page)) {
        ogg_stream_state probe;
        ogg_stream_init(&probe, ogg_page_serialno(&page));
        ogg_stream_pagein(&probe, &page);
        ogg_packet packet;
        if (ogg_stream_packetout(&probe, &packet) == 1 && th_decode_headerin(&info_, &comment, &setup, &packet) > 0) {
            serial_ = ogg_page_serialno(&page);
            found = true;
        }
        ogg_stream_clear(&probe);
    }
    ogg_stream_init(&stream_, serial_);
    if (found) {
        // Comment and setup header from the stream's own pages.
        read_ = 0;
        ogg_sync_reset(&sync_);
        ogg_packet packet;
        found = next_packet(packet);  // identification, already read
        for (int i = 1; found && i < kHeaderPackets; ++i)
            found = next_packet(packet) && th_decode_headerin(&info_, &comment, &setup, &packet) > 0;
    }
    found = found && info_.frame_width <= kMaxSide && info_.frame_height <= kMaxSide;
    if (found) dec_ = th_decode_alloc(&info_, setup);
    th_setup_free(setup);
    th_comment_clear(&comment);
    if (dec_) {
        const int64_t granule = last_granule(file_, uint32_t(serial_));
        if (granule >= 0) frames_ = size_t(th_granule_frame(dec_, granule) + 1);
    }
    if (!frames_ || !info_.pic_width || !info_.pic_height) {
        close();
        throw std::runtime_error("Ogg: no playable Theora stream");
    }
    pixels_.assign(size_t(info_.pic_width) * size_t(info_.pic_height), 0);
    rewind();
}

TheoraFilm::~TheoraFilm() {
    close();
}

void TheoraFilm::close() {
    if (dec_) th_decode_free(dec_);
    dec_ = nullptr;
    th_info_clear(&info_);
    ogg_stream_clear(&stream_);
    ogg_sync_clear(&sync_);
}

double TheoraFilm::frames_per_second() const {
    return info_.fps_denominator ? double(info_.fps_numerator) / info_.fps_denominator : 0;
}

bool TheoraFilm::next_page(ogg_page& page) {
    while (ogg_sync_pageout(&sync_, &page) != 1) {
        const size_t n = std::min(kReadStep, file_.size - read_);
        if (!n) return false;
        char* buffer = ogg_sync_buffer(&sync_, long(n));
        if (!buffer) return false;
        std::memcpy(buffer, file_.data + read_, n);
        ogg_sync_wrote(&sync_, long(n));
        read_ += n;
    }
    return true;
}

// Next packet of the Theora stream.
bool TheoraFilm::next_packet(ogg_packet& packet) {
    for (;;) {
        const int r = ogg_stream_packetout(&stream_, &packet);
        if (r == 1) return true;
        if (r == 0) {
            ogg_page page;
            if (!next_page(page)) return false;
            if (ogg_page_serialno(&page) == serial_) ogg_stream_pagein(&stream_, &page);
        }
    }
}

// Back to the first picture packet.
void TheoraFilm::rewind() {
    read_ = 0;
    next_ = 0;
    ogg_sync_reset(&sync_);
    ogg_stream_reset(&stream_);
    ogg_packet packet;
    for (int i = 0; i < kHeaderPackets; ++i) next_packet(packet);
}

const std::vector<uint32_t>& TheoraFilm::frame(size_t i) {
    i = std::min(i, frames_ - 1);
    if (i + 1 < next_) rewind();
    bool fresh = false;
    ogg_packet packet;
    // One packet per frame, a repeated frame as an empty one: so in all GOG files (packets = frames of the granule
    // position). ponytail: a file that leaves repeated frames out (ffmpeg 7 does) would run ahead by those frames;
    // count by granule position if such files ever matter.
    while (next_ <= i && next_packet(packet)) {
        // TH_DUPFRAME and a broken packet both leave the previous picture.
        if (th_decode_packetin(dec_, &packet, nullptr) == 0) fresh = true;
        ++next_;
    }
    if (fresh) convert();
    return pixels_;
}

// Y'CbCr in video range with the BT.601 matrix, chroma repeated (nearest neighbour).
void TheoraFilm::convert() {
    th_ycbcr_buffer planes;
    if (th_decode_ycbcr_out(dec_, planes) != 0) return;
    const int xdec = info_.pixel_fmt & 1 ? 0 : 1;
    const int ydec = info_.pixel_fmt & 2 ? 0 : 1;
    uint32_t* out = pixels_.data();
    for (int y = 0; y < height(); ++y) {
        const int fy = y + int(info_.pic_y);
        const uint8_t* luma = planes[0].data + fy * planes[0].stride + info_.pic_x;
        const uint8_t* cb = planes[1].data + (fy >> ydec) * planes[1].stride;
        const uint8_t* cr = planes[2].data + (fy >> ydec) * planes[2].stride;
        for (int x = 0; x < width(); ++x) {
            const int cx = (x + int(info_.pic_x)) >> xdec;
            const int c = 298 * (luma[x] - 16) + 128, d = cb[cx] - 128, e = cr[cx] - 128;
            *out++ = clamp8((c + 409 * e) >> 8) << 16 | clamp8((c - 100 * d - 208 * e) >> 8) << 8 |
                     clamp8((c + 516 * d) >> 8);
        }
    }
}

}  // namespace silver

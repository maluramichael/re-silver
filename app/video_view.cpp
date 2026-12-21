#include "video_view.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "assets/game_data.h"
#include "assets/script.h"
#include "audio/audio_device.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "platform/clock.h"
#include "video/room_anim.h"
#include "video/video_audio.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : s)
        if (c == '\\') c = '/';
    return s;
}

bool ends_with(const std::string& s, const std::string& end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

}  // namespace

VideoView::VideoView(const GameData& data, const std::string& rel, bool loop, bool allow_room,
                     const std::string& video_dir)
    : data_(data), rel_(lower(rel)), loop_(loop) {
    file_.reset(new MappedFile(data.path(rel)));
    if (ends_with(rel_, ".smk")) {
        smk_.reset(new SmackerDecoder(file_->view()));
        smk_->set_audio_callback([this](const PcmBlock& b) { on_audio(b); });
        smk_->next_frame(loop_);
        frames_shown_ = 1;
        const SmackerHeader& h = smk_->header();
        log_line("Film %s: SMK%d %ux%u, %u Bilder, %.2f ms je Bild, Flags %u%s", rel.c_str(), h.version, h.width,
                 h.height, h.frames, h.frame_ms(), h.flags, h.has_ring_frame() ? " (Ringbild)" : "");
        if (allow_room) setup_room(data, rel_);
    } else if (ends_with(rel_, ".avi")) {
        avi_.reset(new AviFile(parse_avi(file_->view())));
        const AviMainHeader& h = avi_->header;
        log_line("Film %s: AVI %ux%u, %u Bilder, %u us je Bild, %zu Ströme", rel.c_str(), h.width, h.height,
                 h.total_frames, h.micro_sec_per_frame, avi_->streams.size());
        for (size_t i = 0; i < avi_->streams.size(); ++i) {
            const AviStream& s = avi_->streams[i];
            log_line("  Strom %zu: %s %s, %zu Blöcke", i, s.type.c_str(), s.handler.c_str(), s.chunks.size());
            if (s.type == "auds" && audio_stream_ < 0) audio_avi_ = avi_.get(), audio_stream_ = int(i);
        }
        avi_frames_ = avi_->streams.empty() ? 0 : avi_->streams[0].chunks.size();
        // Gewandelte Fassung (tools/convert-videos.ps1): nur nehmen, wenn sie lesbar ist und Bildzahl und Maße
        // des Originals hat.
        const std::string conv = converted_video_path(data, rel_, video_dir);
        if (file_exists(conv)) {
            try {
                conv_file_.reset(new MappedFile(conv));
                mjpeg_.reset(new MjpegAvi(conv_file_->view()));
                if (mjpeg_->frame_count() != avi_frames_ || mjpeg_->width() != int(h.width) ||
                    mjpeg_->height() != int(h.height))
                    throw std::runtime_error("passt nicht zum Original (" + std::to_string(mjpeg_->frame_count()) +
                                             " Bilder, " + std::to_string(mjpeg_->width()) + "x" +
                                             std::to_string(mjpeg_->height()) + ")");
                mjpeg_->frame(0);
                const JpegDecoder& d = mjpeg_->decoder();
                log_line("  gewandelte Fassung %s: MJPEG, %zu Bilder, %d Komponenten, Abtastung %dx%d/%dx%d",
                         conv.c_str(), mjpeg_->frame_count(), d.components(), d.sampling_h(0), d.sampling_v(0),
                         d.components() > 1 ? d.sampling_h(1) : 1, d.components() > 1 ? d.sampling_v(1) : 1);
                if (mjpeg_->audio_stream() >= 0) {
                    audio_avi_ = &mjpeg_->avi();
                    audio_stream_ = mjpeg_->audio_stream();
                }
            } catch (const std::exception& e) {
                log_line("  gewandelte Fassung %s unbrauchbar: %s", conv.c_str(), e.what());
                mjpeg_.reset();
                conv_file_.reset();
                audio_avi_ = nullptr;
                audio_stream_ = -1;
                for (size_t i = 0; i < avi_->streams.size() && audio_stream_ < 0; ++i)
                    if (avi_->streams[i].type == "auds") audio_avi_ = avi_.get(), audio_stream_ = int(i);
            }
        } else {
            log_line("  keine gewandelte Fassung (%s): ohne Bild, siehe tools/convert-videos.ps1", conv.c_str());
        }
        if (audio_stream_ >= 0) {
            const MappedFile& f = audio_avi_ == avi_.get() ? *file_ : *conv_file_;
            avi_audio_.reset(new AviAudioDecoder(f.view(), audio_avi_->streams[size_t(audio_stream_)], audio_stream_));
        }
    } else {
        throw std::runtime_error("-video: nur .smk und .avi");
    }
}

VideoView::~VideoView() {
    if (audio_blocks_)
        log_line("Ton: %u Blöcke, %llu Abtastwerte je Kanal, Spitze %d, %s", audio_blocks_, audio_frames_, audio_peak_,
                 audio_ ? "an engine/audio übergeben" : "verworfen (kein Tongerät)");
    if (audio_)
        log_line("Filmton: %.2f s übergeben, %.2f s gemischt, %u Aussetzer", audio_->pushed_seconds(),
                 audio_->played_seconds(), audio_->underruns());
    if (decoded_) log_line("MJPEG: %u Bilder dekodiert, im Mittel %.2f ms", decoded_, decode_ms_ / decoded_);
    audio_.reset();  // Stimme beenden, solange der Mischer noch lebt
    device_.reset();
}

void VideoView::start_audio(HWND window) {
    try {
        device_.reset(new AudioDevice(window, data_));
        start_audio(*device_, true);
    } catch (const std::exception& e) {
        audio_.reset();
        out_ = nullptr;
        device_.reset();
        log_line("Filmton aus: %s", e.what());
    }
}

void VideoView::start_audio(AudioDevice& device, bool sync_picture) {
    out_ = &device;
    sync_picture_ = sync_picture;
    audio_.reset(new VideoAudio(device.mixer(), device.latency_seconds()));
    log_line("Filmton über engine/audio (%s, Vorlauf %.0f ms)", device.has_output() ? "DirectSound" : "still",
             device.latency_seconds() * 1000.0);
}

void VideoView::on_audio(const PcmBlock& b) {
    for (size_t i = 0; i < b.frames * size_t(b.channels); ++i)
        audio_peak_ = std::max(audio_peak_, std::abs(int(b.samples[i])));
    if (audio_blocks_ < 3)
        log_line("Ton: Spur %d, %u Hz, %d Kanäle, %zu Werte ab %.3f s", b.track, b.sample_rate, b.channels, b.frames,
                 b.start_seconds);
    ++audio_blocks_;
    audio_frames_ += b.frames;
    if (audio_) audio_->push(b);
}

// Raumanimation: Raum = Ordner der Datei (levels/<gebiet>/<raum>/<name>.smk), Lage aus dem Raumskript.
void VideoView::setup_room(const GameData& data, const std::string& rel) {
    if (rel.compare(0, 7, "levels/") != 0) return;
    size_t a = rel.find('/', 7);
    size_t b = a == std::string::npos ? a : rel.find('/', a + 1);
    if (b == std::string::npos || rel.find('/', b + 1) != std::string::npos) return;
    const std::string room = rel.substr(7, b - 7);
    const std::string room_name = rel.substr(a + 1, b - a - 1);
    std::string anim = rel.substr(b + 1);
    anim = anim.substr(0, anim.size() - 4);
    const std::string sct = data.path("levels/" + room + "/" + room_name + ".sct");
    if (!file_exists(sct) || !file_exists(data.room_pak(room))) return;
    std::vector<uint8_t> sfile = read_file(sct);
    ScriptFile script = parse_script({sfile.data(), sfile.size()});
    for (const RoomAnimPlacement& p : find_room_anims(script)) {
        if (lower(p.name) != anim || p.x < 0 || p.y < 0) continue;
        pak_file_ = read_file(data.room_pak(room));
        pak_.reset(new RoomPak(parse_room_pak({pak_file_.data(), pak_file_.size()})));
        anim_x_ = p.x;
        anim_y_ = p.y;
        // Ausschnitt so, dass die Animation in der Mitte der 640x480-Ansicht liegt, am Rand begrenzt.
        const IndexedImage& bg = pak_->background.image;
        scroll_x_ = std::max(0, std::min(bg.width - 640, anim_x_ + smk_->width() / 2 - 320));
        scroll_y_ = std::max(0, std::min(bg.height - 480, anim_y_ + smk_->display_height() / 2 - 240));
        log_line("Raumanimation %s in %s bei %d,%d (SMACKER_X/Y aus Skript %u), Ausschnitt ab %d,%d", anim.c_str(),
                 room.c_str(), p.x, p.y, p.script, scroll_x_, scroll_y_);
        return;
    }
}

// Ton bis zur Filmzeit until dekodieren und übergeben; false, wenn der Tonstrom zu Ende ist.
bool VideoView::feed_avi_audio(double until) {
    const double rate = audio_avi_->streams[size_t(audio_stream_)].sample_rate;
    while (double(avi_audio_->frames_done()) < until * rate) {
        if (!avi_audio_->next([this](const PcmBlock& b) { on_audio(b); })) {
            if (audio_) audio_->finish();
            return false;
        }
    }
    return true;
}

void VideoView::seek(double s) {
    if (s <= 0) return;
    base_ = -s;
    if (avi_audio_) {
        // Ton bis zur Sprungstelle überspringen (ohne Rückruf), die Tonuhr beginnt dann bei audio_start_.
        const double rate = audio_avi_->streams[size_t(audio_stream_)].sample_rate;
        while (double(avi_audio_->frames_done()) < s * rate && avi_audio_->next(PcmCallback())) {
        }
        audio_start_ = double(avi_audio_->frames_done()) / rate;
    }
    log_line("Sprung auf %.2f s (Ton ab %.3f s)", s, audio_start_);
}

void VideoView::restart_avi(double wall) {
    base_ = wall;
    audio_start_ = 0;
    avi_frame_ = 0;
    if (avi_audio_) avi_audio_->rewind();
    if (out_) audio_.reset(new VideoAudio(out_->mixer(), out_->latency_seconds()));
    if (mjpeg_) mjpeg_->frame(0);
}

double VideoView::duration() const {
    if (smk_) return smk_->frame_count() * smk_->frame_ms() / 1000.0;
    const double fps = avi_ && !avi_->streams.empty() ? avi_->streams[0].frames_per_second() : 0;
    return fps > 0 ? double(avi_frames_) / fps : 0;
}

bool VideoView::update(double wall_total) {
    if (finished_) return false;
    const double wall = wall_total - base_;
    if (smk_) {
        // Smacker: Ton kommt mit jedem Bild (kein Vorausdekodieren ohne zweiten Dekoder), deshalb läuft das Bild
        // nach der Wanduhr und der Ton geht nur mit. Kein Film von Silver hat Smacker-Ton (docs/module-video.md).
        const long long target = (long long)(wall * 1000.0 / smk_->frame_ms()) + 1;
        bool changed = false;
        while (frames_shown_ < target) {
            if (!smk_->next_frame(loop_)) {
                finished_ = true;
                if (audio_) audio_->finish();
                log_line("Film zu Ende nach %lld Bildern", frames_shown_);
                break;
            }
            ++frames_shown_;
            changed = true;
        }
        return changed;
    }
    if (avi_) {
        // AVI: Uhr am Ton, wenn er läuft (video/video_audio.h), sonst Wanduhr. Ton eine halbe Sekunde voraus
        // dekodieren, damit die Tonquelle nicht leer läuft.
        const double t = audio_ && sync_picture_ ? audio_start_ + audio_->clock(wall - audio_start_) : wall;
        if (avi_audio_) feed_avi_audio(t + 0.5);
        size_t frame = size_t(t * avi_->streams[0].frames_per_second());
        if (frame >= avi_frames_) {
            if (loop_) {
                restart_avi(wall_total);
                return true;
            }
            log_line("Film zu Ende nach %.2f s", t);
            finished_ = true;
            frame = avi_frames_ ? avi_frames_ - 1 : 0;
        }
        const bool changed = frame != avi_frame_;
        avi_frame_ = frame;
        if (changed && mjpeg_) {
            const double a = now_seconds();
            mjpeg_->frame(avi_frame_);
            decode_ms_ += (now_seconds() - a) * 1000.0;
            ++decoded_;
        }
        return changed;
    }
    return false;
}

void VideoView::draw(Surface& s) const {
    if (smk_) {
        const IndexedImage& img = smk_->image();
        if (pak_) {
            s.blit(pak_->background.image, pak_->background.palette, -scroll_x_, -scroll_y_);
            s.blit(img, smk_->palette(), anim_x_ - scroll_x_, anim_y_ - scroll_y_);
        } else {
            s.clear(0);
            s.blit(img, smk_->palette(), (s.width() - img.width) / 2, (s.height() - img.height) / 2);
        }
        return;
    }
    if (mjpeg_) {
        // Gewandelte Fassung: Bild mittig (Pixel schon 0x00RRGGBB), am Rand geschnitten. update() hat das Bild
        // schon dekodiert, frame() liefert es dann ohne neue Arbeit.
        s.clear(0);
        const std::vector<uint32_t>& px = mjpeg_->frame(avi_frame_);
        const int w = mjpeg_->width(), h = mjpeg_->height();
        const int x0 = (s.width() - w) / 2, y0 = (s.height() - h) / 2;
        const int xa = std::max(0, -x0), xb = std::min(w, s.width() - x0);
        for (int y = std::max(0, -y0); y < h && y + y0 < s.height(); ++y) {
            if (xb > xa)
                std::memcpy(s.pixels() + size_t(y + y0) * size_t(s.width()) + size_t(x0 + xa),
                            px.data() + size_t(y) * size_t(w) + size_t(xa), size_t(xb - xa) * 4);
        }
        return;
    }
    if (avi_) {
        // Platzhalter ohne gewandelte Fassung: Bildfläche des Films dunkel, darunter der Fortschritt.
        const AviMainHeader& h = avi_->header;
        s.clear(0);
        const int x = (s.width() - int(h.width)) / 2, y = (s.height() - int(h.height)) / 2;
        s.fill_rect(x, y, int(h.width), int(h.height), rgb(24, 24, 32));
        const int len = std::max<int>(1, int(avi_frames_));
        s.fill_rect(x, y + int(h.height) + 8, int(h.width), 6, rgb(60, 60, 60));
        s.fill_rect(x, y + int(h.height) + 8, int(int64_t(h.width) * int64_t(avi_frame_ + 1) / len), 6,
                    rgb(200, 180, 90));
    }
}

}  // namespace silver

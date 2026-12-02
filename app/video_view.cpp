#include "video_view.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <stdexcept>

#include "assets/game_data.h"
#include "assets/script.h"
#include "core/log.h"
#include "gfx/surface.h"
#include "video/room_anim.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : s) if (c == '\\') c = '/';
    return s;
}

bool ends_with(const std::string& s, const std::string& end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

}  // namespace

VideoView::VideoView(const GameData& data, const std::string& rel, bool loop, bool allow_room)
    : rel_(lower(rel)), loop_(loop) {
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
            if (s.type == "auds" && !avi_audio_) avi_audio_.reset(new AviAudioDecoder(file_->view(), s, int(i)));
            if (s.type == "vids")
                log_line("  Video %s wird noch nicht dekodiert (Indeo 3, docs/module-video.md)",
                         s.bmp_compression.c_str());
        }
    } else {
        throw std::runtime_error("-video: nur .smk und .avi");
    }
}

VideoView::~VideoView() {
    if (audio_blocks_)
        log_line("Ton: %u Blöcke, %llu Abtastwerte je Kanal, Spitze %d (verworfen, engine/audio fehlt noch)",
                 audio_blocks_, audio_frames_, audio_peak_);
}

void VideoView::on_audio(const PcmBlock& b) {
    // Vorerst verworfen: nur zählen und die ersten Blöcke ins Log.
    for (size_t i = 0; i < b.frames * size_t(b.channels); ++i) audio_peak_ = std::max(audio_peak_, std::abs(int(b.samples[i])));
    if (audio_blocks_ < 3)
        log_line("Ton: Spur %d, %u Hz, %d Kanäle, %zu Werte ab %.3f s", b.track, b.sample_rate, b.channels, b.frames,
                 b.start_seconds);
    ++audio_blocks_;
    audio_frames_ += b.frames;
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

bool VideoView::update(double t) {
    if (finished_) return false;
    if (smk_) {
        const long long target = (long long)(t * 1000.0 / smk_->frame_ms()) + 1;
        bool changed = false;
        while (frames_shown_ < target) {
            if (!smk_->next_frame(loop_)) {
                finished_ = true;
                log_line("Film zu Ende nach %lld Bildern", frames_shown_);
                break;
            }
            ++frames_shown_;
            changed = true;
        }
        return changed;
    }
    if (avi_) {
        const AviStream& v = avi_->streams[0];
        size_t frame = size_t(t * v.frames_per_second());
        if (avi_audio_) {
            // Ton bis etwas vor die Bildzeit dekodieren (so würde er einem Tonpuffer zugeführt).
            while (double(avi_audio_->frames_done()) < (t + 0.5) * avi_->streams[1].sample_rate &&
                   avi_audio_->next([this](const PcmBlock& b) { on_audio(b); })) {
            }
        }
        if (frame >= v.length) {
            if (loop_) {
                frame = 0;
            } else {
                finished_ = true;
                log_line("Film zu Ende");
            }
        }
        bool changed = frame != avi_frame_;
        avi_frame_ = std::min<size_t>(frame, v.length ? v.length - 1 : 0);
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
    if (avi_) {
        // Platzhalter: Bildfläche des Films dunkel, darunter der Fortschritt.
        const AviMainHeader& h = avi_->header;
        s.clear(0);
        const int x = (s.width() - int(h.width)) / 2, y = (s.height() - int(h.height)) / 2;
        s.fill_rect(x, y, int(h.width), int(h.height), rgb(24, 24, 32));
        const int len = std::max<int>(1, int(avi_->streams[0].length));
        s.fill_rect(x, y + int(h.height) + 8, int(h.width), 6, rgb(60, 60, 60));
        s.fill_rect(x, y + int(h.height) + 8, int(int64_t(h.width) * int64_t(avi_frame_ + 1) / len), 6,
                    rgb(200, 180, 90));
    }
}

}  // namespace silver

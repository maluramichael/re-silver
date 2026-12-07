#include "ui/credits.h"

#include <algorithm>
#include <cstring>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/surface.h"

namespace silver::ui {
namespace {

constexpr int kWidth = 640, kHeight = 480;
constexpr int kLeftColumn = 64;        // x ohne Mitte und Spalte (0x49b340)
constexpr size_t kTextColours = 0x60;  // 32 Farben am Anfang der Palette

CreditsScript load_script(const GameData& data) {
    try {
        const std::vector<uint8_t> exe = read_file(path_join(data.root(), "silver.exe"));
        CreditsScript s = parse_exe_credits({exe.data(), exe.size()});
        for (const CreditsPicture& p : s.pictures)
            if (!file_exists(data.path("levels/credit/" + p.file)))
                throw std::runtime_error("Bildtabelle passt nicht zu levels/credit");
        return s;
    } catch (const std::exception& e) {
        log_line("Abspann ohne Text, nur Bilder: %s", e.what());
        return pictures_only_credits();
    }
}

}  // namespace

Credits::Credits(const GameData& data) : script_(load_script(data)) {
    for (const CreditsPicture& p : script_.pictures) {
        const std::vector<uint8_t> file = read_file(data.path("levels/credit/" + p.file));
        pictures_.push_back(parse_raw({file.data(), file.size()}));  // Aufbau wie .raw (0x49ae00, belegt)
    }
    font_ = SpriteSet(read_file(data.path("sprites/font.spr")), "font");
    int tallest = 4;
    for (int c = 32; c < 256 && font_.valid(c); ++c) tallest = std::max(tallest, font_.frame(c).height);
    line_height_ = tallest + 12;
    for (const CreditsOp& op : script_.ops) has_text_ = has_text_ || op.kind == CreditsOp::Kind::Text;
    shown_.assign(pictures_.size(), false);
    // Anfang: alles schwarz bis auf die Schriftfarben aus dem ersten Bild der Tabelle (0x49b0b0).
    std::memcpy(current_.rgb, pictures_.at(0).palette.rgb, kTextColours);
    visible_ = current_;
}

void Credits::tick() {
    if (done_) return;
    layout();
    if (done_) return;
    change_picture();
    if (steps_left_ > 0) step_fade();
    ++ticks_;
}

void Credits::layout() {
    lines_.clear();
    const int offset = ticks_ / 2;  // 0,5 Pixel je Bild, abgeschnitten
    size_t i = 0;
    // Zeilen oberhalb des Schirms überspringen; Befehle wirken dabei nicht.
    for (int y = -offset; y <= 0; ++i) {
        const CreditsOp& op = script_.ops.at(i);
        if (op.kind == CreditsOp::Kind::NewLine) y += line_height_;
        if (op.kind == CreditsOp::Kind::End) {
            done_ = true;
            return;
        }
    }
    const int limit = kHeight + line_height_;
    bool seen = false;  // nur die oberste Bildmarke zählt
    for (int y = -(offset % line_height_); y < limit; ++i) {
        const CreditsOp& op = script_.ops.at(i);
        switch (op.kind) {
            case CreditsOp::Kind::NewLine:
                y += line_height_;
                break;
            case CreditsOp::Kind::Centre:
                centred_ = true;
                in_column_ = false;
                break;
            case CreditsOp::Kind::Colour:
                colour_ = op.arg;
                break;
            case CreditsOp::Kind::Column:
                column_ = op.arg;
                in_column_ = true;
                centred_ = false;
                break;
            case CreditsOp::Kind::Picture: {
                const bool already = op.arg < 0 ? faded_out_ : bool(shown_.at(size_t(op.arg)));
                if (!seen && stage_ == 0 && !already) {
                    wanted_ = op.arg;
                    if (op.arg < 0)
                        faded_out_ = true;
                    else
                        shown_.at(size_t(op.arg)) = true;
                    stage_ = 1;
                }
                seen = true;
                break;
            }
            case CreditsOp::Kind::End:
                y = limit;
                break;
            case CreditsOp::Kind::Text: {
                const int x = centred_ ? kWidth / 2 - (text_width(op.text) >> 1) : in_column_ ? column_ : kLeftColumn;
                lines_.push_back({&op.text, x, y, colour_});
                break;
            }
        }
    }
}

void Credits::change_picture() {
    switch (stage_) {
        case 1: {  // altes Bild ausblenden
            Palette black;
            if (wanted_ >= 0) std::memcpy(black.rgb, current_.rgb, kTextColours);
            start_fade(black, wanted_ >= 0 ? 128 : 256);
            stage_ = 2;
            break;
        }
        case 2:
            if (steps_left_ == 0) {
                current_ = target_;
                stage_ = wanted_ >= 0 ? 3 : 0;
            }
            break;
        case 3:  // neues Bild einblenden
            background_ = wanted_;
            start_fade(pictures_.at(size_t(wanted_)).palette, 128);
            stage_ = 4;
            break;
        case 4:
            if (steps_left_ == 0) {
                current_ = target_;
                stage_ = 0;
            }
            break;
        default:
            break;
    }
}

void Credits::start_fade(const Palette& to, int steps) {
    target_ = to;
    steps_left_ = steps;
    for (int i = 0; i < 768; ++i) {
        value_[i] = int32_t(current_.rgb[i]) << 16;
        delta_[i] = ((int32_t(to.rgb[i]) << 16) - value_[i]) / steps;
    }
}

void Credits::step_fade() {
    if (--steps_left_ == 0) {
        visible_ = target_;
        return;
    }
    for (int i = 0; i < 768; ++i) {
        value_[i] += delta_[i];
        visible_.rgb[i] = uint8_t(value_[i] >> 16);
    }
}

int Credits::text_width(const std::string& text) const {
    int w = 0;
    for (char ch : text) {
        const int c = uint8_t(ch);
        if (font_.valid(c)) w += font_.frame(c).width + (c == ' ' ? 0 : 1);
    }
    return w;
}

void Credits::draw(Surface& s) const {
    IndexedImage frame;
    frame.width = kWidth, frame.height = kHeight;
    frame.pixels.assign(size_t(kWidth) * kHeight, 0);
    if (background_ >= 0) {
        const CreditsPicture& at = script_.pictures.at(size_t(background_));
        const IndexedImage& img = pictures_.at(size_t(background_)).image;
        const int w = std::min(img.width, kWidth - at.x), h = std::min(img.height, kHeight - at.y);
        for (int y = 0; y < h; ++y)
            std::memcpy(&frame.pixels[size_t(at.y + y) * kWidth + at.x], &img.pixels[size_t(y) * img.width], size_t(w));
    }
    for (const Line& line : lines_) {
        int pen = line.x;
        const std::string& text = *line.text;
        for (size_t i = 0; i < text.size(); ++i) {
            const int c = uint8_t(text[i]);
            if (!font_.valid(c)) continue;
            const SpriteFrame& f = font_.frame(c);
            if (c == ' ') {
                pen += f.width;
                continue;
            }
            const int left = pen + f.left, top = line.y + f.top;
            // Ein Zeichen, das seitlich hinausragt, entfällt ganz (0x4d8a60).
            if (left >= 0 && left + f.width < kWidth) {
                const SpriteImage& glyph = font_.image(c);
                for (int y = std::max(0, -top); y < glyph.image.height && top + y < kHeight; ++y)
                    for (int x = 0; x < glyph.image.width && left + x < kWidth; ++x) {
                        const size_t from = size_t(y) * glyph.image.width + x;
                        if (glyph.opaque[from])
                            frame.pixels[size_t(top + y) * kWidth + left + x] =
                                uint8_t(glyph.image.pixels[from] + line.colour);
                    }
            }
            pen += f.width + 1;
            // Ausgleich der Exe für font.spr vor einem Leerzeichen (0x4d02a0).
            if (i + 1 < text.size() && text[i + 1] == ' ') {
                if (c != 0 && std::strchr("wWmMnN", c)) pen -= 6;
                if (c == ';' || c == '.' || c == '\'') pen += 6;
            }
        }
    }
    s.clear(0);
    s.blit(frame, visible_, (s.width() - kWidth) / 2, (s.height() - kHeight) / 2);
}

}  // namespace silver::ui

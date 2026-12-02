#include "ui/sprite_anim.h"

#include <cmath>

namespace silver::ui {
namespace {
constexpr int32_t kRecordHeaderWords = 5;  // Bildzahl, Verzögerung, Indexzahl, erstes Bild, ?
}

SpriteAnimPlayer::SpriteAnimPlayer(const SpriteAnim& anim, size_t frame_count)
    : program_(anim.indices), frames_in_sheet_(frame_count), delay_(anim.delay ? anim.delay : 1) {
    restart();
}

void SpriteAnimPlayer::restart() {
    pc_ = 0;
    frame_ = -1;
    halted_ = false;
    tick_ = 0;
    tick_in_frame_ = 0;
    step();
}

void SpriteAnimPlayer::step() {
    // Höchstens so viele Befehle am Stück wie das Programm lang ist: eine Schleife ohne Bild hält an.
    for (size_t guard = 0; guard <= program_.size() + 1; ++guard) {
        if (pc_ >= program_.size()) {
            halted_ = true;
            return;
        }
        int32_t v = program_[pc_];
        if (v >= 0) {
            frame_ = size_t(v) < frames_in_sheet_ ? int(v) : -1;
            ++pc_;
            return;
        }
        if (v == -1) {
            if (pc_ + 1 >= program_.size()) {
                halted_ = true;
                return;
            }
            int32_t target = program_[pc_ + 1] - kRecordHeaderWords;
            if (target < 0 || size_t(target) >= program_.size()) {
                halted_ = true;
                return;
            }
            pc_ = size_t(target);
            continue;
        }
        if (v == -4) {
            halted_ = true;
            return;
        }
        // -7 und Unbekanntes: übergehen (ohne Argument, belegt nur für -7).
        unknown_.push_back(v);
        ++pc_;
    }
    halted_ = true;
}

void SpriteAnimPlayer::advance_ticks(uint64_t ticks) {
    while (ticks > 0 && !halted_) {
        uint64_t left = delay_ - tick_in_frame_;
        if (ticks < left) {
            tick_in_frame_ += ticks;
            tick_ += ticks;
            return;
        }
        ticks -= left;
        tick_ += left;
        tick_in_frame_ = 0;
        step();
    }
}

void SpriteAnimPlayer::set_time(double seconds) {
    uint64_t target = seconds <= 0 ? 0 : uint64_t(std::floor(seconds * kTicksPerSecond));
    if (target < tick_) restart();
    advance_ticks(target - tick_);
}

std::vector<int> SpriteAnimPlayer::sequence(const SpriteAnim& anim, size_t frame_count, size_t n) {
    SpriteAnimPlayer p(anim, frame_count);
    std::vector<int> out;
    out.push_back(p.frame());
    while (out.size() < n) {
        p.advance_ticks(p.delay());
        if (p.halted()) break;
        out.push_back(p.frame());
    }
    return out;
}

}  // namespace silver::ui

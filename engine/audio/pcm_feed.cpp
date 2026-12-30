#include "audio/pcm_feed.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace silver {

PcmFeed::PcmFeed(uint32_t rate, uint16_t channels) : rate_(rate), channels_(channels) {
    if (rate == 0 || channels < 1 || channels > 2) throw std::runtime_error("PcmFeed: Rate 0 oder Kanalzahl ungültig");
}

void PcmFeed::push(const int16_t* samples, size_t frames) {
    re::LockGuard guard(lock_);
    if (closed_) return;
    // Abgeholtes vorne wegwerfen, bevor der Puffer wächst.
    if (read_ > 0 && read_ >= data_.size() / 2) {
        data_.erase(data_.begin(), data_.begin() + std::ptrdiff_t(read_));
        read_ = 0;
    }
    data_.insert(data_.end(), samples, samples + frames * channels_);
    pushed_ += frames;
}

void PcmFeed::close() {
    re::LockGuard guard(lock_);
    closed_ = true;
}

bool PcmFeed::closed() const {
    re::LockGuard guard(lock_);
    return closed_;
}

uint64_t PcmFeed::frames_pushed() const {
    re::LockGuard guard(lock_);
    return pushed_;
}

uint64_t PcmFeed::frames_played() const {
    re::LockGuard guard(lock_);
    return played_;
}

size_t PcmFeed::queued() const {
    re::LockGuard guard(lock_);
    return (data_.size() - read_) / channels_;
}

uint32_t PcmFeed::underruns() const {
    re::LockGuard guard(lock_);
    return underruns_;
}

bool PcmFeed::drained() const {
    re::LockGuard guard(lock_);
    return closed_ && played_ >= pushed_;
}

size_t PcmFeed::pull(int16_t* out, size_t frames) {
    re::LockGuard guard(lock_);
    const size_t n = (std::min)(frames, (data_.size() - read_) / channels_);
    std::memcpy(out, data_.data() + read_, n * channels_ * sizeof(int16_t));
    read_ += n * channels_;
    return n;
}

void PcmFeed::set_played(uint64_t frames) {
    re::LockGuard guard(lock_);
    played_ = (std::min)(frames, pushed_);
}

void PcmFeed::add_underrun() {
    re::LockGuard guard(lock_);
    ++underruns_;
}

}  // namespace silver

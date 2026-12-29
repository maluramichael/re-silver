#include "coop/delta.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "core/bytes.h"

namespace silver::coop {

namespace {

constexpr size_t kBlock = 8;  // the shortest piece worth a copy

uint64_t block_at(const Bytes& b, size_t at) {
    uint64_t v = 0;
    std::memcpy(&v, b.data() + at, kBlock);
    return v;
}

void put_number(Bytes& out, size_t v) {
    for (; v >= 0x80; v >>= 7) out.push_back(uint8_t(v | 0x80));
    out.push_back(uint8_t(v));
}

size_t number(ByteReader& r) {
    uint64_t v = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        const uint8_t b = r.u8();
        v |= uint64_t(b & 0x7f) << shift;
        if (!(b & 0x80)) return size_t(std::min<uint64_t>(v, UINT32_MAX));
    }
    throw std::runtime_error("Co-op: broken number in a delta");
}

// Finds blocks of the old bytes again. One place for each hash is enough: what it misses is sent as new.
class BlockIndex {
public:
    explicit BlockIndex(const Bytes& bytes) : bytes_(bytes) {
        while ((size_t(1) << bits_) < bytes.size() / kBlock) ++bits_;
        places_.assign(size_t(1) << bits_, UINT32_MAX);
        for (size_t at = 0; at + kBlock <= bytes.size(); at += kBlock)
            places_[slot(block_at(bytes, at))] = uint32_t(at);
    }
    bool matches(size_t at, uint64_t block) const {
        return at + kBlock <= bytes_.size() && block_at(bytes_, at) == block;
    }
    // Where the block was, bytes_.size() if nowhere.
    size_t find(uint64_t block) const {
        const uint32_t at = places_[slot(block)];
        return at != UINT32_MAX && matches(at, block) ? at : bytes_.size();
    }

private:
    size_t slot(uint64_t block) const { return size_t((block * 0x9e3779b97f4a7c15ULL) >> (64 - bits_)); }

    const Bytes& bytes_;
    int bits_ = 4;
    std::vector<uint32_t> places_;
};

}  // namespace

Bytes delta_encode(const Bytes& before, const Bytes& after) {
    Bytes out;
    put_number(out, after.size());
    const BlockIndex index(before);
    size_t at = 0, fresh = 0, old = 0;  // fresh: first byte not yet written; old: where the same place was
    while (at + kBlock <= after.size()) {
        const uint64_t block = block_at(after, at);
        const size_t from = index.matches(old, block) ? old : index.find(block);
        if (from == before.size()) {
            ++at, ++old;
            continue;
        }
        size_t length = kBlock;
        while (at + length < after.size() && from + length < before.size() &&
               after[at + length] == before[from + length])
            ++length;
        put_number(out, at - fresh);
        out.insert(out.end(), after.begin() + std::ptrdiff_t(fresh), after.begin() + std::ptrdiff_t(at));
        put_number(out, from);
        put_number(out, length);
        at += length, old = from + length;
        fresh = at;
    }
    if (fresh < after.size()) {
        put_number(out, after.size() - fresh);
        out.insert(out.end(), after.begin() + std::ptrdiff_t(fresh), after.end());
    }
    return out;
}

Bytes delta_decode(const Bytes& before, const Bytes& delta, size_t max_size) {
    ByteReader r({delta.data(), delta.size()});
    const size_t size = number(r);
    if (size > max_size) throw std::runtime_error("Co-op: state too large");
    Bytes out;
    out.reserve(size);
    while (out.size() < size) {
        const size_t fresh = number(r);
        if (fresh > size - out.size() || fresh > r.remaining()) throw std::runtime_error("Co-op: broken delta");
        const auto first = delta.begin() + std::ptrdiff_t(r.pos());
        out.insert(out.end(), first, first + std::ptrdiff_t(fresh));
        r.skip(fresh);
        if (out.size() == size) break;
        const size_t from = number(r), length = number(r);
        if (length == 0 || length > size - out.size() || from > before.size() || length > before.size() - from)
            throw std::runtime_error("Co-op: broken delta");
        const auto piece = before.begin() + std::ptrdiff_t(from);
        out.insert(out.end(), piece, piece + std::ptrdiff_t(length));
    }
    if (r.remaining() != 0) throw std::runtime_error("Co-op: data behind a delta");
    return out;
}

}  // namespace silver::coop

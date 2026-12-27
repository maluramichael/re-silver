#include "core/rnc.h"

#include <stdexcept>
#include <string>

namespace silver {
namespace {

// The biggest archive of the game unpacks to 2.9 MB (levels/*/h_orout.pak). A few bytes can claim to be 4 GB.
constexpr uint32_t kMaxUnpackedSize = 64u << 20;

uint32_t be32(ByteView v, size_t at) {
    return (uint32_t(v[at]) << 24) | (uint32_t(v[at + 1]) << 16) | (uint32_t(v[at + 2]) << 8) | v[at + 3];
}
uint16_t be16(ByteView v, size_t at) {
    return uint16_t((v[at] << 8) | v[at + 1]);
}

// Bitstrom der Methode 1: Bits werden vom niederwertigen Ende aus 16-Bit-Wörtern (little-endian) gelesen.
// Der Puffer hält immer mindestens 16 Bit; seine oberen 16 Bit sind das zuletzt geladene Wort ab word_pos_.
// Literale Bytes stehen im Datenstrom genau ab diesem vorab geladenen Wort: nach dem Kopieren wird das Wort
// durch das an der neuen Stelle ersetzt (so verzahnt der Packer Bits und Bytes).
class BitStream {
public:
    BitStream(ByteView data, size_t start) : data_(data), word_pos_(start) {
        bits_ = word(word_pos_);
        count_ = 16;
    }

    uint32_t peek(int n) const { return bits_ & mask(n); }

    void skip(int n) {
        bits_ >>= n;
        count_ -= n;
        if (count_ < 16) {
            word_pos_ += 2;
            bits_ |= word(word_pos_) << count_;
            count_ += 16;
        }
    }

    uint32_t read(int n) {
        if (n > 16) throw std::runtime_error("RNC: mehr als 16 Bit auf einmal");
        uint32_t v = peek(n);
        skip(n);
        return v;
    }

    void copy_literals(std::vector<uint8_t>& out, size_t n) {
        if (word_pos_ > data_.size || n > data_.size - word_pos_)
            throw std::runtime_error("RNC: Literale hinter dem Ende");
        out.insert(out.end(), data_.data + word_pos_, data_.data + word_pos_ + n);
        word_pos_ += n;
        count_ -= 16;
        bits_ &= mask(count_);
        // NOLINTNEXTLINE(clang-analyzer-core.BitwiseShift): count_ ist hier 0 bis 15, der Puffer hält sonst 16 bis 31.
        bits_ |= word(word_pos_) << count_;
        count_ += 16;
    }

private:
    static uint32_t mask(int n) { return n >= 32 ? 0xffffffffu : (1u << n) - 1; }
    // Hinter dem Ende liest der Strom Nullen (der Packer hängt kein Füllwort an).
    uint32_t word(size_t at) const {
        uint32_t lo = at < data_.size ? data_.data[at] : 0;
        uint32_t hi = at + 1 < data_.size ? data_.data[at + 1] : 0;
        return lo | (hi << 8);
    }

    ByteView data_;
    size_t word_pos_;
    uint32_t bits_ = 0;
    int count_ = 0;
};

uint32_t reverse_bits(uint32_t v, int n) {
    uint32_t r = 0;
    for (int i = 0; i < n; ++i) r |= ((v >> i) & 1u) << (n - 1 - i);
    return r;
}

// Kanonische Huffman-Tabelle: 5 Bit Anzahl, dann je Symbol 4 Bit Codelänge (0 = unbenutzt). Codes werden
// nach Länge, bei gleicher Länge nach Symbol vergeben und gespiegelt abgelegt, weil der Strom LSB-zuerst liest.
class Huffman {
public:
    void read(BitStream& bs) {
        entries_.clear();
        int num = int(bs.read(5));
        int lengths[32] = {};
        int max_len = 0;
        for (int i = 0; i < num; ++i) {
            lengths[i] = int(bs.read(4));
            if (lengths[i] > max_len) max_len = lengths[i];
        }
        uint32_t code = 0;
        for (int len = 1; len <= max_len; ++len) {
            for (int sym = 0; sym < num; ++sym) {
                if (lengths[sym] != len) continue;
                entries_.push_back({reverse_bits(code, len), len, sym});
                ++code;
            }
            code <<= 1;
        }
    }

    // Symbol s steht für 0 oder 1 (s < 2), sonst für 2^(s-1) plus s-1 weitere Bits.
    uint32_t decode(BitStream& bs) const {
        for (const Entry& e : entries_) {
            if (bs.peek(e.length) != e.code) continue;
            bs.skip(e.length);
            if (e.symbol < 2) return uint32_t(e.symbol);
            return (1u << (e.symbol - 1)) | bs.read(e.symbol - 1);
        }
        throw std::runtime_error("RNC: ungültiger Huffman-Code");
    }

private:
    struct Entry {
        uint32_t code;
        int length;
        int symbol;
    };
    std::vector<Entry> entries_;
};

}  // namespace

bool is_rnc(ByteView data) {
    return data.size >= kRncHeaderSize && data[0] == 'R' && data[1] == 'N' && data[2] == 'C';
}

RncHeader read_rnc_header(ByteView data) {
    if (!is_rnc(data)) throw std::runtime_error("RNC: Kopf fehlt");
    RncHeader h;
    h.method = data[3];
    h.unpacked_size = be32(data, 4);
    h.packed_size = be32(data, 8);
    h.unpacked_crc = be16(data, 12);
    h.packed_crc = be16(data, 14);
    return h;
}

uint16_t rnc_crc(const uint8_t* data, size_t size) {
    static uint16_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int j = 0; j < 8; ++j) v = (v & 1) ? (v >> 1) ^ 0xA001u : v >> 1;
            table[i] = uint16_t(v);
        }
        ready = true;
    }
    uint32_t crc = 0;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        crc = (crc >> 8) ^ table[crc & 0xff];
    }
    return uint16_t(crc);
}

std::vector<uint8_t> rnc_unpack(ByteView data) {
    RncHeader h = read_rnc_header(data);
    if (h.method != 1) throw std::runtime_error("RNC: Methode " + std::to_string(h.method) + " nicht unterstützt");
    ByteView packed = data.sub(kRncHeaderSize, h.packed_size);
    if (rnc_crc(packed.data, packed.size) != h.packed_crc)
        throw std::runtime_error("RNC: CRC der gepackten Daten falsch");

    if (h.unpacked_size > kMaxUnpackedSize)
        throw std::runtime_error("RNC: entpackte Größe " + std::to_string(h.unpacked_size) + " unplausibel");

    std::vector<uint8_t> out;
    out.reserve(h.unpacked_size);
    BitStream bs(packed, 0);
    bs.skip(2);  // zwei Schalterbits am Anfang (laut dernc ohne Bedeutung fürs Entpacken), übersprungen
    Huffman literals, distances, lengths;
    while (out.size() < h.unpacked_size) {
        literals.read(bs);
        distances.read(bs);
        lengths.read(bs);
        uint32_t pieces = bs.read(16);
        if (pieces == 0) throw std::runtime_error("RNC: leerer Block");
        for (;;) {
            uint32_t run = literals.decode(bs);
            if (run) {
                if (run > h.unpacked_size - out.size()) throw std::runtime_error("RNC: Literale über das Ende");
                bs.copy_literals(out, run);
            }
            if (--pieces == 0) break;
            size_t dist = size_t(distances.decode(bs)) + 1;
            size_t len = size_t(lengths.decode(bs)) + 2;
            if (dist > out.size()) throw std::runtime_error("RNC: Rückverweis vor den Anfang");
            if (len > h.unpacked_size - out.size()) throw std::runtime_error("RNC: Kopie über das Ende");
            for (size_t i = 0; i < len; ++i) {
                uint8_t b = out[out.size() - dist];
                out.push_back(b);
            }
        }
    }
    if (out.size() != h.unpacked_size) throw std::runtime_error("RNC: Größe stimmt nicht");
    if (rnc_crc(out.data(), out.size()) != h.unpacked_crc)
        throw std::runtime_error("RNC: CRC der entpackten Daten falsch");
    return out;
}

}  // namespace silver

#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

namespace silver {

// Nicht besitzende Sicht auf einen Bytebereich (C++17 hat noch kein std::span).
struct ByteView {
    const uint8_t* data = nullptr;
    size_t size = 0;

    ByteView() = default;
    ByteView(const uint8_t* d, size_t n) : data(d), size(n) {}

    const uint8_t* begin() const { return data; }
    const uint8_t* end() const { return data + size; }
    bool empty() const { return size == 0; }
    uint8_t operator[](size_t i) const { return read<uint8_t>(i); }

    ByteView sub(size_t offset, size_t count) const {
        if (offset > size || count > size - offset)
            throw std::out_of_range("ByteView::sub außerhalb des Bereichs");
        return {data + offset, count};
    }
    ByteView from(size_t offset) const { return sub(offset, offset <= size ? size - offset : 0); }

    // Liest einen Wert ohne Ausrichtungsannahme (Spieldaten sind little-endian wie x86).
    template <typename T>
    T read(size_t offset) const {
        if (offset > size || sizeof(T) > size - offset)
            throw std::out_of_range("ByteView::read außerhalb des Bereichs");
        T v;
        std::memcpy(&v, data + offset, sizeof(T));
        return v;
    }

    // Nullterminierte Zeichenkette in einem Feld fester Länge.
    std::string read_string(size_t offset, size_t max_len) const {
        ByteView f = sub(offset, max_len);
        size_t n = 0;
        while (n < f.size && f.data[n] != 0) ++n;
        return std::string(reinterpret_cast<const char*>(f.data), n);
    }
};

// Liest fortlaufend aus einer ByteView, jeder Zugriff geprüft.
class ByteReader {
public:
    explicit ByteReader(ByteView v, size_t pos = 0) : v_(v), pos_(pos) {}

    template <typename T>
    T read() {
        T value = v_.read<T>(pos_);
        pos_ += sizeof(T);
        return value;
    }
    int32_t i32() { return read<int32_t>(); }
    uint32_t u32() { return read<uint32_t>(); }
    uint16_t u16() { return read<uint16_t>(); }
    uint8_t u8() { return read<uint8_t>(); }

    // Zeichenkette mit bekannter Länge ohne Nullbyte.
    std::string chars(size_t n) {
        ByteView f = v_.sub(pos_, n);
        pos_ += n;
        return std::string(reinterpret_cast<const char*>(f.data), n);
    }
    // Zeichenkette bis zum Nullbyte, das mitverbraucht wird.
    std::string cstring() {
        size_t n = 0;
        while (v_.read<uint8_t>(pos_ + n) != 0) ++n;
        std::string s = chars(n);
        ++pos_;
        return s;
    }
    void skip(size_t n) {
        if (n > v_.size - pos_) throw std::out_of_range("ByteReader::skip außerhalb des Bereichs");
        pos_ += n;
    }
    void seek(size_t pos) {
        if (pos > v_.size) throw std::out_of_range("ByteReader::seek außerhalb des Bereichs");
        pos_ = pos;
    }
    size_t pos() const { return pos_; }
    size_t remaining() const { return v_.size - pos_; }

private:
    ByteView v_;
    size_t pos_;
};

}  // namespace silver

#pragma once
// Simple values of a state as bytes, little-endian like x86 (every part of a savegame, game/mirror.cpp,
// coop/protocol.cpp).
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"

namespace silver::game {

class StateWriter {
public:
    StateWriter() = default;
    explicit StateWriter(std::vector<uint8_t>& out) : out_(&out) {}  // appends to out

    std::vector<uint8_t>& bytes() { return out_ ? *out_ : own_; }

    template <typename T>
    void raw(const T& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        bytes().insert(bytes().end(), p, p + sizeof(T));
    }
    void u8(uint8_t v) { raw(v); }
    void b(bool v) { raw(uint8_t(v ? 1 : 0)); }
    void u16(uint16_t v) { raw(v); }
    void i32(int32_t v) { raw(v); }
    void u32(uint32_t v) { raw(v); }
    void i64(int64_t v) { raw(v); }
    void u64(uint64_t v) { raw(v); }
    void f32(float v) { raw(v); }  // the bit pattern, so that loading is exact
    void f64(double v) { raw(v); }
    void vec(const Vec3& v) { f32(v.x), f32(v.y), f32(v.z); }
    void str(const std::string& s) {
        u32(uint32_t(s.size()));
        bytes().insert(bytes().end(), s.begin(), s.end());
    }
    void count(size_t n) { u32(uint32_t(n)); }

private:
    std::vector<uint8_t> own_;
    std::vector<uint8_t>* out_ = nullptr;
};

class StateReader {
public:
    // section starts the error texts. A value past the end throws std::out_of_range, or "<section>: <cut>".
    explicit StateReader(ByteView v, const char* section = "Spielstand", const char* cut = nullptr)
        : r_(v), view_(v), section_(section), cut_(cut) {}

    uint8_t u8() { return read<uint8_t>(); }
    bool b() { return read<uint8_t>() != 0; }
    uint16_t u16() { return read<uint16_t>(); }
    int32_t i32() { return read<int32_t>(); }
    uint32_t u32() { return read<uint32_t>(); }
    int64_t i64() { return read<int64_t>(); }
    uint64_t u64() { return read<uint64_t>(); }
    float f32() { return read<float>(); }
    double f64() { return read<double>(); }
    Vec3 vec() {
        Vec3 v;
        v.x = f32(), v.y = f32(), v.z = f32();
        return v;
    }
    // Text that has to fit into what is left.
    std::string str() {
        const uint32_t n = u32();
        if (n > r_.remaining()) fail("Zeichenkette abgeschnitten");
        return r_.chars(n);
    }
    // Number of elements that need at least min_bytes each (0: not checked).
    size_t count(size_t min_bytes = 1) {
        const uint32_t n = u32();
        if (min_bytes && n > r_.remaining() / min_bytes) fail("Anzahl unplausibel");
        return n;
    }
    // Text and number with a fixed upper limit instead of the size of the data (items).
    std::string capped_str() {
        const uint32_t n = u32();
        if (n > kCap) fail("Zeichenkette zu lang");
        return r_.chars(n);
    }
    uint32_t capped_count() {
        const uint32_t n = u32();
        if (n > kCap) fail("Anzahl zu groß");
        return n;
    }
    size_t remaining() const { return r_.remaining(); }
    ByteView take(size_t n) {
        if (n > r_.remaining()) fail("Abschnitt abgeschnitten");
        const size_t at = r_.pos();
        r_.skip(n);
        return view_.sub(at, n);
    }
    [[noreturn]] void fail(const char* what) const { throw std::runtime_error(std::string(section_) + ": " + what); }

private:
    static constexpr uint32_t kCap = 1u << 20;

    template <typename T>
    T read() {
        if (cut_ && sizeof(T) > r_.remaining()) fail(cut_);
        return r_.read<T>();
    }

    ByteReader r_;
    ByteView view_;
    const char* section_;
    const char* cut_;
};

}  // namespace silver::game

#pragma once
// Simple values of a state as bytes, little-endian like x86 (game/savegame.cpp, game/mirror.cpp, coop/protocol.cpp).
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"

namespace silver::game {

class Writer {
public:
    std::vector<uint8_t> bytes;

    template <typename T>
    void raw(const T& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    void u8(uint8_t v) { raw(v); }
    void b(bool v) { raw(uint8_t(v ? 1 : 0)); }
    void u16(uint16_t v) { raw(v); }
    void i32(int32_t v) { raw(v); }
    void u32(uint32_t v) { raw(v); }
    void i64(int64_t v) { raw(v); }
    void f32(float v) { raw(v); }  // Bitmuster, damit das Laden exakt ist
    void f64(double v) { raw(v); }
    void vec(const Vec3& v) { f32(v.x), f32(v.y), f32(v.z); }
    void str(const std::string& s) {
        u32(uint32_t(s.size()));
        bytes.insert(bytes.end(), s.begin(), s.end());
    }
    void count(size_t n) { u32(uint32_t(n)); }
};

class Reader {
public:
    explicit Reader(ByteView v) : r_(v), view_(v) {}

    uint8_t u8() { return r_.u8(); }
    bool b() { return r_.u8() != 0; }
    uint16_t u16() { return r_.u16(); }
    int32_t i32() { return r_.i32(); }
    uint32_t u32() { return r_.u32(); }
    int64_t i64() { return r_.read<int64_t>(); }
    float f32() { return r_.read<float>(); }
    double f64() { return r_.read<double>(); }
    Vec3 vec() {
        Vec3 v;
        v.x = f32(), v.y = f32(), v.z = f32();
        return v;
    }
    std::string str() {
        const uint32_t n = u32();
        if (n > r_.remaining()) throw std::runtime_error("Spielstand: Zeichenkette abgeschnitten");
        return r_.chars(n);
    }
    // Anzahl mit Plausibilitätsprüfung (jedes Element braucht mindestens `min_bytes`).
    size_t count(size_t min_bytes = 1) {
        const uint32_t n = u32();
        if (min_bytes && n > r_.remaining() / min_bytes) throw std::runtime_error("Spielstand: Anzahl unplausibel");
        return n;
    }
    size_t remaining() const { return r_.remaining(); }
    ByteView take(size_t n) {
        if (n > r_.remaining()) throw std::runtime_error("Spielstand: Abschnitt abgeschnitten");
        const size_t at = r_.pos();
        r_.skip(n);
        return view_.sub(at, n);
    }

private:
    ByteReader r_;
    ByteView view_;
};

}  // namespace silver::game

#include "assets/animation.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace silver {
namespace {

constexpr size_t kHeaderSize = 14 * 4;
constexpr size_t kVecKeySize = 4 + 3 * 4;
constexpr size_t kRotKeySize = 4 + 8 * 4;

bool finite(const float* v, int n) {
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(v[i])) return false;
    return true;
}

bool unit_length(const float* q) {
    return finite(q, 4) && std::fabs(std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]) - 1) <= 0.01f;
}

float read_number(ByteReader& r, bool fixed_point) {
    return fixed_point ? float(r.i32()) / 65536.0f : r.read<float>();
}

struct TrackHead {
    uint8_t kind, node, keys, unknown;
    size_t data;  // Anfang des ersten Schlüssels
};

TrackHead read_track_head(ByteView file, size_t at, uint8_t expected_kind) {
    if (at + 4 > file.size) throw std::runtime_error("ANM: Spur hinter dem Dateiende");
    TrackHead t;
    t.kind = file[at];
    t.node = file[at + 1];
    t.keys = file[at + 2];
    t.unknown = file[at + 3];
    if (t.kind != expected_kind)
        throw std::runtime_error("ANM: Spurart " + std::to_string(t.kind) + " in Liste " +
                                 std::to_string(expected_kind));
    t.data = at + 4;
    return t;
}

// Some files hold all their numbers as 16.16 fixed point and nothing in the head tells so. The first rotation does:
// only one of the two readings gives a quaternion of length 1.
bool stores_fixed_point(ByteView file, size_t lists, size_t base, uint32_t rotation_tracks) {
    for (uint32_t i = 0; i < rotation_tracks; ++i) {
        const TrackHead t = read_track_head(file, base + file.read<uint32_t>(lists + 4 * size_t(i)), 1);
        if (t.keys == 0) continue;
        const size_t quaternion = t.data + 5 * 4;  // behind frame, axis and angle
        float as_float[4], as_fixed[4];
        ByteReader floats(file, quaternion), fixed(file, quaternion);
        for (float& f : as_float) f = read_number(floats, false);
        for (float& f : as_fixed) f = read_number(fixed, true);
        return !unit_length(as_float) && unit_length(as_fixed);
    }
    return false;
}

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

void slerp(const float* a, const float* b0, float t, float* out) {
    float b[4] = {b0[0], b0[1], b0[2], b0[3]};
    float c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (c < 0) {
        for (float& x : b) x = -x;
        c = -c;
    }
    float ka = 1 - t, kb = t;
    if (c < 0.9995f) {
        float th = std::acos(c), s = std::sin(th);
        ka = std::sin((1 - t) * th) / s;
        kb = std::sin(t * th) / s;
    }
    float n = 0;
    for (int i = 0; i < 4; ++i) {
        out[i] = a[i] * ka + b[i] * kb;
        n += out[i] * out[i];
    }
    n = std::sqrt(n);
    if (n > 0)
        for (int i = 0; i < 4; ++i) out[i] /= n;
}

// Sucht das Schlüsselpaar um frame und den Mischwert dazwischen.
template <typename Key>
void bracket(const std::vector<Key>& keys, float frame, size_t& i0, size_t& i1, float& t) {
    i0 = i1 = 0;
    t = 0;
    if (frame <= float(keys.front().frame)) return;
    if (frame >= float(keys.back().frame)) {
        i0 = i1 = keys.size() - 1;
        return;
    }
    for (size_t i = 0; i + 1 < keys.size(); ++i) {
        if (frame < float(keys[i + 1].frame)) {
            i0 = i;
            i1 = i + 1;
            float span = float(keys[i1].frame) - float(keys[i0].frame);
            t = span > 0 ? (frame - float(keys[i0].frame)) / span : 0;
            return;
        }
    }
}

}  // namespace

Animation parse_animation(ByteView file) {
    if (file.size < kHeaderSize) throw std::runtime_error("ANM: kürzer als der Kopf");
    Animation a;
    uint32_t h[14];
    for (int i = 0; i < 14; ++i) h[i] = file.read<uint32_t>(size_t(i) * 4);
    a.kind = h[0];
    a.last_frame = h[1];
    a.loop = h[2];
    a.node_count = h[3];
    if (a.loop > 1) {
        // Nur chars/pig/*.anm (belegt): anderer, unbekannter Aufbau.
        a.other_layout = true;
        return a;
    }
    for (int i = 7; i < 14; ++i)
        if (h[i] != 0) throw std::runtime_error("ANM: Kopffeld " + std::to_string(i) + " nicht 0");
    const uint32_t counts[3] = {h[4], h[5], h[6]};
    for (uint32_t c : counts)
        if (c > 256) throw std::runtime_error("ANM: Spurzahl unplausibel");
    const size_t lists = size_t(counts[0]) + counts[1] + counts[2];
    const size_t base = kHeaderSize + 4 * lists;
    if (base > file.size) throw std::runtime_error("ANM: Versatzlisten länger als die Datei");

    a.fixed_point = stores_fixed_point(file, kHeaderSize + 4 * size_t(counts[0]), base, counts[1]);

    size_t end = base;  // Ende der am weitesten hinten liegenden Spur
    size_t at = kHeaderSize;
    for (uint8_t kind = 0; kind < 3; ++kind) {
        const size_t key_size = kind == 1 ? kRotKeySize : kVecKeySize;
        for (uint32_t i = 0; i < counts[kind]; ++i, at += 4) {
            const size_t off = base + file.read<uint32_t>(at);
            TrackHead t = read_track_head(file, off, kind);
            if (t.unknown) ++a.tracks_with_byte3;
            const size_t track_end = t.data + size_t(t.keys) * key_size;
            if (track_end > file.size) throw std::runtime_error("ANM: Spur länger als die Datei");
            if (track_end > end) end = track_end;
            if (kind == 1) {
                AnimRotTrack track;
                track.node = t.node;
                for (size_t k = 0; k < t.keys; ++k) {
                    ByteReader r(file, t.data + k * key_size);
                    AnimRotKey key;
                    key.frame = r.u32();
                    for (float& f : key.axis) f = read_number(r, a.fixed_point);
                    key.delta_angle = r.i32();
                    for (float& f : key.q) f = read_number(r, a.fixed_point);
                    if (!unit_length(key.q)) {
                        ++a.dropped_keys;
                        continue;
                    }
                    track.keys.push_back(key);
                }
                a.rotations.push_back(std::move(track));
            } else {
                AnimVecTrack track;
                track.node = t.node;
                for (size_t k = 0; k < t.keys; ++k) {
                    ByteReader r(file, t.data + k * key_size);
                    AnimVecKey key;
                    key.frame = r.u32();
                    for (float& f : key.v) f = read_number(r, a.fixed_point);
                    if (!finite(key.v, 3)) {
                        ++a.dropped_keys;
                        continue;
                    }
                    track.keys.push_back(key);
                }
                (kind == 0 ? a.positions : a.scales).push_back(std::move(track));
            }
        }
    }
    if (end != file.size) throw std::runtime_error("ANM: Spuren treffen das Dateiende nicht");
    return a;
}

std::vector<AnimSample> sample_animation(const Animation& anim, size_t node_count, float frame) {
    std::vector<AnimSample> out(node_count);
    size_t i0, i1;
    float t;
    for (const AnimVecTrack& tr : anim.positions) {
        if (tr.node >= node_count || tr.keys.empty()) continue;
        bracket(tr.keys, frame, i0, i1, t);
        AnimSample& s = out[tr.node];
        s.has_pos = true;
        for (int k = 0; k < 3; ++k) {
            s.pos[k] = lerp(tr.keys[i0].v[k], tr.keys[i1].v[k], t);
            s.pos_first[k] = tr.keys.front().v[k];
        }
    }
    for (const AnimVecTrack& tr : anim.scales) {
        if (tr.node >= node_count || tr.keys.empty()) continue;
        bracket(tr.keys, frame, i0, i1, t);
        AnimSample& s = out[tr.node];
        s.has_scale = true;
        for (int k = 0; k < 3; ++k) s.scale[k] = lerp(tr.keys[i0].v[k], tr.keys[i1].v[k], t);
    }
    for (const AnimRotTrack& tr : anim.rotations) {
        if (tr.node >= node_count || tr.keys.empty()) continue;
        bracket(tr.keys, frame, i0, i1, t);
        AnimSample& s = out[tr.node];
        s.has_rot = true;
        float q[4];
        slerp(tr.keys[i0].q, tr.keys[i1].q, t, q);
        // Rotations are stored in other axes than positions, the original converts them in 0x4da150 of silver.exe
        // (docs/module-figuren.md).
        s.rot[0] = -q[0];
        s.rot[1] = q[2];
        s.rot[2] = -q[1];
        s.rot[3] = q[3];
    }
    return out;
}

}  // namespace silver

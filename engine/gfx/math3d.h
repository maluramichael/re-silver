#pragma once
#include <cmath>

namespace silver {

// Kleine 3D-Mathematik für Figuren: Vektoren, 4x4-Matrizen (Spaltenvektoren, m[zeile * 4 + spalte]) und
// Quaternionen (x, y, z, w). Rechtshändig, y oben, wie die Knotenlagen der CHR (Kopf bei +y, belegt an david.chr).
struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};

inline float dot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

inline Quat normalized(Quat q) {
    float n = std::sqrt(dot(q, q));
    if (n <= 0) return {};
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}

// Kugelförmige Interpolation auf dem kürzeren Bogen, bei fast gleichen Drehungen linear.
inline Quat slerp(Quat a, Quat b, float t) {
    float c = dot(a, b);
    if (c < 0) {
        b = {-b.x, -b.y, -b.z, -b.w};
        c = -c;
    }
    float ka = 1 - t, kb = t;
    if (c < 0.9995f) {
        float th = std::acos(c);
        float s = std::sin(th);
        ka = std::sin((1 - t) * th) / s;
        kb = std::sin(t * th) / s;
    }
    return normalized({a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb, a.w * ka + b.w * kb});
}

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    static Mat4 translation(Vec3 t) {
        Mat4 r;
        r.m[3] = t.x;
        r.m[7] = t.y;
        r.m[11] = t.z;
        return r;
    }
    static Mat4 scale(Vec3 s) {
        Mat4 r;
        r.m[0] = s.x;
        r.m[5] = s.y;
        r.m[10] = s.z;
        return r;
    }
    static Mat4 rotation(Quat q) {
        q = normalized(q);
        const float x = q.x, y = q.y, z = q.z, w = q.w;
        Mat4 r;
        r.m[0] = 1 - 2 * (y * y + z * z);
        r.m[1] = 2 * (x * y - z * w);
        r.m[2] = 2 * (x * z + y * w);
        r.m[4] = 2 * (x * y + z * w);
        r.m[5] = 1 - 2 * (x * x + z * z);
        r.m[6] = 2 * (y * z - x * w);
        r.m[8] = 2 * (x * z - y * w);
        r.m[9] = 2 * (y * z + x * w);
        r.m[10] = 1 - 2 * (x * x + y * y);
        return r;
    }
    static Mat4 rotation_y(float a) {
        Mat4 r;
        r.m[0] = std::cos(a);
        r.m[2] = std::sin(a);
        r.m[8] = -std::sin(a);
        r.m[10] = std::cos(a);
        return r;
    }
    static Mat4 rotation_x(float a) {
        Mat4 r;
        r.m[5] = std::cos(a);
        r.m[6] = -std::sin(a);
        r.m[9] = std::sin(a);
        r.m[10] = std::cos(a);
        return r;
    }

    Vec3 transform(Vec3 p) const {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
                m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
    }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
            r.m[i * 4 + j] = s;
        }
    return r;
}

}  // namespace silver

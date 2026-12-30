#pragma once

#include <cmath>

#include "core/vec3.h"

namespace silver {

constexpr float kPi = 3.14159265358979f;

// Distance on the floor, height ignored.
inline float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

// Heading in degrees from one point to another, the fallback when both are on the same spot.
inline float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / kPi;
}

inline float wrap180(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

}  // namespace silver

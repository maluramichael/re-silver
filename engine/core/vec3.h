#pragma once

namespace silver {

// Punkt oder Richtung im Raum (x, y, z; y oben). Gemeinsam für Raumdaten (assets/room_data.h) und Figuren
// (gfx/math3d.h): beide nutzen dieselben Weltachsen, und die Raumszene (scene/room_scene.h) braucht beide in
// einer Übersetzungseinheit. Vorher gab es zwei gleichnamige Strukturen im selben Namensraum.
struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 operator+(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(Vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}

}  // namespace silver

#pragma once
#include <cstdint>
#include <vector>

#include "assets/room_data.h"
#include "world/room_walk.h"

namespace silver {

// Navigation auf dem Boden eines Raums (Meilenstein 4): Mausstrahl auf den Boden, Wegsuche, Bodenhöhe.
// Grundlage sind die Laufdaten aus Abschnitt 4 (world/room_walk.h): Böden (Flächen mit Flag 1), Übergänge
// zwischen Böden über gemeinsame Kanten und Stufen über Randkanten. Wegsuche und Glättung sind eigene Verfahren
// (A* über die Böden, Trichterverfahren auf den Kanten), nicht aus dem Original. docs/module-navigation.md.

// Ein Boden als Polygon in Weltkoordinaten (y oben) mit seiner Ebene n . p + d = 0.
struct NavFloor {
    uint32_t face = 0;           // Index in RoomGeometry::faces
    Vec3 normal;                 // Ebenennormale aus den Laufdaten (zeigt bei Böden nach oben oder unten)
    float d = 0;                 // RoomFace::plane_d
    std::vector<Vec3> poly;      // Ecken in der Reihenfolge der Indexliste
    Vec3 centroid;
    float min_x = 0, max_x = 0, min_z = 0, max_z = 0;
    int component = -1;          // zusammenhängendes Gebiet (über Übergänge und Stufen)
};

// Verbindung von einem Boden zum nächsten über die Strecke a-b (bei Stufen der überlappende Teil der Randkante
// des Ausgangsbodens).
struct NavLink {
    uint32_t to = 0;
    Vec3 a, b;
    bool step = false;
};

struct NavPath {
    bool found = false;
    std::vector<Vec3> points;    // Start, Ecken, Ziel (auf dem Boden)
    std::vector<uint32_t> corridor;  // Bodennummern vom Start- zum Zielboden
    float length = 0;
};

struct FloorHit {
    bool hit = false;
    int floor = -1;
    Vec3 point;
    float distance = 0;          // Abstand vom Auge
};

class NavMesh {
public:
    NavMesh() = default;
    NavMesh(const RoomGeometry& g, const RoomWalkData& w);

    const std::vector<NavFloor>& floors() const { return floors_; }
    const std::vector<std::vector<NavLink>>& links() const { return links_; }
    int component_count() const { return components_; }
    bool empty() const { return floors_.empty(); }

    // Höhe (y) der Bodenebene an (x, z). Für fast senkrechte Böden der Mittelwert der Ecken.
    float height_at(int floor, float x, float z) const;
    // Liegt (x, z) in der Draufsicht im Boden? (Rand zählt mit, Toleranz eps)
    bool contains_xz(int floor, float x, float z, float eps = 0.5f) const;
    // Boden unter (x, z); bei übereinanderliegenden Böden der mit der Höhe nächst y_hint. -1, wenn keiner.
    int floor_at(float x, float z, float y_hint) const;
    // Nächster Punkt auf einem Boden (Draufsicht-Abstand, Höhenunterschied mit gewichtet). -1 ohne Böden.
    int nearest_floor_point(const Vec3& p, Vec3& out) const;
    // Figur auf den Boden stellen: Boden unter p (Höhe nahe p.y), sonst nächster Bodenpunkt.
    bool ground(const Vec3& p, Vec3& out, int* floor = nullptr) const;

    // Bewegung um delta (Draufsicht) ohne Wegsuche, für das Laufen in eine Richtung (modernes Steuerschema,
    // docs/module-spiel.md): liegt der Zielpunkt auf einem Boden höchstens max_step über oder unter der Figur,
    // wird er genommen; sonst wird nur die x- oder nur die z-Komponente versucht (Gleiten an Wänden), sonst bleibt
    // die Figur stehen. out steht auf dem Boden. Eigenes Verfahren, nicht aus dem Original.
    bool slide(const Vec3& from, const Vec3& delta, Vec3& out, float max_step = 40.0f) const;

    // Schnitt eines Strahls mit allen Böden, nächster Treffer vor dem Ursprung.
    FloorHit raycast(const Vec3& origin, const Vec3& dir) const;

    // Weg von from nach to: beide Punkte werden auf den Boden gestellt, A* über die Dreiecke der Böden, dann
    // mit dem Trichterverfahren geglättet.
    NavPath find_path(const Vec3& from, const Vec3& to) const;

    // Dreiecke der Böden (Ohrenschneiden in der Draufsicht). Nötig, weil Böden nicht immer konvex sind
    // (chains/arches Boden 54), das Trichterverfahren aber konvexe Zellen braucht.
    struct Tri {
        uint32_t floor = 0;
        Vec3 v[3];
    };
    const std::vector<Tri>& triangles() const { return tris_; }

private:
    struct TriLink {
        uint32_t to = 0;
        Vec3 a, b;
    };
    void triangulate(uint32_t floor);
    int tri_at(uint32_t floor, float x, float z) const;
    int tri_with_edge(uint32_t floor, const Vec3& a, const Vec3& b) const;

    std::vector<NavFloor> floors_;
    std::vector<std::vector<NavLink>> links_;
    int components_ = 0;
    std::vector<Tri> tris_;
    std::vector<std::vector<uint32_t>> floor_tris_;
    std::vector<std::vector<TriLink>> tri_links_;
};

// Strahl durch einen Pixel des Hintergrunds (Hintergrundkoordinaten, also Bildschirm + Scroll), Umkehrung von
// CameraProjection::project. dir ist normiert.
void camera_ray(const CameraProjection& proj, float bg_x, float bg_y, Vec3& origin, Vec3& dir);

// Bildschirmklick auf den Boden: Strahl durch (screen + scroll), Schnitt mit den Böden.
FloorHit pick_floor(const NavMesh& mesh, const CameraProjection& proj, int screen_x, int screen_y, int scroll_x,
                    int scroll_y);

}  // namespace silver

#include "world/navigation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <queue>

namespace silver {
namespace {

Vec3 add(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 sub(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 mul(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
float len(const Vec3& a) {
    return std::sqrt(dot(a, a));
}
Vec3 lerp(const Vec3& a, const Vec3& b, float t) {
    return add(a, mul(sub(b, a), t));
}
Vec3 normalize(const Vec3& a) {
    const float l = len(a);
    return l > 0 ? mul(a, 1.0f / l) : a;
}

// Draufsicht (x, z). cross2 > 0: b liegt gegen den Uhrzeigersinn von a (in einem x/z-System mit z "oben").
struct P2 {
    float x = 0, z = 0;
};
P2 xz(const Vec3& v) {
    return {v.x, v.z};
}
P2 sub2(P2 a, P2 b) {
    return {a.x - b.x, a.z - b.z};
}
float cross2(P2 a, P2 b) {
    return a.x * b.z - a.z * b.x;
}
bool near2(P2 a, P2 b) {
    return std::fabs(a.x - b.x) < 1e-3f && std::fabs(a.z - b.z) < 1e-3f;
}

// Abstand von p zur Strecke a-b in der Draufsicht, Fußpunkt-Parameter in t.
float seg_dist2(P2 p, P2 a, P2 b, float& t) {
    const P2 ab = sub2(b, a), ap = sub2(p, a);
    const float l2 = ab.x * ab.x + ab.z * ab.z;
    t = l2 > 0 ? std::max(0.0f, std::min(1.0f, (ap.x * ab.x + ap.z * ab.z) / l2)) : 0.0f;
    const float dx = a.x + ab.x * t - p.x, dz = a.z + ab.z * t - p.z;
    return std::sqrt(dx * dx + dz * dz);
}

// Punkt im Polygon (gerade/ungerade) in der Projektion, die die Achse axis weglässt (0 = x, 1 = y, 2 = z).
bool in_poly(const std::vector<Vec3>& poly, const Vec3& p, int axis) {
    auto u = [axis](const Vec3& v) { return axis == 0 ? v.y : v.x; };
    auto w = [axis](const Vec3& v) { return axis == 2 ? v.y : v.z; };
    bool in = false;
    const float pu = u(p), pw = w(p);
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const float ui = u(poly[i]), wi = w(poly[i]), uj = u(poly[j]), wj = w(poly[j]);
        if ((wi > pw) != (wj > pw)) {
            const float x = ui + (pw - wi) * (uj - ui) / (wj - wi);
            if (pu < x) in = !in;
        }
    }
    return in;
}

}  // namespace

NavMesh::NavMesh(const RoomGeometry& g, const RoomWalkData& w) {
    floors_.resize(w.floor_faces.size());
    for (size_t k = 0; k < floors_.size(); ++k) {
        NavFloor& nf = floors_[k];
        const RoomFace& f = g.faces[w.floor_faces[k]];
        nf.face = w.floor_faces[k];
        nf.normal = w.plane_normals[f.group];
        nf.d = f.plane_d;
        Vec3 c;
        nf.min_x = nf.min_z = std::numeric_limits<float>::max();
        nf.max_x = nf.max_z = -std::numeric_limits<float>::max();
        for (uint32_t i = 0; i < f.vertex_count; ++i) {
            const Vec3& v = g.vertices[g.indices[f.first_index + i]];
            nf.poly.push_back(v);
            c = add(c, v);
            nf.min_x = std::min(nf.min_x, v.x);
            nf.max_x = std::max(nf.max_x, v.x);
            nf.min_z = std::min(nf.min_z, v.z);
            nf.max_z = std::max(nf.max_z, v.z);
        }
        nf.centroid = f.vertex_count ? mul(c, 1.0f / f.vertex_count) : c;
    }

    links_.assign(floors_.size(), {});
    for (const WalkPortal& p : w.portals) {
        if (p.floor_a == p.floor_b) continue;
        const Vec3 a = g.vertices[p.v0], b = g.vertices[p.v1];
        links_[p.floor_a].push_back({p.floor_b, a, b, false});
        links_[p.floor_b].push_back({p.floor_a, a, b, false});
    }
    for (const WalkStep& s : w.steps) {
        if (s.floor_a == s.floor_b) continue;
        const WalkBoundary& ea = w.boundaries[s.edge_a];
        const WalkBoundary& eb = w.boundaries[s.edge_b];
        const Vec3 a0 = g.vertices[ea.v0], a1 = g.vertices[ea.v1];
        const Vec3 b0 = g.vertices[eb.v0], b1 = g.vertices[eb.v1];
        // Überlappung der beiden Randkanten in der Draufsicht, als Abschnitt der Kante a.
        const P2 d = sub2(xz(a1), xz(a0));
        const float l2 = d.x * d.x + d.z * d.z;
        float lo = 0, hi = 1;
        if (l2 > 0) {
            const float t0 = (sub2(xz(b0), xz(a0)).x * d.x + sub2(xz(b0), xz(a0)).z * d.z) / l2;
            const float t1 = (sub2(xz(b1), xz(a0)).x * d.x + sub2(xz(b1), xz(a0)).z * d.z) / l2;
            lo = std::max(0.0f, std::min(t0, t1));
            hi = std::min(1.0f, std::max(t0, t1));
            if (hi - lo < 1e-3f) lo = 0, hi = 1;  // keine Überlappung: ganze Kante (kommt kaum vor)
        }
        const Vec3 pa = lerp(a0, a1, lo), pb = lerp(a0, a1, hi);
        links_[s.floor_a].push_back({s.floor_b, pa, pb, true});
        links_[s.floor_b].push_back({s.floor_a, pa, pb, true});
    }

    // Zusammenhängende Gebiete.
    for (size_t k = 0; k < floors_.size(); ++k) {
        if (floors_[k].component >= 0) continue;
        std::vector<uint32_t> todo{uint32_t(k)};
        floors_[k].component = components_;
        while (!todo.empty()) {
            const uint32_t f = todo.back();
            todo.pop_back();
            for (const NavLink& l : links_[f])
                if (floors_[l.to].component < 0) {
                    floors_[l.to].component = components_;
                    todo.push_back(l.to);
                }
        }
        ++components_;
    }

    // Dreiecke je Boden, Nachbarschaft innerhalb eines Bodens über gemeinsame Diagonalen, zwischen Böden über die
    // Übergänge und Stufen (an das Dreieck gehängt, auf dessen Kante die Verbindung liegt).
    floor_tris_.assign(floors_.size(), {});
    for (uint32_t k = 0; k < floors_.size(); ++k) triangulate(k);
    for (size_t k = 0; k < floors_.size(); ++k)
        for (const NavLink& l : links_[k]) {
            const int ta = tri_with_edge(uint32_t(k), l.a, l.b);
            const int tb = tri_with_edge(l.to, l.a, l.b);
            if (ta >= 0 && tb >= 0) tri_links_[size_t(ta)].push_back({uint32_t(tb), l.a, l.b});
        }
}

void NavMesh::triangulate(uint32_t floor) {
    const std::vector<Vec3>& poly = floors_[floor].poly;
    const size_t n = poly.size();
    std::vector<int> idx;
    idx.reserve(n);
    for (size_t i = 0; i < n; ++i) idx.push_back(int(i));
    std::vector<std::array<int, 3>> out;
    const bool flat = std::fabs(floors_[floor].normal.y) >= 0.05f;
    float area2 = 0;
    for (size_t i = 0, j = n - 1; i < n; j = i++) area2 += cross2(xz(poly[j]), xz(poly[i]));
    const float sign = area2 >= 0 ? 1.0f : -1.0f;
    // Ohrenschneiden in der Draufsicht; kollineare Ecken fallen weg, ohne Ohr gibt es einen Fächer.
    for (int guard = 0; flat && idx.size() > 3 && guard < 4096; ++guard) {
        const size_t m = idx.size();
        bool cut = false;
        for (size_t i = 0; i < m && !cut; ++i) {
            const int ip = idx[(i + m - 1) % m], ic = idx[i], in = idx[(i + 1) % m];
            const P2 a = xz(poly[size_t(ip)]), b = xz(poly[size_t(ic)]), c = xz(poly[size_t(in)]);
            const float cr = cross2(sub2(b, a), sub2(c, b)) * sign;
            if (std::fabs(cr) < 1e-3f) {
                idx.erase(idx.begin() + std::ptrdiff_t(i));
                cut = true;
                break;
            }
            if (cr < 0) continue;
            bool ear = true;
            for (size_t j = 0; j < m && ear; ++j) {
                const int ij = idx[j];
                if (ij == ip || ij == ic || ij == in) continue;
                const P2 p = xz(poly[size_t(ij)]);
                if (near2(p, a) || near2(p, b) || near2(p, c)) continue;
                if (cross2(sub2(b, a), sub2(p, a)) * sign >= 0 && cross2(sub2(c, b), sub2(p, b)) * sign >= 0 &&
                    cross2(sub2(a, c), sub2(p, c)) * sign >= 0)
                    ear = false;
            }
            if (!ear) continue;
            out.push_back({ip, ic, in});
            idx.erase(idx.begin() + std::ptrdiff_t(i));
            cut = true;
        }
        if (!cut) break;
    }
    for (size_t k = 1; k + 1 < idx.size(); ++k) out.push_back({idx[0], idx[k], idx[k + 1]});

    // Dreiecke anlegen und gemeinsame Kanten innerhalb des Bodens verbinden.
    std::map<std::pair<int, int>, uint32_t> edge_tri;
    for (const auto& t : out) {
        const uint32_t id = uint32_t(tris_.size());
        Tri tri;
        tri.floor = floor;
        for (int e = 0; e < 3; ++e) tri.v[e] = poly[size_t(t[size_t(e)])];
        tris_.push_back(tri);
        tri_links_.push_back({});
        floor_tris_[floor].push_back(id);
        for (int e = 0; e < 3; ++e) {
            const int u = t[size_t(e)], v = t[size_t((e + 1) % 3)];
            const std::pair<int, int> key(std::min(u, v), std::max(u, v));
            auto it = edge_tri.find(key);
            if (it == edge_tri.end()) {
                edge_tri[key] = id;
            } else {
                tri_links_[id].push_back({it->second, poly[size_t(u)], poly[size_t(v)]});
                tri_links_[it->second].push_back({id, poly[size_t(u)], poly[size_t(v)]});
            }
        }
    }
}

int NavMesh::tri_with_edge(uint32_t floor, const Vec3& a, const Vec3& b) const {
    const P2 m{(a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f};
    int best = -1;
    float best_d = std::numeric_limits<float>::max();
    for (uint32_t id : floor_tris_[floor]) {
        const Tri& t = tris_[id];
        for (int e = 0; e < 3; ++e) {
            float u;
            const float d = seg_dist2(m, xz(t.v[e]), xz(t.v[(e + 1) % 3]), u);
            if (d < best_d) best_d = d, best = int(id);
        }
    }
    return best;
}

int NavMesh::tri_at(uint32_t floor, float x, float z) const {
    const P2 p{x, z};
    int best = -1;
    float best_d = std::numeric_limits<float>::max();
    for (uint32_t id : floor_tris_[floor]) {
        const Tri& t = tris_[id];
        const P2 a = xz(t.v[0]), b = xz(t.v[1]), c = xz(t.v[2]);
        const float s = cross2(sub2(b, a), sub2(c, a)) >= 0 ? 1.0f : -1.0f;
        if (cross2(sub2(b, a), sub2(p, a)) * s >= -1e-3f && cross2(sub2(c, b), sub2(p, b)) * s >= -1e-3f &&
            cross2(sub2(a, c), sub2(p, c)) * s >= -1e-3f)
            return int(id);
        for (int e = 0; e < 3; ++e) {
            float u;
            const float d = seg_dist2(p, xz(t.v[e]), xz(t.v[(e + 1) % 3]), u);
            if (d < best_d) best_d = d, best = int(id);
        }
    }
    return best;
}

float NavMesh::height_at(int floor, float x, float z) const {
    const NavFloor& f = floors_[size_t(floor)];
    if (std::fabs(f.normal.y) < 1e-3f) return f.centroid.y;
    return -(f.d + f.normal.x * x + f.normal.z * z) / f.normal.y;
}

bool NavMesh::contains_xz(int floor, float x, float z, float eps) const {
    const NavFloor& f = floors_[size_t(floor)];
    if (x < f.min_x - eps || x > f.max_x + eps || z < f.min_z - eps || z > f.max_z + eps) return false;
    if (in_poly(f.poly, Vec3{x, 0, z}, 1)) return true;
    if (eps <= 0) return false;
    const P2 p{x, z};
    for (size_t i = 0, j = f.poly.size() - 1; i < f.poly.size(); j = i++) {
        float t;
        if (seg_dist2(p, xz(f.poly[j]), xz(f.poly[i]), t) <= eps) return true;
    }
    return false;
}

int NavMesh::floor_at(float x, float z, float y_hint) const {
    int best = -1;
    float best_d = std::numeric_limits<float>::max();
    for (size_t k = 0; k < floors_.size(); ++k) {
        if (std::fabs(floors_[k].normal.y) < 0.05f) continue;  // senkrechte Böden haben keine Draufsicht
        if (!contains_xz(int(k), x, z)) continue;
        const float dy = std::fabs(height_at(int(k), x, z) - y_hint);
        if (dy < best_d) best_d = dy, best = int(k);
    }
    return best;
}

int NavMesh::nearest_floor_point(const Vec3& p, Vec3& out) const {
    int best = -1;
    float best_cost = std::numeric_limits<float>::max();
    const P2 q = xz(p);
    for (size_t k = 0; k < floors_.size(); ++k) {
        const NavFloor& f = floors_[k];
        if (std::fabs(f.normal.y) < 0.05f) continue;
        P2 c = q;
        float dist = 0;
        if (!contains_xz(int(k), q.x, q.z, 0)) {
            dist = std::numeric_limits<float>::max();
            for (size_t i = 0, j = f.poly.size() - 1; i < f.poly.size(); j = i++) {
                float t;
                const P2 a = xz(f.poly[j]), b = xz(f.poly[i]);
                const float dd = seg_dist2(q, a, b, t);
                if (dd < dist) dist = dd, c = {a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t};
            }
        }
        const float y = height_at(int(k), c.x, c.z);
        const float cost = dist + 0.5f * std::fabs(y - p.y);
        if (cost < best_cost) {
            best_cost = cost;
            best = int(k);
            out = {c.x, y, c.z};
        }
    }
    return best;
}

bool NavMesh::ground(const Vec3& p, Vec3& out, int* floor) const {
    int f = floor_at(p.x, p.z, p.y);
    if (f >= 0) {
        out = {p.x, height_at(f, p.x, p.z), p.z};
    } else {
        f = nearest_floor_point(p, out);
    }
    if (floor) *floor = f;
    return f >= 0;
}

bool NavMesh::slide(const Vec3& from, const Vec3& delta, Vec3& out, float max_step) const {
    const Vec3 tries[3] = {{delta.x, 0, delta.z}, {delta.x, 0, 0}, {0, 0, delta.z}};
    for (const Vec3& d : tries) {
        if (d.x == 0 && d.z == 0) continue;
        const float x = from.x + d.x, z = from.z + d.z;
        const int f = floor_at(x, z, from.y);
        if (f < 0) continue;
        const float y = height_at(f, x, z);
        if (std::fabs(y - from.y) > max_step) continue;
        out = {x, y, z};
        return true;
    }
    out = from;
    return false;
}

FloorHit NavMesh::raycast(const Vec3& origin, const Vec3& dir) const {
    FloorHit best;
    best.distance = std::numeric_limits<float>::max();
    for (size_t k = 0; k < floors_.size(); ++k) {
        const NavFloor& f = floors_[k];
        const float denom = dot(f.normal, dir);
        if (std::fabs(denom) < 1e-6f) continue;
        const float t = -(dot(f.normal, origin) + f.d) / denom;
        if (t <= 0 || t >= best.distance) continue;
        const Vec3 p = add(origin, mul(dir, t));
        const float ax = std::fabs(f.normal.x), ay = std::fabs(f.normal.y), az = std::fabs(f.normal.z);
        const int axis = ay >= ax && ay >= az ? 1 : (ax >= az ? 0 : 2);
        if (!in_poly(f.poly, p, axis)) continue;
        best.hit = true;
        best.floor = int(k);
        best.point = p;
        best.distance = t;
    }
    if (!best.hit) best.distance = 0;
    return best;
}

NavPath NavMesh::find_path(const Vec3& from_raw, const Vec3& to_raw) const {
    NavPath path;
    Vec3 from, to;
    int sf = -1, ef = -1;
    if (!ground(from_raw, from, &sf) || !ground(to_raw, to, &ef)) return path;
    if (floors_[size_t(sf)].component != floors_[size_t(ef)].component) return path;

    const int st = tri_at(uint32_t(sf), from.x, from.z), et = tri_at(uint32_t(ef), to.x, to.z);
    if (st < 0 || et < 0) return path;

    // Erst die gerade Linie: von Dreieck zu Dreieck über die Kanten, die sie schneidet. Der Weg über die Kantenmitten
    // unten macht sonst auf freiem Boden Bögen (palace/s_throne: David und Nemesis liefen aneinander vorbei).
    const size_t n = tris_.size();
    std::vector<uint32_t> cells;  // Dreiecke vom Start zum Ziel
    std::vector<const TriLink*> crossing;
    {
        const P2 a = xz(from), d = sub2(xz(to), a);
        std::vector<uint8_t> seen(n, 0);
        int cur = st;
        cells.push_back(uint32_t(st));
        while (cur != et) {
            seen[size_t(cur)] = 1;
            const TriLink* next = nullptr;
            for (const TriLink& l : tri_links_[size_t(cur)]) {
                if (seen[l.to]) continue;
                const P2 e = sub2(xz(l.b), xz(l.a));
                // Schnitt Weg und Kante (Draufsicht): Enden der Kante auf verschiedenen Seiten der Linie und umgekehrt.
                if (cross2(d, sub2(xz(l.a), a)) * cross2(d, sub2(xz(l.b), a)) > 0) continue;
                if (cross2(e, sub2(a, xz(l.a))) * cross2(e, sub2(xz(to), xz(l.a))) > 0) continue;
                next = &l;
                break;
            }
            if (!next) break;
            cur = int(next->to);
            cells.push_back(next->to);
            crossing.push_back(next);
        }
        if (cur != et) cells.clear(), crossing.clear();
    }

    // A* über die Dreiecke; Lage eines Dreiecks = Mitte der Kante, über die es erreicht wurde.
    std::vector<float> cost(n, std::numeric_limits<float>::max());
    std::vector<int> parent(n, -1), parent_link(n, -1);
    std::vector<Vec3> pos(n);
    std::vector<uint8_t> closed(n, 0);
    using Item = std::pair<float, uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    cost[size_t(st)] = 0;
    pos[size_t(st)] = from;
    open.push({len(sub(to, from)), uint32_t(st)});
    while (cells.empty() && !open.empty()) {
        const uint32_t cur = open.top().second;
        open.pop();
        if (closed[cur]) continue;
        closed[cur] = 1;
        if (int(cur) == et) break;
        for (size_t li = 0; li < tri_links_[cur].size(); ++li) {
            const TriLink& l = tri_links_[cur][li];
            if (closed[l.to]) continue;
            const Vec3 mid = mul(add(l.a, l.b), 0.5f);
            const float c = cost[cur] + len(sub(mid, pos[cur]));
            if (c < cost[l.to]) {
                cost[l.to] = c;
                parent[l.to] = int(cur);
                parent_link[l.to] = int(li);
                pos[l.to] = mid;
                open.push({c + len(sub(to, mid)), l.to});
            }
        }
    }
    if (cells.empty()) {
        if (!closed[size_t(et)]) return path;
        for (int t = et; t >= 0; t = parent[size_t(t)]) {
            cells.push_back(uint32_t(t));
            if (parent[size_t(t)] >= 0)
                crossing.push_back(&tri_links_[size_t(parent[size_t(t)])][size_t(parent_link[size_t(t)])]);
        }
        std::reverse(cells.begin(), cells.end());
        std::reverse(crossing.begin(), crossing.end());
    }
    std::vector<uint32_t> corridor;
    for (uint32_t t : cells)
        if (corridor.empty() || corridor.back() != tris_[t].floor) corridor.push_back(tris_[t].floor);

    // Kanten links/rechts in Laufrichtung (Draufsicht), dann Trichterverfahren.
    auto centroid = [this](uint32_t t) {
        const Tri& tr = tris_[t];
        return P2{(tr.v[0].x + tr.v[1].x + tr.v[2].x) / 3, (tr.v[0].z + tr.v[1].z + tr.v[2].z) / 3};
    };
    const size_t np = crossing.size() + 2;
    std::vector<P2> left(np), right(np);
    left[0] = right[0] = xz(from);
    left[np - 1] = right[np - 1] = xz(to);
    for (size_t i = 0; i < crossing.size(); ++i) {
        const TriLink& l = *crossing[i];
        const P2 a = xz(l.a), b = xz(l.b);
        const P2 m{(a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f};
        P2 dir = sub2(m, centroid(cells[i]));
        if (dir.x * dir.x + dir.z * dir.z < 1e-6f) dir = sub2(centroid(cells[i + 1]), m);
        if (cross2(dir, sub2(a, m)) > 0)
            left[i + 1] = a, right[i + 1] = b;
        else
            left[i + 1] = b, right[i + 1] = a;
    }

    std::vector<std::pair<P2, size_t>> corners;  // Punkt und Kantennummer (0 = Start)
    corners.push_back({left[0], 0});
    P2 apex = left[0], l = left[0], r = right[0];
    size_t apex_i = 0, left_i = 0, right_i = 0;
    for (size_t i = 1, guard = 0; i < np && guard < 100000; ++i, ++guard) {
        const P2 nl = left[i], nr = right[i];
        if (cross2(sub2(r, apex), sub2(nr, apex)) >= 0) {
            if (near2(apex, r) || cross2(sub2(l, apex), sub2(nr, apex)) < 0) {
                r = nr;
                right_i = i;
            } else {
                apex = l;
                apex_i = left_i;
                corners.push_back({apex, apex_i});
                l = r = apex;
                left_i = right_i = apex_i;
                i = apex_i;
                continue;
            }
        }
        if (cross2(sub2(l, apex), sub2(nl, apex)) <= 0) {
            if (near2(apex, l) || cross2(sub2(r, apex), sub2(nl, apex)) > 0) {
                l = nl;
                left_i = i;
            } else {
                apex = r;
                apex_i = right_i;
                corners.push_back({apex, apex_i});
                l = r = apex;
                left_i = right_i = apex_i;
                i = apex_i;
                continue;
            }
        }
    }
    if (!near2(corners.back().first, left[np - 1])) corners.push_back({left[np - 1], np - 1});

    path.found = true;
    path.corridor = corridor;
    for (size_t c = 0; c < corners.size(); ++c) {
        const size_t k = corners[c].second;
        const P2 p = corners[c].first;
        Vec3 v{p.x, 0, p.z};
        if (k == 0)
            v = from;
        else if (k == np - 1)
            v = to;
        else {
            // Ecke auf der Kante zwischen den Dreiecken k-1 und k: bei Stufen der höhere Boden.
            v.y = std::max(height_at(int(tris_[cells[k - 1]].floor), p.x, p.z),
                           height_at(int(tris_[cells[k]].floor), p.x, p.z));
        }
        if (!path.points.empty() && len(sub(v, path.points.back())) < 1e-3f) continue;
        path.points.push_back(v);
    }
    if (path.points.size() == 1) path.points.push_back(to);
    for (size_t i = 1; i < path.points.size(); ++i) path.length += len(sub(path.points[i], path.points[i - 1]));
    return path;
}

void camera_ray(const CameraProjection& proj, float bg_x, float bg_y, Vec3& origin, Vec3& dir) {
    origin = proj.eye;
    const float u = (proj.cx - bg_x) / proj.focal_px;
    const float v = (proj.cy - bg_y) / proj.focal_px;
    dir = normalize(add(proj.forward, add(mul(proj.right, u), mul(proj.up, v))));
}

FloorHit pick_floor(const NavMesh& mesh, const CameraProjection& proj, int screen_x, int screen_y, int scroll_x,
                    int scroll_y) {
    Vec3 o, d;
    camera_ray(proj, float(screen_x + scroll_x) + 0.5f, float(screen_y + scroll_y) + 0.5f, o, d);
    return mesh.raycast(o, d);
}

}  // namespace silver

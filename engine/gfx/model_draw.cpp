#include "gfx/model_draw.h"

#include <algorithm>
#include <limits>

#include "gfx/rasterizer.h"

namespace silver {
namespace {

// Weltmatrizen über die Elternkette. Eltern -1 oder der Knoten selbst (Knoten 0 in david.chr) sind Wurzeln.
Pose chain(const Model& model, const std::vector<Mat4>& local) {
    const size_t n = model.nodes.size();
    Pose world(n);
    std::vector<int> state(n, 0);  // 0 offen, 1 in Arbeit, 2 fertig
    for (size_t start = 0; start < n; ++start) {
        // Pfad bis zu einem fertigen Knoten oder einer Wurzel sammeln, dann rückwärts auflösen.
        std::vector<size_t> path;
        size_t i = start;
        while (state[i] == 0) {
            state[i] = 1;
            path.push_back(i);
            int32_t p = model.nodes[i].parent;
            if (p < 0 || size_t(p) >= n || size_t(p) == i || state[size_t(p)] == 1) break;
            i = size_t(p);
        }
        for (size_t k = path.size(); k-- > 0;) {
            size_t node = path[k];
            int32_t p = model.nodes[node].parent;
            bool root = p < 0 || size_t(p) >= n || size_t(p) == node || state[size_t(p)] != 2;
            world[node] = root ? local[node] : world[size_t(p)] * local[node];
            state[node] = 2;
        }
    }
    return world;
}

// Netzindex -> Knoten aus den Netzgruppen; -1 = in keiner Gruppe.
std::vector<int> mesh_nodes(const Model& model) {
    std::vector<int> out(model.meshes.size(), -1);
    for (size_t g = 0; g < model.groups.size(); ++g)
        for (uint32_t id : model.groups[g].mesh_ids) {
            uint32_t idx = id - model.first_mesh_id;
            if (id >= model.first_mesh_id && idx < out.size()) out[idx] = int(g);
        }
    return out;
}

const Mat4& mesh_matrix(const Pose& pose, const std::vector<int>& nodes, size_t mesh) {
    static const Mat4 identity;
    int n = nodes[mesh];
    return n >= 0 && size_t(n) < pose.size() ? pose[size_t(n)] : identity;
}

}  // namespace

Pose model_rest_pose(const Model& model) {
    std::vector<Mat4> local(model.nodes.size());
    for (size_t i = 0; i < local.size(); ++i) {
        const float* p = model.nodes[i].pos;
        local[i] = Mat4::translation({p[0], p[1], p[2]});
    }
    return chain(model, local);
}

Pose model_anim_pose(const Model& model, const std::vector<AnimSample>& samples) {
    std::vector<Mat4> local(model.nodes.size());
    for (size_t i = 0; i < local.size(); ++i) {
        const float* p = model.nodes[i].pos;
        Vec3 t{p[0], p[1], p[2]};
        Mat4 m;
        if (i < samples.size()) {
            const AnimSample& s = samples[i];
            if (s.has_pos)
                t = t + Vec3{s.pos[0] - s.pos_first[0], s.pos[1] - s.pos_first[1], s.pos[2] - s.pos_first[2]};
            if (s.has_rot) m = Mat4::rotation({s.rot[0], s.rot[1], s.rot[2], s.rot[3]});
            if (s.has_scale) m = m * Mat4::scale({s.scale[0], s.scale[1], s.scale[2]});
        }
        local[i] = Mat4::translation(t) * m;
    }
    return chain(model, local);
}

void model_bounds(const Model& model, const Pose& pose, Vec3& lo, Vec3& hi) {
    const float inf = std::numeric_limits<float>::max();
    lo = {inf, inf, inf};
    hi = {-inf, -inf, -inf};
    std::vector<int> nodes = mesh_nodes(model);
    for (size_t m = 0; m < model.meshes.size(); ++m) {
        const Mat4& mat = mesh_matrix(pose, nodes, m);
        const std::vector<float>& v = model.meshes[m].vertices;
        for (size_t i = 0; i + 2 < v.size(); i += 3) {
            Vec3 p = mat.transform({v[i], v[i + 1], v[i + 2]});
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
    }
    if (lo.x > hi.x) lo = hi = {};
}

ModelDrawStats draw_model(Rasterizer& r, const Model& model, const Pose& pose, const Mat4& to_camera,
                          const uint32_t* palette) {
    ModelDrawStats stats;
    const ModelTexture& tex = model.texture;
    RasterTexture rt;
    rt.width = tex.width;
    rt.height = tex.height;
    rt.pixels = tex.pixels.data();
    rt.palette = palette;
    const bool has_tex = tex.width > 0 && tex.height > 0 && !tex.pixels.empty();
    std::vector<int> nodes = mesh_nodes(model);
    std::vector<RasterVertex> poly;

    for (size_t m = 0; m < model.meshes.size(); ++m) {
        const ModelMesh& mesh = model.meshes[m];
        const Mat4 mat = to_camera * mesh_matrix(pose, nodes, m);
        std::vector<Vec3> cam(mesh.vertices.size() / 3);
        for (size_t i = 0; i < cam.size(); ++i)
            cam[i] = mat.transform({mesh.vertices[3 * i], mesh.vertices[3 * i + 1], mesh.vertices[3 * i + 2]});

        for (const ModelFace& face : mesh.faces) {
            const size_t n = face.vertices.size();
            if (n < 3) continue;
            ++stats.polygons;
            // Materialversatz: Lage einer Spalte in der Textur (Versatz = Zeile x Breite + Spalte, nach silvie).
            int off_u = 0, off_v = 0;
            bool has_mat = has_tex && face.material < model.material_offsets.size();
            if (has_mat) {
                uint32_t off = model.material_offsets[face.material];
                off_u = int(off % uint32_t(tex.width));
                off_v = int(off / uint32_t(tex.width));
            }
            poly.resize(n);
            for (size_t k = 0; k < n; ++k) {
                const Vec3& p = cam[face.vertices[k].index];
                poly[k].x = p.x;
                poly[k].y = p.y;
                poly[k].z = p.z;
            }
            if (face.flags & 0x08) {
                // Farbfläche: je Ecke ein Palettenindex. Die Textur trägt an der Materialspalte eine Farbleiter
                // (david.chr: Material 0 = 87..92), die Ecke bekommt die Zeile ihres Index; so verläuft die
                // Farbe zwischen den Ecken entlang der Leiter (Deutung wie silvie, Gegenprobe im Test).
                bool all_found = has_mat;
                for (size_t k = 0; k < n && all_found; ++k) {
                    const uint16_t color = face.vertices[k].color;
                    int row = -1;
                    for (int y = 0; off_v + y < tex.height; ++y)
                        if (tex.pixels[size_t(off_v + y) * size_t(tex.width) + size_t(off_u)] == color) {
                            row = y;
                            break;
                        }
                    if (row < 0) all_found = false;
                    poly[k].u = float(off_u) + 0.5f;
                    poly[k].v = float(off_v + row) + 0.5f;
                }
                if (all_found) {
                    ++stats.ramp;
                    r.draw_textured(poly.data(), int(n), rt);
                } else {
                    ++stats.flat;
                    r.draw_flat(poly.data(), int(n), palette[face.vertices[0].color & 0xff]);
                }
            } else {
                // Texturfläche: u und v sind 16.16-Festkomma (das Feld "Farbe" ist der Nachkommateil von u, das
                // Feld davor der von v); alle 70.463 Ecken liegen mit Materialversatz in der Textur (Test).
                for (size_t k = 0; k < n; ++k) {
                    const ModelFaceVertex& fv = face.vertices[k];
                    poly[k].u = float((uint32_t(fv.u) << 16) | fv.color) / 65536.0f + float(off_u);
                    poly[k].v = float((uint32_t(fv.v) << 16) | uint16_t(fv.unknown1)) / 65536.0f + float(off_v);
                }
                ++stats.textured;
                if (has_tex)
                    r.draw_textured(poly.data(), int(n), rt);
                else
                    r.draw_flat(poly.data(), int(n), palette[1]);
            }
        }
    }
    return stats;
}

}  // namespace silver

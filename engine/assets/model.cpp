#include "assets/model.h"

#include <cstdio>
#include <stdexcept>
#include <string>

namespace silver {
namespace {

std::string hex(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%x", v);
    return buf;
}

float read_f32(ByteReader& r) {
    return r.read<float>();
}

// Liest den Kopf eines Abschnitts, prüft die Kennung und gibt die Endposition zurück.
size_t open_chunk(ByteReader& r, uint32_t expected) {
    uint32_t id = r.u32();
    uint32_t size = r.u32();
    if (id != expected) throw std::runtime_error("CHR: Abschnitt " + hex(id) + " statt " + hex(expected));
    if (size > r.remaining()) throw std::runtime_error("CHR: Abschnitt " + hex(id) + " länger als die Datei");
    return r.pos() + size;
}

void close_chunk(const ByteReader& r, size_t end, uint32_t id) {
    if (r.pos() != end) throw std::runtime_error("CHR: Größe von Abschnitt " + hex(id) + " passt nicht");
}

void read_mesh(ByteReader& r, ModelMesh& m) {
    m.index = r.u32();
    m.id = r.u32();
    m.unknown0 = r.u32();
    uint32_t nv = r.u32();
    uint32_t nn = r.u32();
    uint32_t nf = r.u32();
    if (nv > 100000 || nn > 100000 || nf > 100000) throw std::runtime_error("CHR: Netzgrößen unplausibel");
    m.unknown1 = r.i32();
    m.unknown2 = r.i32();
    for (float& f : m.origin) f = read_f32(r);
    for (float& f : m.matrix) f = read_f32(r);
    m.vertices.resize(size_t(nv) * 3);
    for (float& f : m.vertices) f = read_f32(r);
    m.normals.resize(size_t(nn) * 3);
    for (float& f : m.normals) f = read_f32(r);
    m.faces.resize(nf);
    for (ModelFace& face : m.faces) {
        face.flags = r.u8();
        face.index = r.u8();
        uint8_t n = r.u8();
        face.material = r.u8();
        face.unknown = r.i32();
        face.vertices.resize(n);
        for (ModelFaceVertex& v : face.vertices) {
            v.index = r.u32();
            v.unknown0 = r.i32();
            v.color = r.u16();
            v.u = r.u16();
            v.unknown1 = r.read<int16_t>();
            v.v = r.u16();
            if (v.index >= nv) throw std::runtime_error("CHR: Eckindex außerhalb des Netzes");
        }
    }
}

void read_texture(ByteView chunk, ModelTexture& t) {
    // Die 8 fehlenden Byte am Ende mit 0 ergänzen, dann den vollständigen Inhalt lesen.
    std::vector<uint8_t> padded(chunk.begin(), chunk.end());
    padded.resize(padded.size() + 8, 0);
    ByteReader r({padded.data(), padded.size()});
    if (r.u32() != 0) throw std::runtime_error("CHR: Texturkopf beginnt nicht mit 0");
    t.width = int(r.u32());
    t.height = int(r.u32());
    if (r.u32() != 1) throw std::runtime_error("CHR: Texturkopf ohne 1");
    uint32_t bytes = r.u32();
    uint32_t width2 = r.u32();
    if (t.width <= 0 || t.height < 0 || t.width > 4096 || t.height > 4096 || width2 != uint32_t(t.width) ||
        bytes != uint32_t(t.width) * uint32_t(t.height))
        throw std::runtime_error("CHR: Texturmaße unplausibel");
    t.pixel_offset = r.u32();
    if (t.pixel_offset != 48 + 4 * uint32_t(t.height)) throw std::runtime_error("CHR: Pixelversatz unerwartet");
    for (int32_t& u : t.unknown) u = r.i32();
    t.rows.resize(size_t(t.height));
    for (int32_t& v : t.rows) v = r.i32();
    if (r.remaining() != bytes) throw std::runtime_error("CHR: Texturabschnitt nicht 8 Byte kürzer als sein Inhalt");
    t.pixels.resize(bytes);
    for (uint8_t& p : t.pixels) p = r.u8();
}

}  // namespace

Model parse_model(ByteView file) {
    ByteReader r(file);
    Model m;
    size_t outer = open_chunk(r, 0x8000);
    size_t root = open_chunk(r, 0x8001);

    size_t end = open_chunk(r, 0x7f01);
    uint32_t n = r.u32();
    if (n > 10000) throw std::runtime_error("CHR: Materialzahl unplausibel");
    m.material_offsets.resize(n);
    for (uint32_t& o : m.material_offsets) o = r.u32();
    close_chunk(r, end, 0x7f01);

    end = open_chunk(r, 0x7f03);
    n = r.u32();
    if (n > 10000) throw std::runtime_error("CHR: Netzzahl unplausibel");
    m.first_mesh_id = r.u32();
    m.meshes.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        size_t mesh_end = open_chunk(r, 0x7f02);
        read_mesh(r, m.meshes[i]);
        m.meshes[i].resolved_id = m.first_mesh_id + i;
        if (r.pos() > mesh_end) throw std::runtime_error("CHR: Netz länger als sein Abschnitt");
        m.meshes[i].extra = file.sub(r.pos(), mesh_end - r.pos());
        r.seek(mesh_end);
    }
    close_chunk(r, end, 0x7f03);

    end = open_chunk(r, 0x7f04);
    read_texture(file.sub(r.pos(), end - r.pos()), m.texture);
    r.seek(end);

    end = open_chunk(r, 0x7f05);
    m.nodes_unknown = r.i32();
    n = r.u32();
    if (n > 10000) throw std::runtime_error("CHR: Knotenzahl unplausibel");
    if (end - r.pos() == size_t(n) * 16) {
        m.nodes.resize(n);
        for (ModelNode& node : m.nodes) {
            node.parent = r.i32();
            for (float& f : node.pos) f = read_f32(r);
        }
    } else {
        // Anderer, unbekannter Aufbau (nur oldman.chr): Rohdaten behalten.
        m.nodes_raw = file.sub(r.pos(), end - r.pos());
        r.seek(end);
    }
    close_chunk(r, end, 0x7f05);

    end = open_chunk(r, 0x7f06);
    m.groups.resize(m.nodes.size());
    for (ModelGroup& g : m.groups) {
        g.kind = r.u32();
        if (g.kind == 1) {
            g.mesh_ids.push_back(r.u32());
        } else if (g.kind == 2) {
            uint32_t k = r.u32();
            if (k > 10000) throw std::runtime_error("CHR: Gruppengröße unplausibel");
            g.mesh_ids.resize(k);
            for (uint32_t& id : g.mesh_ids) id = r.u32();
        } else if (g.kind != 0) {
            throw std::runtime_error("CHR: Gruppenart " + std::to_string(g.kind));
        }
    }
    if (!m.nodes_raw.empty() && r.pos() < end) {
        m.groups_raw = file.sub(r.pos(), end - r.pos());
        r.seek(end);
    }
    close_chunk(r, end, 0x7f06);

    close_chunk(r, root, 0x8001);
    close_chunk(r, outer, 0x8000);
    if (r.remaining() != 0) throw std::runtime_error("CHR: Daten hinter der Hülle");
    return m;
}

}  // namespace silver

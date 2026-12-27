#include "assets/room_data.h"

#include <cmath>
#include <stdexcept>
#include <string>

#include "assets/room_pak.h"

namespace silver {
namespace {

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error(what);
}

size_t align4(size_t p) {
    return (p + 3) & ~size_t(3);
}

// Eine Maske ab ihrem x/y: u16 x, u16 y, 32 Zeilen zu s8-Läufen. Gibt das Ende der Läufe zurück.
size_t read_layer_mask(ByteView s, size_t pos, int expect_x, int expect_y, OcclusionLayer& layer) {
    ByteReader r(s, pos);
    const int x = r.u16();
    const int y = r.u16();
    if (x != expect_x || y != expect_y)
        fail("Verdeckung: Maske bei " + std::to_string(pos) + " gehört zu " + std::to_string(x) + "," +
             std::to_string(y) + " statt " + std::to_string(expect_x) + "," + std::to_string(expect_y));
    for (int row = 0; row < 32; ++row) {
        int filled = 0;
        uint32_t bits = 0;
        while (filled < 32) {
            // Lauflänge als s8: negativ heißt durchsichtig.
            // NOLINTNEXTLINE(bugprone-signed-char-misuse): das Vorzeichen ist gewollt, s8 ist das Format.
            const int run = static_cast<int8_t>(r.u8());
            if (run == 0) fail("Verdeckung: Lauf der Länge 0");
            const int n = run < 0 ? -run : run;
            if (filled + n > 32) fail("Verdeckung: Zeile länger als 32");
            if (run > 0) bits |= (n == 32 ? 0xffffffffu : ((1u << n) - 1u)) << filled;
            filled += n;
        }
        layer.rows[row] = bits;
    }
    return r.pos();
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------
RoomOcclusion parse_room_occlusion(ByteView s) {
    RoomOcclusion occ;
    ByteReader r(s);
    occ.tiles_x = int(r.u32());
    occ.tiles_y = int(r.u32());
    occ.tile_size = int(r.u32());
    occ.header_unknown = r.u32();
    for (int i = 0; i < 3; ++i)
        if (r.u32() != 0) fail("Verdeckung: Kopffeld nicht 0");
    const uint32_t set_count = r.u32();
    if (occ.tile_size != 32) fail("Verdeckung: Kachelgröße nicht 32");
    if (occ.tiles_x <= 0 || occ.tiles_y <= 0 || occ.tiles_x > 256 || occ.tiles_y > 256 || set_count > 1024)
        fail("Verdeckung: Kopf unplausibel");

    // Kachelpositionen in Tabellenreihenfolge: erst der Raum, dann die Zusatzsätze.
    std::vector<std::pair<int, int>> pos;
    for (int ty = 0; ty < occ.tiles_y; ++ty)
        for (int tx = 0; tx < occ.tiles_x; ++tx) pos.push_back({tx * 32, ty * 32});
    for (uint32_t i = 0; i < set_count; ++i) {
        OcclusionSet set;
        set.record_offset = r.u32();
        set.tile_x = int(r.u32());
        set.tile_y = int(r.u32());
        set.tiles_w = int(r.u32());
        set.tiles_h = int(r.u32());
        if (set.tiles_w <= 0 || set.tiles_h <= 0 || set.tiles_w > 256 || set.tiles_h > 256)
            fail("Verdeckung: Zusatzsatz unplausibel");
        // Every tile has its u32 in the table behind the sets, and masks name the pixel position as u16.
        if (set.tile_x < 0 || set.tile_y < 0 || set.tile_x > 0xffff / 32 || set.tile_y > 0xffff / 32 ||
            pos.size() + size_t(set.tiles_w) * size_t(set.tiles_h) > s.size / 4)
            fail("Verdeckung: Zusatzsatz außerhalb");
        for (int ty = 0; ty < set.tiles_h; ++ty)
            for (int tx = 0; tx < set.tiles_w; ++tx) pos.push_back({(set.tile_x + tx) * 32, (set.tile_y + ty) * 32});
        occ.sets.push_back(set);
    }

    const uint32_t table_bytes = r.u32();
    if (table_bytes != 4 * pos.size()) fail("Verdeckung: Tabellengröße passt nicht zur Kachelzahl");
    std::vector<uint32_t> table(pos.size());
    for (uint32_t& t : table) t = r.u32();

    const uint32_t record_bytes = r.u32();
    const size_t records = r.pos();
    if (record_bytes > s.size - records) fail("Verdeckung: Kachelbereich zu groß");
    const size_t mask_area = records + record_bytes;
    const uint32_t mask_bytes = s.read<uint32_t>(mask_area);
    const size_t masks = mask_area + 4;
    if (mask_bytes != s.size - masks) fail("Verdeckung: Größe des Maskenbereichs passt nicht");

    std::vector<OcclusionTile> all(pos.size());
    uint32_t expect_record = 0;
    for (size_t t = 0; t < pos.size(); ++t) {
        if (table[t] != expect_record) fail("Verdeckung: Kachelsätze nicht lückenlos");
        ByteReader kr(s, records + table[t]);
        const uint32_t n = kr.u32();
        if (n > 4096) fail("Verdeckung: zu viele Lagen");
        expect_record += 4 + 8 * n;
        OcclusionTile& tile = all[t];
        tile.x = pos[t].first;
        tile.y = pos[t].second;
        tile.layers.resize(n);
        for (uint32_t j = 0; j < n; ++j) {
            tile.layers[j].depth_fixed = kr.i32();
            const uint32_t off = kr.u32();
            if (off > mask_bytes) fail("Verdeckung: Maskenversatz außerhalb");
            read_layer_mask(s, masks + off, tile.x, tile.y, tile.layers[j]);
        }
    }
    if (expect_record != record_bytes) fail("Verdeckung: Kachelbereich nicht ganz belegt");

    const size_t room_tiles = size_t(occ.tiles_x) * size_t(occ.tiles_y);
    occ.tiles.assign(all.begin(), all.begin() + room_tiles);
    size_t next = room_tiles;
    for (size_t i = 0; i < occ.sets.size(); ++i) {
        OcclusionSet& set = occ.sets[i];
        if (set.record_offset != table[next]) fail("Verdeckung: Zusatzsatz zeigt nicht auf seine erste Kachel");
        const size_t n = size_t(set.tiles_w) * size_t(set.tiles_h);
        set.tiles.assign(all.begin() + next, all.begin() + next + n);
        next += n;
    }
    return occ;
}

const OcclusionTile* RoomOcclusion::tile_at(int px, int py) const {
    if (px < 0 || py < 0) return nullptr;
    const int tx = px / 32, ty = py / 32;
    if (tx >= tiles_x || ty >= tiles_y) return nullptr;
    return &tiles[size_t(ty) * tiles_x + tx];
}

bool RoomOcclusion::hides(int px, int py, float depth) const {
    const OcclusionTile* t = tile_at(px, py);
    if (!t || t->layers.empty()) return false;
    const int32_t d = int32_t(std::lround(double(depth) * 65536.0));
    // Lagen fern nach nah; die nächste Lage, die noch nicht vor der Figur liegt.
    const OcclusionLayer* use = &t->layers.front();
    for (const OcclusionLayer& l : t->layers)
        if (int32_t(uint32_t(l.depth_fixed) - uint32_t(d)) >= 0) use = &l;
    return !use->behind(px - t->x, py - t->y);
}

float RoomOcclusion::depth_estimate(int px, int py) const {
    const OcclusionTile* t = tile_at(px, py);
    if (!t || t->layers.empty()) return 0;
    for (const OcclusionLayer& l : t->layers)
        if (l.behind(px - t->x, py - t->y)) return l.depth();
    return -1;
}

// ---------------------------------------------------------------------------------------------------------
RoomGeometry parse_room_geometry(ByteView s) {
    RoomGeometry g;
    if (s.size < 0x46c) fail("Geometrie: Abschnitt zu kurz");
    for (int a = 0; a < 3; ++a) {
        g.min[a] = s.read<float>(8 * a);
        g.max[a] = s.read<float>(8 * a + 4);
    }
    g.count_a = s.read<uint32_t>(0x18);
    const uint32_t face_count = s.read<uint32_t>(0x20);
    g.special_count = s.read<uint32_t>(0x28);
    g.header_rest = s.sub(0x2c, 0x430 - 0x2c);
    const uint32_t vertex_count = s.read<uint32_t>(0x430);
    g.count_d = s.read<uint32_t>(0x438);
    g.count_e = s.read<uint32_t>(0x440);
    const uint32_t cells_xyz = s.read<uint32_t>(0x450);
    for (int a = 0; a < 3; ++a) g.grid[a] = s.read<uint32_t>(0x454 + 4 * a);
    const uint32_t list_len = s.read<uint32_t>(0x468);
    if (cells_xyz != g.grid[0] * g.grid[1] * g.grid[2]) fail("Geometrie: Rasterzellen passen nicht zu nx*ny*nz");
    if (face_count > 100000 || vertex_count > 65536 || g.count_a > 1000000 || list_len > 10000000)
        fail("Geometrie: Zähler unplausibel");

    // Raster: A x 8 Byte, L x u16, xyz x u16, Listen je auf 4 Byte aufgefüllt (Größe belegt an allen Räumen).
    size_t p = 0x46c;
    size_t grid_end = p + 8 * size_t(g.count_a);
    grid_end = align4(grid_end + 2 * size_t(list_len));
    grid_end = align4(grid_end + 2 * size_t(cells_xyz));
    if (grid_end > s.size) fail("Geometrie: Raster zu lang");
    g.grid_data = s.sub(p, grid_end - p);
    p = grid_end;

    ByteReader r(s, p);
    const uint32_t index_count = r.u32();
    if (index_count > (s.size - r.pos()) / 2) fail("Geometrie: Indexliste zu lang");
    g.indices.resize(index_count);
    for (uint16_t& i : g.indices) i = r.u16();
    r.seek(align4(r.pos()));

    const uint32_t corner_count = r.u32();
    if (corner_count > (s.size - r.pos()) / 4) fail("Geometrie: Dreiecksliste zu lang");
    g.triangle_data = s.sub(r.pos(), 4 * size_t(corner_count));
    r.skip(4 * size_t(corner_count));

    g.faces.resize(face_count);
    uint32_t next_index = 0;
    for (RoomFace& f : g.faces) {
        r.skip(8);  // zwei Zeiger
        for (int a = 0; a < 3; ++a) {
            f.min[a] = r.read<float>();
            f.max[a] = r.read<float>();
        }
        f.plane_d = r.read<float>();
        f.flags = r.u32();
        f.unknown = r.u32();
        f.vertex_count = r.u16();
        f.group = r.u16();
        f.first_index = next_index;
        next_index += f.vertex_count;
    }
    if (next_index != index_count) fail("Geometrie: Eckenzahl der Flächen passt nicht zur Indexliste");
    if (corner_count != 3 * (index_count - 2 * face_count)) fail("Geometrie: Dreiecksliste passt nicht");

    const uint32_t block_count = r.u32();
    if (block_count > (s.size - r.pos()) / 12) fail("Geometrie: Block nach den Flächen zu lang");
    g.block_after_faces = s.sub(r.pos(), 12 * size_t(block_count));
    r.skip(12 * size_t(block_count));

    if (vertex_count > (s.size - r.pos()) / 12) fail("Geometrie: Ecken reichen über das Ende");
    g.vertices.resize(vertex_count);
    for (Vec3& v : g.vertices) {
        v.x = r.read<float>();
        v.y = r.read<float>();
        v.z = r.read<float>();
    }
    for (uint16_t i : g.indices)
        if (i >= vertex_count) fail("Geometrie: Eckindex außerhalb");
    g.tail = s.from(r.pos());
    return g;
}

// ---------------------------------------------------------------------------------------------------------
RoomCamera parse_room_camera(ByteView s) {
    if (s.size != 112) fail("Kamera: Abschnitt nicht 112 Byte");
    RoomCamera c;
    for (int i = 0; i < 28; ++i) c.raw[i] = s.read<float>(4 * i);
    c.lens_mm = c.raw[0];
    c.eye = {c.raw[1], c.raw[2], c.raw[3]};
    c.target = {c.raw[4], c.raw[5], c.raw[6]};
    c.roll_deg = c.raw[7];
    c.env_near = c.raw[8];
    c.env_far = c.raw[9];
    c.film_mm = c.raw[10];
    if (!(c.lens_mm > 0) || !(c.film_mm > 0)) fail("Kamera: Brennweite oder Filmbreite nicht positiv");
    return c;
}

namespace {
Vec3 sub(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 normalize(const Vec3& a) {
    const float l = std::sqrt(dot(a, a));
    return l > 0 ? Vec3{a.x / l, a.y / l, a.z / l} : a;
}
}  // namespace

CameraProjection make_projection(const RoomCamera& cam, int width, int height) {
    CameraProjection p;
    p.eye = cam.eye;
    p.forward = normalize(sub(cam.target, cam.eye));
    // Rechts = Blick x Welt-oben; das Bild ist dazu gespiegelt (linkshändig, siehe project).
    const Vec3 right0 = normalize(cross(p.forward, Vec3{0, 1, 0}));
    const Vec3 up0 = cross(right0, p.forward);
    const float a = cam.roll_deg * 3.14159265f / 180.0f;
    const float ca = std::cos(a), sa = std::sin(a);
    p.right = {ca * right0.x + sa * up0.x, ca * right0.y + sa * up0.y, ca * right0.z + sa * up0.z};
    p.up = {-sa * right0.x + ca * up0.x, -sa * right0.y + ca * up0.y, -sa * right0.z + ca * up0.z};
    p.focal_px = float(width) * cam.lens_mm / cam.film_mm;
    p.cx = width * 0.5f;
    p.cy = height * 0.5f;
    return p;
}

bool CameraProjection::project(const Vec3& world, float& sx, float& sy, float& depth, float near) const {
    const Vec3 q = sub(world, eye);
    depth = dot(q, forward);
    if (depth <= near) return false;
    sx = cx - focal_px * dot(q, right) / depth;
    sy = cy - focal_px * dot(q, up) / depth;
    return true;
}

// ---------------------------------------------------------------------------------------------------------
ColorCube parse_color_cube(ByteView s) {
    if (s.size != 64 * 64 * 64) fail("Farbwürfel: Abschnitt nicht 262.144 Byte");
    ColorCube c;
    c.table.assign(s.begin(), s.end());
    return c;
}

RoomData parse_room_data(const RoomPak& pak) {
    if (pak.sections.size() < 7) fail("Raumdaten: zu wenige Abschnitte");
    RoomData d;
    d.occlusion = parse_room_occlusion(pak.sections[3]);
    d.geometry = parse_room_geometry(pak.sections[4]);
    d.camera = parse_room_camera(pak.sections[5]);
    d.colors = parse_color_cube(pak.sections[6]);
    return d;
}

}  // namespace silver

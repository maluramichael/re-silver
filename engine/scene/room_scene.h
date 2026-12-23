#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/image.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "gfx/math3d.h"
#include "gfx/model_draw.h"

namespace silver {

class Surface;

// Raumszene (Meilenstein 3): vorgerenderter Hintergrund eines Raums plus beliebig viele 3D-Figuren, gezeichnet
// mit der Kamera des Hintergrunds (PAK-Abschnitt 5) und verdeckt durch die Tiefenlagen des Hintergrunds
// (Abschnitt 3). Befunde, Belege und offene Punkte: docs/module-szene.md.
//
// Koordinaten: Raum (Welt) wie Abschnitt 4, y oben. Figuren stehen im Figurenraum des CHR (y oben, Blick nach +z,
// Füße auf y 0, docs/module-figuren.md). Kameraraum des Rasterers: x rechts im Bild, y oben, z = Kameratiefe, also
// genau die Tiefe, mit der Abschnitt 3 seine Lagen angibt (belegt in docs/module-room.md).

// Ein Modell, das an einem Knoten einer Figur hängt (Waffe, Schild).
struct SceneAttachment {
    const Model* model = nullptr;
    int node = -1;  // Knoten im Skelett der tragenden Figur
    Mat4 offset;    // zusätzliche Lage im Raum dieses Knotens
};

struct SceneActor {
    const Model* model = nullptr;
    Pose pose;          // Knotenlagen im Figurenraum (model_rest_pose, model_anim_pose)
    Vec3 position;      // Fußpunkt in Raumkoordinaten
    float yaw_deg = 0;  // Drehung um die Hochachse; 0 = die Figur schaut nach +z des Raums
    std::vector<SceneAttachment> attachments;
    bool shadow = true;
    float shadow_diameter = 0;  // in Raumeinheiten; 0 = Breite der Figur (x-Ausdehnung der Hülle)
    // Auswahlring auf dem Boden (Gruppenfiguren, Karte #3561): Farbe 0xRRGGBB, 0 = keiner. Der Ring ist um ein Fünftel
    // weiter als der Schatten. Farben und Maße nach der Beschreibung des Originalbilds, vermutet.
    uint32_t ring_color = 0;
    bool translucent = false;  // half of the background shows through (hero with the ring of item 76)
};

// Schatten aus sprites/shadow.spr: ein Bild 256 x 128 (Art "roh") mit 8 runden Flecken zu 64 x 64. Die Werte sind
// keine Farben, sondern Stufen: 0 außerhalb, 40 am Rand bis 47 in der Mitte; Fleck 0 reicht bis 47, Fleck 7 nur
// bis 40 (belegt an der Datei, Test scene_shadow_sprite). Hier: Stufe 0 bis 8 je Texel eines Flecks.
struct ShadowBlob {
    int size = 0;                // Kantenlänge (64)
    std::vector<uint8_t> level;  // size * size, 0 = kein Schatten, 8 = Mitte des kräftigsten Flecks
};

// Schneidet Fleck index (0 bis 7, zeilenweise 4 x 2) aus dem Bild von shadow.spr. Wirft, wenn das Bild nicht
// 256 x 128 groß ist.
ShadowBlob make_shadow_blob(const IndexedImage& shadow_sprite, int index = 0);

struct SceneOptions {
    bool occlusion = true;         // Verdeckung durch die Lagen aus Abschnitt 3
    bool shadows = true;           // Schattenflecken auf dem Boden
    float shadow_strength = 0.5f;  // Abdunklung in der Mitte (vermutet, siehe docs/module-szene.md)
    // Laufziel (Karte #3561): blauer Ring mit Punkt am Boden, Durchmesser 0 = keiner. Nach der Beschreibung des
    // Originalbilds; Größe, Farbe und wann er steht, sind vermutet.
    Vec3 target;
    float target_diameter = 0;
};

struct SceneStats {
    size_t polygons = 0;
    size_t figure_pixels = 0;  // vom Rasterer geschriebene Figurenpixel im Ausschnitt (vor der Verdeckung)
    size_t hidden_pixels = 0;  // davon vom Hintergrund verdeckt
    size_t shadow_pixels = 0;  // abgedunkelte Hintergrundpixel
};

class Rasterizer;

class RoomScene {
public:
    // pak und data müssen leben, solange die Szene sie nutzt.
    RoomScene(const RoomPak& pak, const RoomData& data);

    int width() const { return width_; }
    int height() const { return height_; }
    const CameraProjection& projection() const { return proj_; }
    const RoomPak& pak() const { return pak_; }
    const RoomData& data() const { return data_; }

    // Raum -> Kameraraum des Rasterers. Bildpunkt = (Mitte x + f * x / z, Mitte y - f * y / z) mit f =
    // projection().focal_px; das ist dieselbe Abbildung wie CameraProjection::project (gespiegelt in x).
    Mat4 world_to_camera() const;
    // Figurenraum -> Raum: Spiegelung der x-Achse, Drehung um y, Verschiebung zum Fußpunkt. Die Spiegelung gleicht
    // aus, dass die Raumkoordinaten gegenüber dem gerenderten Bild gespiegelt sind (Abschnitt 5), die CHR aber nicht
    // (vermutet, abgeleitet; docs/module-szene.md).
    static Mat4 actor_to_world(Vec3 position, float yaw_deg);

    // Weltpunkt -> Hintergrundpixel (ohne Scroll) und Kameratiefe. false hinter der Kamera.
    bool project(Vec3 world, float& px, float& py, float& depth) const;
    // Ist ein Figurenpixel am Hintergrundpixel (px, py) in Kameratiefe depth sichtbar? Vor allen Lagen der Kachel
    // sichtbar, sonst die Regel aus RoomOcclusion::hides; steht die Figur in einer Lücke zwischen zwei Lagen, deren
    // fernere "verdeckt" und deren nähere "frei" sagt, entscheidet die Raumgeometrie (docs/module-szene.md).
    // Außerhalb des Hintergrunds sichtbar.
    bool visible(int px, int py, float depth) const;
    // Kameratiefe der Bodenflächen (Abschnitt 4) am Hintergrundpixel, 0 ohne Boden dort.
    float geometry_depth(int px, int py) const;

    void set_shadow(const ShadowBlob& blob) { shadow_ = blob; }

    // Standplatz ohne Angabe: Mitte der größten Bodenfläche, deren Mitte im Bild liegt (mit 32 Pixeln Rand oben,
    // links und rechts) und dort nicht vom Hintergrund verdeckt ist. Gibt es keine solche, die größte Bodenfläche
    // überhaupt (largest_floor_center). false, wenn der Raum keine Bodenfläche hat.
    bool default_position(Vec3& out) const;

    // Zeichnet den Hintergrund ab Ausschnitt (scroll_x, scroll_y) auf s, dann die Schatten, dann die Figuren mit
    // Z-Puffer untereinander und Verdeckung durch den Hintergrund. Figurenfarben über die Raumpalette (Indizes 1 bis
    // 119 sind dort gleich fixed.pal, belegt in docs/module-figuren.md).
    // zoom > 1 (Aufnahme in 1920x1080): s ist um diesen Faktor größer als der Ausschnitt. Der Hintergrund wird bilinear
    // vergrößert, Figuren und Schatten werden in der vollen Auflösung gerechnet.
    SceneStats draw(Surface& s, int scroll_x, int scroll_y, const std::vector<SceneActor>& actors,
                    const SceneOptions& opt = SceneOptions(), float zoom = 1.0f) const;

private:
    // Figures with `translucent` as given into r.
    enum class Layer : uint8_t { Solid, Translucent };
    size_t draw_figures(Rasterizer& r, const std::vector<SceneActor>& actors, Layer layer) const;
    // Ausschnitt und Vergrößerung des Bilds, auf das gezeichnet wird.
    struct GroundView {
        int scroll_x = 0, scroll_y = 0, width = 0, height = 0;
        float zoom = 1.0f;
    };
    // Bildausschnitt (Pixel) eines Quadrats mit Seite 2 * half auf der Bodenebene um center; false, wenn eine Ecke
    // hinter der Kamera liegt.
    struct GroundBox {
        int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    };
    // Punkt der Bodenebene unter einem Pixel und seine Kameratiefe; ok = false oberhalb des Horizonts.
    struct GroundHit {
        bool ok = false;
        Vec3 point;
        float depth = 0;
    };
    void draw_shadow(Surface& s, const GroundView& v, const SceneActor& a, float strength, SceneStats& st) const;
    struct Ring {
        Vec3 center;
        float radius = 0;
        uint32_t color = 0;
        float dot = 0;  // Punkt in der Mitte, Radius in Ringradien
    };
    void draw_ring(Surface& s, const GroundView& v, const Ring& ring) const;
    bool ground_box(const GroundView& v, const Vec3& center, float half, GroundBox& out) const;
    GroundHit ground_hit(const GroundView& v, int x, int y, float floor_y) const;

    const RoomPak& pak_;
    const RoomData& data_;
    int width_ = 0, height_ = 0;
    CameraProjection proj_;
    uint32_t palette_[256] = {};
    ShadowBlob shadow_;
    // Vergrößerter Hintergrund des letzten Bilds (zoom > 1): neu gerechnet werden nur Zeilen, deren Vorlage sich
    // geändert hat (Raumanimationen), oder alles nach einem Ausschnittwechsel.
    struct ZoomCache {
        int scroll_x = 0, scroll_y = 0;
        float zoom = 0;
        std::vector<uint8_t> source;
        std::vector<uint32_t> out;
    };
    void blit_zoomed(Surface& s, int scroll_x, int scroll_y, float zoom) const;
    mutable ZoomCache zoomed_;
    std::vector<float> geom_depth_;  // 1/z der Raumgeometrie je Hintergrundpixel, 0 = keine Fläche
};

// ---------------------------------------------------------------------------------------------------------
// Bodenflächen (Abschnitt 4, Flags Low-Byte 1).

// Fläche des Polygons in der xz-Ebene und sein Schwerpunkt (y = mittlere Höhe der Ecken).
float floor_area(const RoomGeometry& g, const RoomFace& f, Vec3* centroid = nullptr);
// Mitte der größten Bodenfläche (nach xz-Fläche). false, wenn der Raum keine Bodenfläche hat.
bool largest_floor_center(const RoomGeometry& g, Vec3& out);
// Höhe des Bodens unter (x, z): unter allen Bodenflächen, deren Polygon (x, z) enthält, die mit der Höhe am
// nächsten an y_hint. false, wenn keine Bodenfläche den Punkt enthält.
bool floor_height_at(const RoomGeometry& g, float x, float z, float y_hint, float& y);

}  // namespace silver

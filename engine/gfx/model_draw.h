#pragma once
#include <cstdint>
#include <vector>

#include "assets/animation.h"
#include "assets/model.h"
#include "gfx/math3d.h"

namespace silver {

class Rasterizer;

// Lage der Knoten eines CHR-Skeletts als Matrix vom Knoten- in den Figurenraum. Die Ecken eines Netzes liegen
// im Raum des Knotens, dessen Netzgruppe (0x7f06) das Netz nennt; Knotenlagen (0x7f05) sind relativ zum Eltern-
// knoten (belegt an david.chr: Füße auf y 0, Kopf oben, siehe docs/module-figuren.md). Netz-Ursprung und
// -Matrix werden nicht gebraucht (Ursprung = Mitte der Hüllbox, Matrix nur Nullen oder Speicherreste, Test).
using Pose = std::vector<Mat4>;

// Ruhelage: lokal nur die Verschiebung um die Knotenlage, keine Drehung.
Pose model_rest_pose(const Model& model);

// Lage aus einer Animation: lokal = Verschiebung * Drehung * Größe. Verschoben wird um die Knotenlage aus dem
// CHR plus die Änderung der Lagespur seit ihrem ersten Schlüssel (vermutet: die Lagespuren der generischen
// Animationen gehören zu einem eigenen Skelett, bei anims/apocwalk.anm sitzt Knoten 1 auf 109 statt auf 325
// wie in apocalyp.chr; mit den CHR-Lagen sieht die Figur richtig aus). Ohne Drehspur bleibt ein Knoten ungedreht.
Pose model_anim_pose(const Model& model, const std::vector<AnimSample>& samples);

struct ModelDrawStats {
    size_t polygons = 0;
    size_t textured = 0;   // Flags ohne 0x08: Texturkoordinaten 16.16 plus Materialversatz
    size_t ramp = 0;       // Flag 0x08, alle Farbindizes in der Materialspalte der Textur gefunden
    size_t flat = 0;       // Flag 0x08, Farbindex nicht in der Spalte: einfarbig
};

// Hüllbox aller Netzecken in der gegebenen Lage (Figurenraum).
void model_bounds(const Model& model, const Pose& pose, Vec3& lo, Vec3& hi);

// Zeichnet alle Netze. to_camera bildet den Figurenraum auf den Kameraraum des Rasterers ab, palette sind
// 256 Farben 0x00RRGGBB (für Figuren fixed.pal, siehe docs/module-figuren.md).
ModelDrawStats draw_model(Rasterizer& r, const Model& model, const Pose& pose, const Mat4& to_camera,
                          const uint32_t* palette);

}  // namespace silver

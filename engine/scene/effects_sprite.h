#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/image.h"
#include "assets/sprite_sheet.h"
#include "core/vec3.h"

namespace silver {

class GameData;
class RoomScene;
class Surface;

// Sprite-Effekte in der Raumszene (docs/module-magie.md, Abschnitt Darstellung): Bilder aus sprites/*.spr
// (direct, xplode, twinkle, equipfx, alphaspr, star, glass, *orb) als Billboards an einem Raumpunkt, mit der
// Raumkamera projiziert, Größe nach Kameratiefe, Verdeckung durch die Lagen des Hintergrunds wie bei den Figuren
// (RoomScene::visible). Farben über den Farbwürfel auf die Raumpalette (wie der Schatten, docs/module-szene.md).
//
// Darstellungsarten (am Bild beurteilt, Bilder in docs/module-magie.md):
//   Mask      deckende Pixel des Bilds in ihrer Farbe aus fixed.pal (Felsbrocken, Eissplitter, Sterne).
//   Add       Farbe wird zum Hintergrund addiert. Grund: twinkle.spr (36 % der deckenden Pixel fast schwarz),
//             equipfx 24 bis 55 und xplode 13/14 haben schwarze Scheiben um ein helles Leuchten; deckend gezeichnet
//             wären es schwarze Kreise, addiert verschwindet das Schwarz. Dass das Original addiert, ist vermutet.
//   AlphaMap  alphaspr.spr: die Pixel sind Stufen 0 bis 15 (17 verschiedene Werte, fast alle unter 16; belegt im
//             Test), sprites/alphamap.sct (alpha_map_data) hat 8 Tabellen zu 16 Einträgen {a, r, g, b, Art}. Ein
//             Pixel der Stufe s nimmt Eintrag s: Farbe (r, g, b) mal a / 16 addiert, bei Art 1 wird um a / 16
//             abgedunkelt. Aufbau belegt, Deutung von a und Art vermutet (am Bild: gemischt statt addiert wirkt
//             die Feuerkugel stumpf braun) (a steigt in 7 der 8 Tabellen mit s, Tabelle
//             0 läuft von Rot nach Gelb, Tabelle 4 von Blau nach Weiß, Tabelle 2 ist schwarz mit Art 1).
enum class EffectBlend : uint8_t { Mask, Add, AlphaMap };

struct EffectSheet {
    std::string name;
    std::vector<uint8_t> bytes;
    SpriteSheet sheet;
    std::vector<SpriteImage> frames;
};

struct AlphaMapEntry {
    int alpha = 0;            // 0 bis 16
    uint8_t r = 0, g = 0, b = 0;
    int mode = 0;             // 0, 1, 3 gesehen
};
struct AlphaMap {
    AlphaMapEntry entry[16];
};

// sprites/alphamap.sct über DataScript. Leer, wenn die Datei fehlt.
std::vector<AlphaMap> load_alpha_maps(const GameData& data);

// Länge einer SPR-Animation in Animationstakten (ui::SpriteAnimPlayer, 60 je Sekunde vermutet), bis sie anhält
// (Befehl -4 oder Ende); -1, wenn das Programm in einer Schleife läuft.
int64_t sprite_anim_ticks(const SpriteAnim& a, size_t frames_in_sheet);
// Bild einer Animation nach so vielen Animationstakten (-1, wenn keins).
int sprite_anim_frame(const SpriteAnim& a, size_t frames_in_sheet, int64_t anim_ticks);

// Lädt Effektblätter einmal und hält sie (Dateiinhalt, Kopf, dekodierte Bilder).
class EffectSprites {
public:
    explicit EffectSprites(const GameData& data);
    // Name ohne Pfad und Endung ("xplode"). nullptr, wenn die Datei fehlt oder nicht lesbar ist.
    const EffectSheet* sheet(const std::string& name);
    const std::vector<AlphaMap>& alpha_maps();
    const Palette& palette() const { return fixed_; }

private:
    const GameData& data_;
    Palette fixed_;
    std::map<std::string, std::unique_ptr<EffectSheet>> sheets_;
    bool maps_loaded_ = false;
    std::vector<AlphaMap> maps_;
};

// Ein Billboard: Bild `frame` von `sheet`, Mitte (Bezugspunkt des Bilds) am Raumpunkt `pos`. `scale` ist die
// Größe eines Bildpixels in Raumeinheiten (eigene Wahl je Effekt); auf dem Schirm also scale x Brennweite / Tiefe.
struct EffectSprite {
    const EffectSheet* sheet = nullptr;
    int frame = -1;
    Vec3 pos;
    float scale = 2.0f;
    EffectBlend blend = EffectBlend::Mask;
    int alpha_map = -1;
    float intensity = 1.0f;   // Add und AlphaMap: Stärke 0 bis 1
};

// Ein Strich im Raum (Regen, Tropfen, Blitzstrahl), additiv, 1 Pixel breit.
struct EffectLine {
    Vec3 a, b;
    uint8_t r = 255, g = 255, bl = 255;
    float intensity = 1.0f;
};

struct EffectStats {
    size_t sprites = 0;       // gezeichnete Billboards
    size_t pixels = 0;        // geschriebene Pixel
    size_t hidden = 0;        // vom Hintergrund verdeckte Pixel
};

// Zeichnet die Effekte von fern nach nah über das fertige Szenenbild (RoomScene::draw). Figuren verdecken Effekte
// nicht (offen: der Z-Puffer der Figuren ist außerhalb von RoomScene::draw nicht zugänglich).
EffectStats draw_effects(Surface& s, const RoomScene& scene, int scroll_x, int scroll_y,
                         const std::vector<EffectSprite>& sprites, const std::vector<EffectLine>& lines,
                         const std::vector<AlphaMap>* maps, const Palette& sprite_palette);

// Lichtstufe des Raums (Effektskripte, Befehl 7): hellt jedes Pixel um factor auf (1 = unverändert), über den
// Farbwürfel auf die Raumpalette.
void apply_room_light(Surface& s, const RoomScene& scene, float factor);

}  // namespace silver

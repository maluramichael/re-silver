#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/image.h"
#include "assets/sprite_sheet.h"
#include "ui/ui_input.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Ein Spriteblatt mit Dateiinhalt und zwischengespeicherten Bildern. Bildlage: "links" und "oben" aus dem
// Bildkopf sind der Versatz vom Ankerpunkt zur linken oberen Ecke. Belegt an mouse.spr: der Pfeil nach oben
// (Bild 1, 16x19) hat -7,0 und zeigt mit der Spitze auf den Anker, der Pfeil nach unten (Bild 2) -7,-18, der
// Pfeil nach rechts (Bild 4) -15,-7; die Spitze liegt jeweils genau auf dem Anker. Die Oberflächenbilder
// (c_items, p_main, c_ports) sind dagegen um ihre Mitte verankert (links etwa -Breite/2).
class SpriteSet {
public:
    SpriteSet() = default;
    explicit SpriteSet(std::vector<uint8_t> file, std::string name = {});

    const std::string& name() const { return name_; }
    const SpriteSheet& sheet() const { return sheet_; }
    size_t size() const { return sheet_.frames.size(); }
    bool valid(int frame) const { return frame >= 0 && size_t(frame) < size(); }
    // Platzhalter: 1x1-Bilder stehen in den Schriften und in mouse.spr für "nicht vorhanden" (belegt durch
    // Ansicht aller Bilder; font.spr Zeichen 128, smalfont.spr Kleinbuchstaben, mouse.spr Bilder 19 bis 36).
    bool placeholder(int frame) const;

    const SpriteImage& image(int frame) const;  // wirft bei ungültiger Nummer
    const SpriteFrame& frame(int frame) const { return sheet_.frames.at(size_t(frame)); }
    // Rechteck eines Bildes, wenn sein Anker bei (x, y) liegt.
    Rect bounds(int frame, int x, int y) const;

    // Zeichnet das Bild mit Anker bei (x, y); ungültige Nummern werden übergangen (Originaldaten zeigen teils
    // auf fehlende Bilder: bigguns.spr, spinall.spr).
    void draw(Surface& s, const Palette& pal, int frame, int x, int y) const;
    // Like draw, every palette index moved by shift (0 to 255): glow of the magic orbs (exe 0x4d8e50).
    void draw_shifted(Surface& s, const Palette& pal, int frame, int x, int y, int shift) const;
    // Like draw, every second pixel black: an item nobody can use right now (exe 0x4d7ba0).
    void draw_dithered(Surface& s, const Palette& pal, int frame, int x, int y) const;
    // Zeichnet ohne Anker mit der linken oberen Ecke bei (x, y).
    void draw_at_corner(Surface& s, const Palette& pal, int frame, int x, int y) const;
    // Zeichnet nur die linke Spalte bis zur Breite w (Balkenanzeigen, c_panel.spr).
    void draw_clipped(Surface& s, const Palette& pal, int frame, int x, int y, int w) const;

private:
    template <class Index>  // Index(palette index, screen x, picture row) -> palette index
    void draw_mapped(Surface& s, const Palette& pal, int frame, int x, int y, Index index) const;

    std::string name_;
    std::shared_ptr<std::vector<uint8_t>> file_;  // die Bildsichten in sheet_ zeigen hinein
    SpriteSheet sheet_;
    // geteilt zwischen Kopien (Font hält eine Kopie des Blatts)
    std::shared_ptr<std::vector<std::unique_ptr<SpriteImage>>> cache_;
};

// Einfache Zeichenhilfen über Surface (gfx bleibt unverändert).
void shade_rect(Surface& s, const Rect& r, uint32_t color, int alpha /*0..256*/);
void frame_rect(Surface& s, const Rect& r, uint32_t color, int thickness = 1);

}  // namespace silver::ui

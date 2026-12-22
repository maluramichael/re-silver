#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/image.h"
#include "ui/sprite_set.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Schriften aus sprites/*.spr (docs/module-oberflaeche.md, Abschnitt Schriften).
//
// Zeichenzuordnung (belegt durch Ansicht aller Bilder, Bildbelege ui-font-*.bmp):
//   font, systfont, smalfont, mapfont  256 Bilder, Bildnummer = Zeichencode in Windows-1252 (Ä 196, ß 223, œ 156,
//                                      « 171). Die deutschen ENG-Texte nutzen genau diese Codes (ä 228, ö 246,
//                                      ü 252, ß 223, Ä 196, Ö 214, Ü 220), tests/test_ui.cpp.
//   sysfont2                           72 Bilder: A-Z, a-z, 0-9, dann ? ! & ( ) , . : ; -
//   medfont                            77 Bilder: 0-10 Punkte, dann sechsmal "0-9 +" in Weiß, Gelb, Orange, Rot,
//                                      Blau, Grün (Zahlen für Lebens- und Zauberpunkte, Handbuch S. 10)
// Fehlende Zeichen sind 1x1-Platzhalter (smalfont hat keine Kleinbuchstaben, mapfont keine Ziffern).
//
// Lage (vermutet): Anker eines Bildes ist der Stift auf der Grundlinie; gezeichnet wird bei Stift + links,
// Grundlinie + oben, der Stift rückt um links + Breite + Abstand vor. Die Bilder haben rechts keinen leeren Rand
// (geprüft an allen Schriften), der Abstand ist darum eine Annahme je Schrift (1 oder 2 Pixel).
class Font {
public:
    enum class Charset { Direct, Sysfont2, Digits };

    Font() = default;
    Font(SpriteSet sheet, Charset charset, int spacing, int space_width);
    // Wählt Zeichensatz und Abstand nach dem Dateinamen (font, systfont, smalfont, mapfont, sysfont2, medfont).
    static Font for_sheet(SpriteSet sheet);

    const SpriteSet& sheet() const { return sheet_; }
    Charset charset() const { return charset_; }

    // Bildnummer zu einem Zeichen, -1 wenn die Schrift keins hat. Bei medfont wählt variant die Farbe (0 bis 5).
    int glyph(uint8_t c, int variant = 0) const;
    bool has_glyph(uint8_t c) const { return c == ' ' || glyph(c) >= 0; }
    int advance(uint8_t c) const;
    // Baut u und v auf den Codes kLatinU und kLatinV (ui/own_text.h) aus den Bildern der Schrift: u ist das um 180
    // Grad gedrehte n, v das auf die Höhe von n verkleinerte V. Nur für die russischen Schriften nötig.
    void add_latin_uv();
    // Breite einer Zeile (Steuerzeichen zählen nicht).
    int text_width(const std::string& text) const;
    int ascent() const { return ascent_; }
    int line_height() const { return ascent_ + descent_ + 2; }

    // Zeichnet eine Zeile; y ist die Oberkante der Zeile. Fehlende Zeichen bleiben leer (Breite eines Leerzeichens).
    // Gibt die Breite zurück.
    int draw(Surface& s, const Palette& pal, int x, int y, const std::string& text, int variant = 0) const;
    // Zeichnet ein Bild der Schrift direkt (Sonderzeichen wie die Haken und Kreuze in font.spr 3 bis 6).
    void draw_glyph(Surface& s, const Palette& pal, int frame, int x, int y) const;

private:
    struct Made {
        uint8_t code = 0;
        SpriteImage image;
        int left = 0, top = 0;
    };
    const Made* made(uint8_t c) const;

    SpriteSet sheet_;
    std::vector<Made> made_;
    Charset charset_ = Charset::Direct;
    int spacing_ = 1;
    int space_width_ = 6;
    int ascent_ = 0;
    int descent_ = 0;
};

// Text in Zeilen und Seiten, wie ihn das Dialogfenster zeigt.
//   \f (0x0c)  neue Seite: 710-mal in den ENG, steht zwischen Sätzen ("Hallo...? \fIst hier jemand?"); vermutet:
//              der Spieler klickt weiter
//   \r (0x0d)  neue Zeile: 35-mal, mitten im Satz ("Unholden\rentgegenstellte"); vermutet: Umbruch von Hand
// Danach wird an Leerzeichen umbrochen, Wörter breiter als max_width werden hart geteilt.
struct TextPage {
    std::vector<std::string> lines;
};
std::vector<TextPage> layout_text(const Font& font, const std::string& text, int max_width);
std::vector<std::string> wrap_line(const Font& font, const std::string& text, int max_width);

// Sprecherfarbe aus dem Antwortfeld "color" (belegt: in allen 2.483 Antworten nur diese 8 Namen, test_ui.cpp).
// Umsetzung vermutet: die Schrift nutzt die Graurampe 2 bis 15 von fixed.pal; fixed.pal hat dazu sieben Farbrampen
// mit 10 bis 13 Stufen in den Indizes 16 bis 119 (dem Teil, der in allen Raumpaletten gleich ist), genau so viele
// wie Farbnamen außer GREY. Die Graustufe wird auf die Rampe abgebildet.
enum class TextColor { Grey, Red, Brown, Green, Blue1, Blue2, Purple1, Purple2 };
bool parse_text_color(const std::string& name, TextColor* out);
const char* text_color_name(TextColor c);
// Kopie von base, in der die Graurampe 2 bis 15 durch die Rampe der Farbe ersetzt ist.
Palette text_palette(const Palette& base, TextColor c);

}  // namespace silver::ui

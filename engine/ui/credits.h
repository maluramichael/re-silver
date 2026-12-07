#pragma once
#include <cstdint>
#include <vector>

#include "assets/credits_script.h"
#include "assets/image.h"
#include "ui/sprite_set.h"

namespace silver {
class GameData;
class Surface;
}  // namespace silver

namespace silver::ui {

// Abspann-Bildschirm nach dem Spielende (docs/module-ablauf.md). Ein tick() ist ein Bild des Originals (30 je
// Sekunde). Belegt an der GOG-Exe 1.23 (0x49acf0 Zustand 14, 0x49b340 Text, 0x49b0b0 Bildwechsel, 0x4ad390 und
// 0x4ad130 Überblenden, 0x4d02a0 Schrift):
//  - Der Text wandert 0,5 Pixel je Bild nach oben, Zeilenabstand größte Zeichenhöhe von font.spr plus 12.
//  - Erreicht eine Bildmarke den Schirm, blendet das alte Bild in 128 Bildern nach Schwarz (die 32 Schriftfarben
//    bleiben stehen), dann das neue in 128 Bildern ein. Jedes Bild kommt einmal.
//  - Marke -1 blendet in 256 Bildern alles aus, auch den Text.
//  - Ende, sobald der Befehl End oben hinausgewandert ist.
// Vermutet: die Lage der Bilder (CreditsPicture) und der senkrechte Beschnitt der Schrift auf 0..479.
class Credits {
public:
    // Liest das Programm aus <spiel>/silver.exe, sonst nur Bilder (eine Zeile im Log), dazu die Bilder aus
    // levels/credit und sprites/font.spr. Wirft, wenn ein Bild oder die Schrift fehlt.
    explicit Credits(const GameData& data);

    void tick();
    bool done() const { return done_; }
    // Zeichnet 640x480 in die Mitte, der Rest wird schwarz.
    void draw(Surface& s) const;

    bool has_text() const { return has_text_; }
    int line_height() const { return line_height_; }
    int ticks() const { return ticks_; }
    // Bild, dessen Pixel gerade zu sehen sind, -1 vor dem ersten.
    int picture() const { return background_; }
    // Noch ein Bildwechsel im Gang.
    bool fading() const { return stage_ != 0; }
    const CreditsScript& script() const { return script_; }

private:
    struct Line {
        const std::string* text;
        int x, y, colour;
    };
    void layout();
    void change_picture();
    void start_fade(const Palette& to, int steps);
    void step_fade();
    int text_width(const std::string& text) const;

    CreditsScript script_;
    std::vector<RawImage> pictures_;
    SpriteSet font_;
    int line_height_ = 0;
    bool has_text_ = false;

    std::vector<Line> lines_;  // Texte des letzten Bilds
    int ticks_ = 0;
    bool done_ = false;
    bool centred_ = false, in_column_ = false;
    int column_ = 0, colour_ = 0;

    int stage_ = 0;  // Bildwechsel 0 ruht, 1 bis 4 wie in der Exe
    int wanted_ = -1, background_ = -1;
    std::vector<bool> shown_;
    bool faded_out_ = false;

    Palette current_, target_, visible_;
    int32_t value_[768] = {}, delta_[768] = {};
    int steps_left_ = 0;
};

}  // namespace silver::ui

#include "ui/font.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "gfx/surface.h"
#include "ui/own_text.h"

namespace silver::ui {
namespace {

// sysfont2.spr: Reihenfolge der 72 Bilder (belegt durch Ansicht, Bildbeleg ui-font-sysfont2.bmp).
const char kSysfont2Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789?!&(),.:;-";

// Erste belegte Zeile und die Zeile hinter der letzten.
std::pair<int, int> opaque_rows(const SpriteImage& img) {
    int top = img.image.height, end = 0;
    for (int y = 0; y < img.image.height; ++y)
        for (int x = 0; x < img.image.width; ++x)
            if (img.opaque[size_t(y) * img.image.width + x]) top = std::min(top, y), end = y + 1;
    return {top, end};
}

std::string lower_file_name(const std::string& name) {
    std::string n = name;
    size_t slash = n.find_last_of("\\/");
    if (slash != std::string::npos) n = n.substr(slash + 1);
    size_t dot = n.find_last_of('.');
    if (dot != std::string::npos) n = n.substr(0, dot);
    for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    return n;
}

}  // namespace

Font::Font(SpriteSet sheet, Charset charset, int spacing, int space_width)
    : sheet_(std::move(sheet)), charset_(charset), spacing_(spacing), space_width_(space_width) {
    int min_top = 0, max_bottom = 0;
    bool any = false;
    for (int c = 33; c < 256; ++c) {
        int g = glyph(uint8_t(c));
        if (g < 0) continue;
        const SpriteFrame& f = sheet_.frame(g);
        if (!any) {
            min_top = f.top;
            max_bottom = f.top + f.height;
            any = true;
        }
        min_top = std::min(min_top, f.top);
        max_bottom = std::max(max_bottom, f.top + f.height);
    }
    ascent_ = -min_top;
    descent_ = std::max(0, max_bottom);
}

Font Font::for_sheet(SpriteSet sheet) {
    const std::string n = lower_file_name(sheet.name());
    // Abstand und Leerzeichenbreite: eigene Wahl nach Augenmaß (vermutet), nicht aus den Daten.
    if (n == "sysfont2") return Font(std::move(sheet), Charset::Sysfont2, 2, 6);
    if (n == "medfont") return Font(std::move(sheet), Charset::Digits, 2, 6);
    if (n == "smalfont") return Font(std::move(sheet), Charset::Direct, 1, 4);
    if (n == "mapfont") return Font(std::move(sheet), Charset::Direct, 1, 6);
    // font, systfont: das Leerzeichen hat ein Bild von 11x1; mit 11 Pixeln wirken die Lücken bei systfont doppelt so
    // breit wie die Buchstabenabstände (Bildbeleg), darum eigene Breiten.
    if (n == "systfont") return Font(std::move(sheet), Charset::Direct, 1, 5);
    return Font(std::move(sheet), Charset::Direct, 1, 8);
}

int Font::glyph(uint8_t c, int variant) const {
    int g = -1;
    switch (charset_) {
        case Charset::Direct:
            g = c;
            break;
        case Charset::Sysfont2: {
            const char* p = c ? std::strchr(kSysfont2Chars, char(c)) : nullptr;
            g = p ? int(p - kSysfont2Chars) : -1;
            break;
        }
        case Charset::Digits: {
            const int v = std::clamp(variant, 0, 5);
            if (c >= '0' && c <= '9')
                g = 11 + 11 * v + (c - '0');
            else if (c == '+')
                g = 21 + 11 * v;
            break;
        }
    }
    if (g < 0 || sheet_.placeholder(g)) return -1;
    // Das Leerzeichen in font.spr ist ein 11x1-Bild ohne sichtbare Punkte: als Bild vorhanden.
    return g;
}

void Font::add_latin_uv() {
    const int n = glyph('n'), v = glyph('V');
    if (charset_ != Charset::Direct || n < 0 || v < 0) return;  // smalfont hat keine Kleinbuchstaben
    // Die Bilder haben leere Zeilen über und unter dem Buchstaben: gedreht und verkleinert wird nur der belegte Teil,
    // sonst rutscht u über die Zeile.
    const SpriteImage& low = sheet_.image(n);
    const SpriteImage& big = sheet_.image(v);
    const auto [low_top, low_end] = opaque_rows(low);
    const auto [big_top, big_end] = opaque_rows(big);
    const SpriteFrame& nf = sheet_.frame(n);
    Made u;
    u.code = kLatinU, u.left = nf.left, u.top = nf.top;
    u.image = low;
    const int stride = low.image.width;
    std::reverse(u.image.image.pixels.begin() + low_top * stride, u.image.image.pixels.begin() + low_end * stride);
    std::reverse(u.image.opaque.begin() + low_top * stride, u.image.opaque.begin() + low_end * stride);

    const int h = low_end - low_top, big_h = big_end - big_top;
    Made small;
    small.code = kLatinV, small.left = sheet_.frame(v).left, small.top = nf.top + low_top;
    small.image.image.height = h;
    small.image.image.width = std::max(1, (big.image.width * h + big_h / 2) / big_h);
    const int w = small.image.image.width;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            // Mitte des Zielpunkts im großen Bild
            const size_t from = size_t(big_top + (2 * y + 1) * big_h / (2 * h)) * big.image.width +
                                size_t((2 * x + 1) * big.image.width / (2 * w));
            small.image.image.pixels.push_back(big.image.pixels[from]);
            small.image.opaque.push_back(big.opaque[from]);
        }
    made_ = {std::move(u), std::move(small)};
}

const Font::Made* Font::made(uint8_t c) const {
    for (const Made& m : made_)
        if (m.code == c) return &m;
    return nullptr;
}

int Font::advance(uint8_t c) const {
    if (const Made* m = made(c)) return std::max(0, m->left + m->image.image.width + spacing_);
    int g = glyph(c);
    if (c == ' ' && (g < 0 || space_width_ > 0)) return space_width_ > 0 ? space_width_ : 6;
    if (g < 0) return space_width_ > 0 ? space_width_ : 6;
    const SpriteFrame& f = sheet_.frame(g);
    return std::max(0, f.left + f.width + spacing_);
}

int Font::text_width(const std::string& text) const {
    int w = 0;
    for (char ch : text) {
        uint8_t c = uint8_t(ch);
        if (c < 32) continue;
        w += advance(c);
    }
    return w;
}

int Font::draw(Surface& s, const Palette& pal, int x, int y, const std::string& text, int variant) const {
    const int baseline = y + ascent_;
    int pen = x;
    for (char ch : text) {
        uint8_t c = uint8_t(ch);
        if (c < 32) continue;
        const Made* m = made(c);
        int g = m ? -1 : glyph(c, variant);
        if (m) s.blit(m->image.image, pal, pen + m->left, baseline + m->top, m->image.opaque.data());
        if (g >= 0 && c != ' ') sheet_.draw(s, pal, g, pen, baseline);
        pen += advance(c);
    }
    return pen - x;
}

void Font::draw_glyph(Surface& s, const Palette& pal, int frame, int x, int y) const {
    sheet_.draw(s, pal, frame, x, y);
}

std::vector<std::string> wrap_line(const Font& font, const std::string& text, int max_width) {
    std::vector<std::string> out;
    std::string line;
    size_t i = 0;
    auto flush = [&]() {
        while (!line.empty() && line.back() == ' ') line.pop_back();
        out.push_back(line);
        line.clear();
    };
    while (i < text.size()) {
        // nächstes Wort samt folgender Leerzeichen
        size_t j = i;
        while (j < text.size() && text[j] != ' ') ++j;
        std::string word = text.substr(i, j - i);
        size_t k = j;
        while (k < text.size() && text[k] == ' ') ++k;
        std::string spaces = text.substr(j, k - j);
        i = k;
        std::string candidate = line + word;
        if (!line.empty() && font.text_width(candidate) > max_width) flush();
        // Wort breiter als die Zeile: hart teilen.
        while (font.text_width(word) > max_width && word.size() > 1) {
            size_t n = word.size();
            while (n > 1 && font.text_width(line + word.substr(0, n)) > max_width) --n;
            line += word.substr(0, n);
            word = word.substr(n);
            flush();
        }
        line += word;
        line += spaces;
    }
    if (!line.empty() || out.empty()) flush();
    return out;
}

std::vector<TextPage> layout_text(const Font& font, const std::string& text, int max_width) {
    std::vector<TextPage> pages;
    size_t start = 0;
    while (true) {
        size_t ff = text.find('\f', start);
        std::string page = text.substr(start, ff == std::string::npos ? std::string::npos : ff - start);
        TextPage p;
        size_t ls = 0;
        while (true) {
            size_t cr = page.find('\r', ls);
            std::string part = page.substr(ls, cr == std::string::npos ? std::string::npos : cr - ls);
            size_t b = part.find_first_not_of(' ');
            part = b == std::string::npos ? std::string() : part.substr(b);
            for (std::string& l : wrap_line(font, part, max_width)) p.lines.push_back(l);
            if (cr == std::string::npos) break;
            ls = cr + 1;
        }
        // leere Seiten (\f am Ende) nicht anzeigen
        bool empty = true;
        for (const std::string& l : p.lines) empty = empty && l.empty();
        if (!empty) pages.push_back(p);
        if (ff == std::string::npos) break;
        start = ff + 1;
    }
    if (pages.empty()) pages.push_back(TextPage{{std::string()}});
    return pages;
}

namespace {
struct Ramp {
    TextColor color;
    const char* name;
    int first, last;  // Indizes in fixed.pal
};
// Rampen in fixed.pal (eigene Deutung der Palette, Bildbeleg ui-palette-fixed.png): jeweils dunkel nach hell.
const Ramp kRamps[] = {
    {TextColor::Grey, "GREY", 2, 15},         {TextColor::Red, "RED", 16, 28},
    {TextColor::Brown, "BROWN", 37, 49},      {TextColor::Green, "GREEN", 61, 73},
    {TextColor::Blue1, "BLUE1", 74, 86},      {TextColor::Blue2, "BLUE2", 87, 96},
    {TextColor::Purple1, "PURPLE1", 97, 109}, {TextColor::Purple2, "PURPLE2", 110, 119},
};
}  // namespace

bool parse_text_color(const std::string& name, TextColor* out) {
    for (const Ramp& r : kRamps)
        if (name == r.name) {
            if (out) *out = r.color;
            return true;
        }
    return false;
}

const char* text_color_name(TextColor c) {
    for (const Ramp& r : kRamps)
        if (r.color == c) return r.name;
    return "GREY";
}

Palette text_palette(const Palette& base, TextColor c) {
    Palette p = base;
    const Ramp* ramp = &kRamps[0];
    for (const Ramp& r : kRamps)
        if (r.color == c) ramp = &r;
    if (ramp->color == TextColor::Grey) return p;
    const int n = ramp->last - ramp->first;
    for (int g = 2; g <= 15; ++g) {
        int idx = ramp->first + int(std::lround((g - 2) * double(n) / 13.0));
        for (int k = 0; k < 3; ++k) p.rgb[g * 3 + k] = base.rgb[idx * 3 + k];
    }
    return p;
}

}  // namespace silver::ui

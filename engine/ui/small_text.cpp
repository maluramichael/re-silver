#include "ui/small_text.h"

#include <algorithm>
#include <cstdint>

#include "ui/hud.h"
#include "ui/ui_assets.h"

namespace silver::ui {
namespace {
constexpr int kGlyphStep = 6, kWordStep = 7;  // 0x4d7e80, 0x504cf0
constexpr int kRightEdge = 637;               // 0x504d33
}  // namespace

void SmallText::draw(int x, int y, const std::string& text) const {
    const Font& f = assets_.font("smalfont");
    for (size_t i = 0; i < text.size(); ++i) {
        const uint8_t c = upper_1252(uint8_t(text[i]));
        if (c != ' ') f.draw_glyph(surface_, assets_.palette(), c, x + int(i) * kGlyphStep, y);
    }
}

void SmallText::draw_centered_words(int x, int y, const std::string& text) const {
    for (const std::string& word : item_name_lines(text)) {
        const int half = int(word.size()) * (kGlyphStep / 2);
        x = std::min(x, kRightEdge - half);
        draw(x + kGlyphStep / 2 - half, y, word);
        y += kWordStep;
    }
}

}  // namespace silver::ui

#pragma once
#include <string>

namespace silver {
class Surface;
}

namespace silver::ui {

class UiAssets;

// Text in smalfont.spr with the fixed glyph step of the original (silver.exe 0x4d7e80), in capitals. x and y are the
// anchor of the first glyph, which lies near its middle.
void draw_small_text(Surface& s, const UiAssets& a, int x, int y, const std::string& text);

// One word per line (also after a hyphen), each centred on x (silver.exe 0x504cf0). A word that would pass the right
// edge moves the centre to the left, for the lines after it as well.
void draw_centered_words(Surface& s, const UiAssets& a, int x, int y, const std::string& text);

}  // namespace silver::ui

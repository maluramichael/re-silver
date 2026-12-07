#pragma once
#include <string>
#include <vector>

#include "ui/ui_input.h"

namespace silver {
class Surface;
}

namespace silver::ui {

class UiAssets;

// Einblendung im Schaufenster (silver.exe -showcase): die Zeilen in einem dunklen Kasten oben rechts, neben den
// Porträts und über dem Dialogfenster. Gibt den Kasten zurück.
Rect draw_showcase_banner(Surface& s, const UiAssets& assets, const std::vector<std::string>& lines);

}  // namespace silver::ui

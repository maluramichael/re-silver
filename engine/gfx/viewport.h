#pragma once
// Wie das Spielbild (640x480) in das Fenster oder den Bildschirm kommt: Lage, Größe, Ränder. Reine Rechnung
// ohne Fenster, getestet in tests/test_viewport.cpp. Regeln wie in re-sacredgold (engine/gfx/viewport.cpp,
// make_ui_scale), damit sich alle Nachbauten gleich verhalten (docs/module-anzeige.md).
#include <cstdint>
#include <vector>

namespace silver {

struct ViewRect {
    int x = 0, y = 0, w = 0, h = 0;
};

// Bild src_w x src_h mittig in dst_w x dst_h, Seitenverhältnis bleibt. integer: ganzzahliger Faktor, auf den
// nächsten ganzen Faktor gerundet, solange das Bild höchstens rund 10 % über die Fläche ragt (dann fallen nur
// Ränder weg, x/y werden negativ), sonst abgerundet. Würde das Abrunden mehr als ein Viertel kosten (Faktor unter
// 0,75 des möglichen) oder passt nicht einmal 1x, wird gebrochen eingepasst wie ohne integer.
ViewRect fit_view(int src_w, int src_h, int dst_w, int dst_h, bool integer);

// Unscharfe Randfüllung: das Bild auf 32x24 gemittelt, abgedunkelt und linear auf out_w x out_h gestreckt
// (Pixel 0x00RRGGBB). Wird über die ganze Fläche gezeichnet, das scharfe Bild darüber.
void make_backdrop(const uint32_t* src, int src_w, int src_h, int out_w, int out_h, std::vector<uint32_t>& out);

}  // namespace silver

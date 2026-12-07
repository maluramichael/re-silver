// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// Abbildung der virtuellen Fläche auf den Schirm und die Maus zurück (HANDBUCH.md Abschnitt 5): ein Faktor für beide
// Achsen, ganzzahlig mit 10-%-Regel (aufrunden, solange höchstens 10 % überstehen) und 25-%-Grenze (nie um mehr als
// ein Viertel verkleinern), Ursprung auf ganzen Pixeln. Quelle: re-sacredgold make_ui_scale, re-gruntz fit_view.
#pragma once
#include <cmath>

namespace re {

struct Fit {
    float scale = 1;
    float x = 0, y = 0;  // linke obere Ecke des Bildes auf dem Schirm, negativ beim Aufrunden

    float to_virtual_x(float screen_x) const { return (screen_x - x) / scale; }
    float to_virtual_y(float screen_y) const { return (screen_y - y) / scale; }
};

// max_scale 0: keine Grenze. allow_crop false für Flächen, die bis an den Rand Anzeige oder Knöpfe tragen (feste
// Menüs): dann wird nie so aufgerundet, dass etwas abgeschnitten wird.
inline Fit fit(int screen_w, int screen_h, int virt_w, int virt_h, bool integer_scale, float max_scale = 0,
               bool allow_crop = true) {
    Fit f;
    if (screen_w <= 0 || screen_h <= 0 || virt_w <= 0 || virt_h <= 0) return f;
    const float sx = static_cast<float>(screen_w) / virt_w, sy = static_cast<float>(screen_h) / virt_h;
    float s = sx < sy ? sx : sy;
    if (max_scale > 0 && s > max_scale) s = max_scale;
    if (integer_scale && s >= 1) {
        const float down = std::floor(s), up = std::floor(s + 0.5f);
        const float slack = allow_crop ? 1.1f : 1.0f;
        const bool fits = virt_w * up <= screen_w * slack && virt_h * up <= screen_h * slack;
        const float whole = up > down && fits ? up : down;
        if (whole >= 0.75f * s) s = whole;
    }
    f.scale = s;
    f.x = std::floor((screen_w - virt_w * s) * 0.5f);
    f.y = std::floor((screen_h - virt_h * s) * 0.5f);
    return f;
}

}  // namespace re

#pragma once
// Wie das Spielbild (640x480) in das Fenster oder den Bildschirm kommt: Lage, Größe, Ränder. Die Rechnung steht in
// anvil (re/viewport.h, dort beschrieben und getestet), hier nur unter den Namen dieses Projekts. Regeln wie in allen
// Nachbauten, damit sich alle gleich verhalten (docs/module-anzeige.md).
#include "re/viewport.h"

namespace silver {

using re::fit_view;
using re::make_backdrop;
using re::ViewRect;

}  // namespace silver
